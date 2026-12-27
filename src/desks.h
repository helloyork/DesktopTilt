// Desks thread: the only one that talks to explorer.exe about virtual desktops and that brings other
// programs' windows to the front, so a slow or hung one never holds up the animation. Renderer and worker see its results through g_desks.
#pragma once
#include "vdesk.h"

static std::mutex g_workM; static std::condition_variable g_workCv; static int g_workGen = 0;   // wakes the worker
static bool g_workSoon = false; static std::atomic<double> g_workHurry{0};   // look at the windows now; and often until then
static void WorkSoon(int hurryMs = 0) { if (hurryMs) g_workHurry = NowMs() + hurryMs; { std::lock_guard<std::mutex> l(g_workM); g_workSoon = true; } g_workCv.notify_one(); }
static void WakeWorker() { { std::lock_guard<std::mutex> l(g_workM); ++g_workGen; } g_workCv.notify_one(); }

// Windows dragged onto a desktop, or (make) onto the plus: to is the new one then. Whoever asked looks at state until it is no
// longer 0: 1 = done, ok says for which of them; 2 = none was moved.
struct MoveJob { std::vector<HWND> w; GUID to{}; bool make = false; std::vector<bool> ok; std::atomic<int> state{0}; };

struct Desks {
    struct Result { int seq = 0; bool ok = false; double at = 0; int current = -1; };
    std::mutex m; std::condition_variable cv;
    int asked = 0;                       // bumped on every open
    DeskList list; int listGen = 0;      // what the last CMD_DESKS announced
    int seq = 0; GUID to{}; Result res;  // the latest switch request and how the last one went
    int actSeq = 0; HWND act = nullptr;  // the latest window to bring to the front, after any switch
    std::atomic<bool> one{false};        // show the current desktop only (no live picture to follow a switch with)
    std::deque<std::pair<bool, GUID>> edits;   // desktops to add (true) and to remove, in the order asked for
    std::deque<std::shared_ptr<MoveJob>> moves; std::atomic<bool> movable{false};   // movable: the shell lets windows be moved from here
    bool real = false;                   // the list is the shell's own: desktops can be added and removed

    void Ask() { { std::lock_guard<std::mutex> l(m); ++asked; } cv.notify_one(); }
    void Create() { { std::lock_guard<std::mutex> l(m); edits.push_back({true, GUID{}}); } cv.notify_one(); }
    void Remove(const GUID& id) { { std::lock_guard<std::mutex> l(m); edits.push_back({false, id}); } cv.notify_one(); }
    void Move(const std::shared_ptr<MoveJob>& j) { { std::lock_guard<std::mutex> l(m); moves.push_back(j); } cv.notify_one(); }
    int Switch(const GUID& id) { int s; { std::lock_guard<std::mutex> l(m); to = id; s = ++seq; } cv.notify_one(); return s; }
    void Front(HWND h) { { std::lock_guard<std::mutex> l(m); act = h; ++actSeq; } cv.notify_one(); }
    Result Last() { std::lock_guard<std::mutex> l(m); return res; }
};
static Desks g_desks; static bool g_testNoDesks = false, g_testHangDesks = false, g_testNoMoves = false, g_testRefuseMoves = false;

