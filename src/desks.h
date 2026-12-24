// Desks thread: the only one that talks to explorer.exe about virtual desktops, so a slow or hung
// shell never holds up the animation. Renderer and worker see its results through g_desks.
#pragma once
#include "vdesk.h"

static std::mutex g_workM; static std::condition_variable g_workCv; static int g_workGen = 0;   // wakes the worker
static void WakeWorker() { { std::lock_guard<std::mutex> l(g_workM); ++g_workGen; } g_workCv.notify_one(); }

struct Desks {
    struct Result { int seq = 0; bool ok = false; double at = 0; int current = -1; };
    std::mutex m; std::condition_variable cv;
    int asked = 0;                       // bumped on every open
    DeskList list; int listGen = 0;      // what the last CMD_DESKS announced
    int seq = 0; GUID to{}; Result res;  // the latest switch request and how the last one went
    std::atomic<bool> one{false};        // show the current desktop only (no live picture to follow a switch with)

    void Ask() { { std::lock_guard<std::mutex> l(m); ++asked; } cv.notify_one(); }
    int Switch(const GUID& id) { int s; { std::lock_guard<std::mutex> l(m); to = id; s = ++seq; } cv.notify_one(); return s; }
    Result Last() { std::lock_guard<std::mutex> l(m); return res; }
};
static Desks g_desks; static bool g_testNoDesks = false, g_testHangDesks = false;

static void DeskMain() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); VDesk v; Desks& g = g_desks;
    if (g_testNoDesks) v.last = E_NOINTERFACE; if (g_testNoDesks || !v.Connect()) Log(L"virtual desktops unavailable 0x%08X: showing the current one only", (unsigned)v.last);
    int seen = 0, did = 0, cur = -1; bool need = false;
    auto same = [](const DeskList& a, const DeskList& b) { if (a.d.size() != b.d.size()) return false; for (size_t i = 0; i < a.d.size(); ++i) if (a.d[i].id != b.d[i].id) return false; return true; };
    for (;;) {
        GUID to{}; int s;
        {
            std::unique_lock<std::mutex> l(g.m); auto due = [&] { return g_quit || g.asked != seen || g.seq != did; };
            if (g_visible) g.cv.wait_for(l, std::chrono::milliseconds(250), due); else g.cv.wait(l, due);
            if (g_quit) return; if (g.asked != seen) { seen = g.asked; need = true; } s = g.seq; to = g.to;
        }
        if (s != did) {   // only the latest request counts
            if (g_testHangDesks) Sleep(INFINITE); const bool ok = v.Switch(to); Desks::Result r; r.seq = s; r.ok = ok; r.at = NowMs(); const HRESULT hr = v.last; DeskList n; if (!ok) { v.List(n); Log(L"desktop switch failed 0x%08X", (unsigned)hr); }
            { std::lock_guard<std::mutex> l(g.m); if (ok) { for (size_t i = 0; i < g.list.d.size(); ++i) if (g.list.d[i].id == to) r.current = (int)i; } else r.current = n.current; g.res = r; cur = r.current; }
            did = s; SetEvent(g_wake); continue;
        }
        if (!need && !g_visible) continue;
        // On open, and four times a second while the view is up: the user can still switch, add or
        // remove desktops with the system's own shortcuts.
        DeskList n; if (g.one || g_testNoDesks || !v.List(n)) { if (!need) continue; n = DeskList{}; n.d.emplace_back(); n.current = 0; }
        if (n.d.size() > kMaxDesks) { const int from = std::clamp(n.current - kMaxDesks / 2, 0, (int)n.d.size() - kMaxDesks); n.d = std::vector<DeskInfo>(n.d.begin() + from, n.d.begin() + from + kMaxDesks); n.current -= from; }
        bool fresh = false;
        { std::lock_guard<std::mutex> l(g.m); if (g.seq != did) continue; if (need || !same(n, g.list)) { g.list = n; ++g.listGen; fresh = true; need = false; } }
        if (fresh) { cur = n.current; Post(CMD_DESKS); WakeWorker(); } else if (n.current != cur) { cur = n.current; Post(CMD_DESKSYNC, cur); }
    }
}