// Windows lets a program do this only right after the user clicked or pressed something in it. That
// holds here: it is always the answer to a click on a card or to a key. Keys taken by the keyboard hook
// do not count for Windows, an empty mouse event of our own does.
static bool BringToFront(HWND h) {
    const double t0 = NowMs(); auto wait = [&](auto f, int ms) { const double s = NowMs(); while (!f()) { if (NowMs() - s > ms) return false; Sleep(5); } return true; };
    const bool was = IsIconic(h) != 0; if (was) { if (ShowWindowAsync(h, SW_RESTORE)) wait([&] { return !IsIconic(h); }, 400); if (IsIconic(h)) { SwitchToThisWindow(h, TRUE); wait([&] { return !IsIconic(h); }, 400); } }   // back to maximised if it was. The second way is for windows run as administrator
    HWND t = GetLastActivePopup(h); if (!t || !IsWindowVisible(t)) t = h;   // a dialog that blocks its window
    INPUT none{INPUT_MOUSE}; SendInput(1, &none, sizeof none);
    bool ok = false; for (int i = 0; i < 3 && !ok; ++i) { SetForegroundWindow(t); ok = wait([&] { HWND f = GetForegroundWindow(); return f == t || (f && GetAncestor(f, GA_ROOTOWNER) == GetAncestor(h, GA_ROOTOWNER)); }, 100); }
    ok = ok && !IsIconic(h); Log(L"window to the front: %ls after %.0f ms%ls", ok ? L"done" : L"REFUSED", NowMs() - t0, was ? L" (was minimised)" : L""); return ok;
}
// After a switch the shell hands the focus to a window there, a little later. Switching on before that
// has happened makes it arrive late and pull the user back to the desktop in between.
static void LetFocusSettle() {
    int calm = 0; for (const double s = NowMs(); calm < 2 && NowMs() - s < 150;) { Sleep(8); HWND f = GetForegroundWindow(); DWORD c = 0; if (f) DwmGetWindowAttribute(f, DWMWA_CLOAKED, &c, sizeof c); calm = f && f != g_hwnd && !c ? calm + 1 : 0; }
}
// The window in front on this desktop, less those that are leaving it, or the desktop itself.
template <class F> static HWND TopHere(F left) {
    for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (!w.minimized && !left(w.h)) return GetLastActivePopup(w.h); return FindWindowW(L"Progman", nullptr);
}
// Windows leaves the keyboard with a window that is moved away, and what is typed would go to another desktop. The next one here
// gets it, or the desktop itself.
static void PassFocus(const std::vector<HWND>& gone) {
    auto left = [&](HWND h) { return std::find(gone.begin(), gone.end(), h) != gone.end(); }; const HWND f = GetForegroundWindow(); if (!f || !left(GetAncestor(f, GA_ROOTOWNER))) return;
    const HWND to = TopHere(left); INPUT none{INPUT_MOUSE}; for (int i = 0; i < 3; ++i) { SendInput(1, &none, sizeof none); SetForegroundWindow(to); for (int k = 0; k < 10; ++k) { if (GetForegroundWindow() != f) return; Sleep(5); } } Log(L"the keyboard stays with a window that was moved away");
}
// That a window has really gone
// there is asked for: the shell may say yes and leave it.
static void MoveWindows(VDesk& v, MoveJob& j) {
    static Microsoft::WRL::ComPtr<IVirtualDesktopManager> vdm; if (!vdm) CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm));
    const double t0 = NowMs(); if (g_testHangDesks) Sleep(INFINITE); j.ok.assign(j.w.size(), false); int n = 0; HRESULT hr = S_OK; bool to = !g_testRefuseMoves; if (to && j.make && !v.Create(&j.to)) { to = false; hr = v.last; }
    if (to) for (size_t i = j.w.size(); i-- > 0;) {
        if (!IsWindow(j.w[i])) continue; if (!v.Move(j.w[i], j.to)) { hr = v.last; continue; }
        GUID at{}; for (int k = 0; k < 20; ++k) { if (!vdm || FAILED(vdm->GetWindowDesktopId(j.w[i], &at)) || at == j.to) { j.ok[i] = true; ++n; break; } Sleep(10); }
    }
    Log(L"%d of %zu windows moved to %ls desktop: %ls 0x%08X after %.0f ms", n, j.w.size(), j.make ? L"a new" : L"another", n == (int)j.w.size() ? L"done" : L"REFUSED", (unsigned)hr, NowMs() - t0); j.state = n ? 1 : 2; SetEvent(g_wake); std::vector<HWND> gone; for (size_t i = 0; i < j.w.size(); ++i) if (j.ok[i]) gone.push_back(j.w[i]); if (n) PassFocus(gone);
}
static void DeskMain() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); VDesk v; Desks& g = g_desks;
    if (g_testNoDesks) v.last = E_NOINTERFACE; if (g_testNoDesks || !v.Connect()) Log(L"virtual desktops unavailable 0x%08X: showing the current one only", (unsigned)v.last);
    int seen = 0, did = 0, acted = 0, cur = -1; bool need = false; GUID lastTo{}; double lastAt = -1e9; int pulled = 0;
    auto same = [](const DeskList& a, const DeskList& b) { if (a.d.size() != b.d.size()) return false; for (size_t i = 0; i < a.d.size(); ++i) if (a.d[i].id != b.d[i].id) return false; return true; };
    for (;;) {
        GUID to{}; int s, a; HWND act;
        {
            std::unique_lock<std::mutex> l(g.m); auto due = [&] { return g_quit || g.asked != seen || g.seq != did || g.actSeq != acted || !g.edits.empty() || !g.moves.empty(); };
            if (g_visible) g.cv.wait_for(l, std::chrono::milliseconds(NowMs() - lastAt < 400 ? 40 : 250), due); else g.cv.wait(l, due);
            if (g_quit) return; if (g.asked != seen) { seen = g.asked; need = true; } s = g.seq; to = g.to; a = g.actSeq; act = g.act;
        }
        if (s != did) {   // only the latest request counts
            if (g_testHangDesks) Sleep(INFINITE); const bool ok = v.Switch(to); Desks::Result r; r.seq = s; r.ok = ok; r.at = NowMs(); const HRESULT hr = v.last; DeskList n; if (!ok) { v.List(n); Log(L"desktop switch failed 0x%08X", (unsigned)hr); }
            { std::lock_guard<std::mutex> l(g.m); if (ok) { for (size_t i = 0; i < g.list.d.size(); ++i) if (g.list.d[i].id == to) r.current = (int)i; } else r.current = n.current; g.res = r; cur = r.current; if (cur >= 0) g.list.current = cur; }
            did = s; SetEvent(g_wake); if (ok) { lastTo = to; lastAt = NowMs(); pulled = 0; LetFocusSettle(); } continue;
        }
        if (a != acted) { acted = a; BringToFront(act); continue; }
        { std::shared_ptr<MoveJob> j; { std::lock_guard<std::mutex> l(g.m); if (!g.moves.empty()) { j = g.moves.front(); g.moves.pop_front(); } } if (j) { MoveWindows(v, *j); WorkSoon(1000); SetEvent(g_wake); } }
        {   // one a round, and the list right after it: the row follows at once
            std::pair<bool, GUID> e; bool has = false; { std::lock_guard<std::mutex> l(g.m); if (!g.edits.empty()) { e = g.edits.front(); g.edits.pop_front(); has = true; } }
            if (has) { const double t0 = NowMs(); const bool ok = !g_testNoDesks && (e.first ? v.Create() : v.Remove(e.second)); Log(L"desktop %ls: %ls 0x%08X after %.0f ms", e.first ? L"added" : L"removed", ok ? L"done" : L"FAILED", (unsigned)v.last, NowMs() - t0); }
        }
        if (!need && !g_visible) continue;
        // On open, and four times a second while the view is up: the user can still switch, add or
        // remove desktops with the system's own shortcuts.
        DeskList n; bool real = true; if (g.one || g_testNoDesks || !v.List(n)) { if (!need) continue; n = DeskList{}; n.d.emplace_back(); n.current = 0; real = false; }
        if (n.current >= 0 && NowMs() - lastAt < 400 && pulled < 2 && n.d[n.current].id != lastTo && std::any_of(n.d.begin(), n.d.end(), [&](const DeskInfo& k) { return k.id == lastTo; })) { ++pulled; Log(L"pulled off the chosen desktop, going back"); v.Switch(lastTo); LetFocusSettle(); continue; }
        if (n.d.size() > kMaxDesks) { const int from = std::clamp(n.current - kMaxDesks / 2, 0, (int)n.d.size() - kMaxDesks); n.d = std::vector<DeskInfo>(n.d.begin() + from, n.d.begin() + from + kMaxDesks); n.current -= from; }
        if (real && !g.movable && !g_testNoMoves) g.movable = VDesk::Views() != nullptr;
        bool fresh = false;
        { std::lock_guard<std::mutex> l(g.m); if (g.seq != did) continue; if (need || !same(n, g.list)) { g.list = n; g.real = real; ++g.listGen; fresh = true; need = false; } }
        if (fresh) { cur = n.current; Post(CMD_DESKS); WakeWorker(); } else if (n.current != cur) { cur = n.current; { std::lock_guard<std::mutex> l(g.m); g.list.current = cur; } Post(CMD_DESKSYNC, cur); }
    }
}
