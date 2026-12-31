// Virtual desktop probe, VM only: it creates a desktop and switches back and forth.
// vdprobe            run everything, print findings
// vdprobe make N     make sure there are at least N desktops, print the current one
// vdprobe keep N     remove the desktops after the first N
// vdprobe go N       switch to desktop N
// vdprobe papers     the wallpaper of each desktop as the shell names it, and whether the file is there
// vdprobe paper <file> [display], colour <rrggbb>, slides <folder>   the wallpaper from now on: a picture (Windows 11: of this desktop only; 1, 2: of one display), a plain colour, a slideshow
// vdprobe cards      click cards with the real mouse; DesktopTilt must be running (2560x1440, default
//                    settings, Ctrl+Alt+D) and there must be three desktops
// vdprobe keys       Win+Tab: does the view come and go, and stay clear of Task View and Start
// vdprobe tab | q    press Win+Tab or Win+Shift+Q once, say whether the view is up
// vdprobe fs         an exclusive full-screen game for 15 seconds
// vdprobe manage     closing and pinning cards, the list while the view is up, keyboard and Win+Tab, Tab;
//                    default settings (Deploy -Keys), 2560x1440, three desktops, DesktopTilt running
// vdprobe quick      Win+Tab, Tab again and again, before the view has gone; same settings
// vdprobe behind     Win+Tab, Tab after a window opened behind the others because the user was busy in another one; same settings, about 20 s
// vdprobe grid       the grid layout with the keyboard: a lone Win, Win+Shift, the four directions, Q and E; same
//                    settings, run in C:\r beside the settings file, which must say layout = tilt
// vdprobe groups [tilt | mouse | pins | grid | back | many]   stacks of windows of one program, the second level of the grid and the keys of pinned windows; 2560x1440,
//                    default settings with the stacks (Deploy -Keys -Groups), no other window open. The other tests want none
// vdprobe taskbar [shot]   does the taskbar stay behind the view when the desktop changes: every way to change it, with and without a
//                    full-screen window on the first desktop, the taskbar always there and hidden by itself; 2560x1440, DesktopTilt
//                    running, Ctrl+Alt+D. "shot" only goes from the full-screen window to the second desktop and stays there for ten seconds
// vdprobe drag [tilt | cases | stack | grid | place | refuse | none | hang]   dragging windows onto other desktops with the real mouse; 2560x1440, default settings
//                    with the stacks (Deploy -Keys -Groups), layout = tilt. "refuse", "none" and "hang" want DesktopTilt started with --test-refuse-moves,
//                    --test-no-moves and --test-hang-desks, and only run when named; as administrator (admin.ps1) the windows are an administrator's
// vdprobe search     keyboard = search, which it writes to the settings file and takes back: typing finds a window, in both layouts, nothing of it gets
//                    to the window in front, and the keys that are left for the view; 2560x1440, default settings with the stacks (Deploy -Keys
//                    -Groups), layout = tilt, two desktops or more, no window pinned. As administrator (admin.ps1) the hook does not get the keys, only the hotkeys do
// vdprobe screen     the tilt layout with the real mouse on a screen of any shape, such as a monitor on its side: cards, the pinned column, the
//                    desktops, a drag, the search, Alt+Tab. As many desktops as there are ("make", "keep"), two or more; default settings (Deploy -Keys)
// vdprobe menu [tilt | end | stack | grid | place | keys | search | front | alt | admin]   Shift and the right button on a card: the menu of the window, with the real mouse; settings as for
//                    drag, run in C:\r beside the log, which says where the menu is. It ends only what it has started
// vdprobe demo       a tour with smooth mouse movement, to be recorded (2560x1440, three desktops)
// vdprobe child R    a window (R = red, G = green, D = green with a dialog in front) that repaints ten times a second; "child R own" says it is of
//                    a program of its own, so it does not lie in one stack with the others; "child R 1200" opens it that many ms later. M = three
//                    windows of one process, H = one that stops answering after a second and a half, K = one that writes the keys it gets to keys.txt
// vdprobe store      Settings and the calculator, on this and on another desktop, minimized, on all of them: one window each in the list.
//                    It needs no DesktopTilt and no screen of a certain size; about a minute
// vdprobe ghost      which windows there are for a program that does not answer, and whose they are
#include "../src/cards.h"
#include "../src/vdesk.h"
#include "../src/narrow.h"
#include <shobjidl_core.h>
#include <thread>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "windowscodecs.lib")

static bool g_red, g_stubborn, g_full, g_many, g_hung, g_keys; static int g_tick;
static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER && g_hung && g_tick > 14) Sleep(INFINITE);
    if (g_keys && (m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP) && !(m == WM_KEYDOWN && l & 0x40000000)) { FILE* f = nullptr; if (!fopen_s(&f, "keys.txt", "a") && f) { fprintf(f, "%02X%c ", (unsigned)w, m == WM_KEYDOWN || m == WM_SYSKEYDOWN ? 'd' : 'u'); fclose(f); } }
    if (m == WM_TIMER) { ++g_tick; InvalidateRect(h, nullptr, FALSE); return 0; }
    if (m == WM_PAINT) { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); RECT r; GetClientRect(h, &r); const int lo = (g_tick % 10) * 10; HBRUSH b = CreateSolidBrush(g_red ? RGB(200, 0, lo) : RGB(0, 200, lo)); FillRect(d, &r, b); DeleteObject(b); EndPaint(h, &p); return 0; }
    if (m == WM_CHAR || (m == WM_KEYDOWN && w != VK_LWIN && w != VK_SHIFT && w != VK_CONTROL && w != 0xE8)) SetPropW(h, L"VdKeys", (HANDLE)((INT_PTR)GetPropW(h, L"VdKeys") + 1));   // for Search; not the keys of Win+Tab itself, nor the empty one that keeps Start closed
    if (m == WM_CLOSE && g_stubborn) return 0;
    if (m == WM_DESTROY && !FindWindowExW(nullptr, h, L"VdMany", nullptr)) PostQuitMessage(0);
    return DefWindowProcW(h, m, w, l);
}
static const wchar_t* g_own;
static int Child(bool red, bool dialog) {
    g_red = red; WNDCLASSW c{}; c.lpfnWndProc = ChildProc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = g_many ? L"VdMany" : g_hung ? L"VdHung" : g_keys ? L"VdKeys" : g_full ? L"VdFull" : g_stubborn ? L"VdStubborn" : red ? L"VdRed" : dialog ? L"VdDialog" : L"VdGreen"; RegisterClassW(&c);
    const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN); HWND h = g_full ? CreateWindowW(c.lpszClassName, c.lpszClassName, WS_POPUP | WS_VISIBLE, 0, 0, W, H, nullptr, nullptr, c.hInstance, nullptr) : CreateWindowW(c.lpszClassName, c.lpszClassName, WS_OVERLAPPEDWINDOW | WS_VISIBLE, W / 4, H / 4, W / 2, H / 2, nullptr, nullptr, c.hInstance, nullptr);
    if (g_own) { static const PROPERTYKEY id = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5}; ComPtr<IPropertyStore> ps; PROPVARIANT v; const std::wstring s = std::wstring(L"Vd.") + c.lpszClassName; v.vt = VT_LPWSTR; v.pwszVal = (PWSTR)s.c_str(); if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(&ps)))) { ps->SetValue(id, v); ps->Commit(); } }
    if (g_many) for (int i = 0; i < 2; ++i) SetTimer(CreateWindowW(c.lpszClassName, i ? L"VdMany 3" : L"VdMany 2", WS_OVERLAPPEDWINDOW | WS_VISIBLE, W / 4 + 90 * (i + 1), H / 4 + 90 * (i + 1), W / 2, H / 2, nullptr, nullptr, c.hInstance, nullptr), 1, 100, nullptr);
    SetForegroundWindow(h); SetTimer(h, 1, 100, nullptr); if (dialog) MessageBoxW(h, L"dialog", L"VdBox", MB_OK); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); return 0;
}
static void Spawn(const wchar_t* a) { wchar_t p[MAX_PATH], c[600]; GetModuleFileNameW(nullptr, p, MAX_PATH); swprintf_s(c, L"\"%ls\" child %ls", p, a); STARTUPINFOW s{sizeof s}; PROCESS_INFORMATION i{}; if (CreateProcessW(nullptr, c, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s, &i)) { CloseHandle(i.hThread); CloseHandle(i.hProcess); } }
static DWORD Cloak(HWND h) { DWORD c = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c); return c; }
static void Who(const char* n) { HWND f = GetForegroundWindow(); wchar_t c[64] = L"-"; if (f) GetClassNameW(f, c, 64); printf("  %s: foreground %ls, cloaked %lu\n", n, c, f ? Cloak(f) : 0); }

struct Gpu {
    ComPtr<ID3D11Device> d; ComPtr<ID3D11DeviceContext> c; ComPtr<IDXGIOutput5> out; int W = 0, H = 0;
    bool Init() {
        ComPtr<IDXGIFactory1> f; CreateDXGIFactory1(IID_PPV_ARGS(&f)); ComPtr<IDXGIAdapter1> a; ComPtr<IDXGIOutput> o;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; ++i) if (a->EnumOutputs(0, &o) == S_OK) break; if (!o) return false; o.As(&out); DXGI_OUTPUT_DESC od; o->GetDesc(&od); W = od.DesktopCoordinates.right; H = od.DesktopCoordinates.bottom;
        if (FAILED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c))) return false;
        ComPtr<ID3D11Multithread> mt; c.As(&mt); mt->SetMultithreadProtected(TRUE); return true;
    }
    uint32_t Pixel(ID3D11Texture2D* t, int x, int y) {
        D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); CD3D11_TEXTURE2D_DESC sd(td.Format, 1, 1, 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ); ComPtr<ID3D11Texture2D> s; if (FAILED(d->CreateTexture2D(&sd, nullptr, &s))) return 0;
        D3D11_BOX b{(UINT)x, (UINT)y, 0, (UINT)x + 1, (UINT)y + 1, 1}; c->CopySubresourceRegion(s.Get(), 0, 0, 0, 0, t, 0, &b); D3D11_MAPPED_SUBRESOURCE m; if (FAILED(c->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) return 0; uint32_t v; memcpy(&v, m.pData, 4); c->Unmap(s.Get(), 0); return v & 0xffffff;
    }
};
static const char* Name(uint32_t v) { const int r = v >> 16 & 255, g = v >> 8 & 255; return r > 150 && g < 60 ? "RED" : g > 150 && r < 60 ? "GREEN" : "other"; }

// Switch while recording what desktop duplication sees at three places across the test windows.
static void Watch(Gpu& g, VDesk& v, const GUID& to, HWND overlay, const char* label) {
    ComPtr<IDXGIOutputDuplication> dup; const DXGI_FORMAT f = DXGI_FORMAT_B8G8R8A8_UNORM; HRESULT hr = g.out->DuplicateOutput1(g.d.Get(), 0, 1, &f, &dup); if (FAILED(hr)) { printf("%s: duplication 0x%08X\n", label, (unsigned)hr); return; }
    printf("%s\n", label); Who("before"); std::atomic<double> t0{0}, t1{0}; std::atomic<bool> ok{false};
    std::thread sw([&] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); Sleep(300); t0 = NowMs(); ok = v.Switch(to); t1 = NowMs(); });
    const double s = NowMs(); std::string prev; int frames = 0; double maxGap = 0, lastF = 0;
    while (NowMs() - s < 1500) {
        DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> r; hr = dup->AcquireNextFrame(20, &fi, &r); if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue; if (FAILED(hr)) { printf("  duplication lost 0x%08X at %.0f ms\n", (unsigned)hr, NowMs() - t0); break; }
        if (fi.LastPresentTime.QuadPart) {
            ComPtr<ID3D11Texture2D> t; r.As(&t); const double n = NowMs(); if (t0 > 0 && lastF) maxGap = std::max(maxGap, n - lastF); lastF = n; ++frames; std::string now;
            for (float x : {.28f, .5f, .72f}) { now += Name(g.Pixel(t.Get(), int(g.W * x), g.H / 2)); now += ' '; }
            if (now != prev) { printf("  %+7.1f ms  %s\n", t0 > 0 ? n - t0 : n - s - 300, now.c_str()); prev = now; }
        }
        dup->ReleaseFrame();
    }
    sw.join(); printf("  switch ok=%d hr=0x%08X, call took %.1f ms, %d frames, longest gap %.0f ms\n", (int)ok, (unsigned)v.last, t1 - t0, frames, maxGap); Who("after");
    if (overlay) printf("  overlay: visible %d, cloaked %lu, window at centre is overlay: %d\n", IsWindowVisible(overlay), Cloak(overlay), WindowFromPoint({g.W / 2, g.H / 2}) == overlay);
}
static void Window(Gpu& g, const wchar_t* cls) {   // does window capture work, and keep working, from another desktop
    HWND h = FindWindowW(cls, nullptr); printf("window capture of %ls (cloaked %lu): ", cls, h ? Cloak(h) : 0); if (!h) { printf("not found\n"); return; }
    static std::shared_ptr<CapHost> host; if (!host) { ComPtr<IDXGIDevice> x; ComPtr<IDXGIAdapter> a; DXGI_ADAPTER_DESC ad{}; g.d.As(&x); x->GetAdapter(&a); a->GetDesc(&ad); host = CapHost::Launch(ad.AdapterLuid); }   // the helper is this program too, see wmain
    WinCap c; if (!c.Start(host, h, false, 16)) { printf("Start failed\n"); return; } const double s = NowMs(); double first = 0; int distinct = 0; uint32_t last = 0;
    while (NowMs() - s < 2000) { if (c.Update(g.d.Get(), g.c.Get())) { if (!first) first = NowMs() - s; const uint32_t p = g.Pixel(c.tex.Get(), c.tw / 2, c.th / 2); if (p != last) { ++distinct; last = p; } } Sleep(5); }
    printf("%d frames, first after %.0f ms, %d different colours, last %06X (%s), %dx%d\n", c.frames, first, distinct, last, Name(last), c.tw, c.th);
}
// ---- cards
static void Hot() { INPUT in[6]{}; const WORD k[6] = {VK_CONTROL, VK_MENU, 'D', 'D', VK_MENU, VK_CONTROL}; for (int i = 0; i < 6; ++i) { in[i].type = INPUT_KEYBOARD; in[i].ki.wVk = k[i]; in[i].ki.dwFlags = i > 2 ? KEYEVENTF_KEYUP : 0; } SendInput(6, in, sizeof(INPUT)); }
static void Click(int x, int y, bool right = false) { SetCursorPos(x, y); Sleep(120); INPUT in[2]{}; in[0].type = in[1].type = INPUT_MOUSE; in[0].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN; in[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP; SendInput(2, in, sizeof(INPUT)); }
static bool Up() { const HWND h = FindWindowW(L"DesktopTilt.overlay", nullptr); return h && IsWindowVisible(h) && MonitorFromWindow(h, MONITOR_DEFAULTTONULL); }
static bool Until(bool up, int ms) { const double s = NowMs(); while (Up() != up) { if (NowMs() - s > ms) return false; Sleep(5); } return true; }
static constexpr float kCard = 292;   // how high the card of a window of 16:9 or a taller one is, as those of these tests are (CardPainter::High)
static bool FindCard(VDesk& v, const wchar_t* cls, int& y, HWND& hwnd) {   // same list and layout as the program's
    static ComPtr<IVirtualDesktopManager> vdm; if (!vdm) CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm)); DeskList l; if (!v.List(l)) return false;
    auto ws = ListWindows(l.current, [&](HWND h) { GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (size_t i = 0; i < l.d.size(); ++i) if (l.d[i].id == id) return (int)i; return -1; });
    std::vector<HWND> mine; for (auto& w : ws) if (w.desk == l.current || w.desk < 0) mine.push_back(w.h); const float n = (float)mine.size(), h = kCard, total = n * (h + 22) - 22, top = 720 + (total > 1200 ? -600 : -total / 2);
    for (size_t i = 0; i < mine.size(); ++i) { wchar_t c[64] = {}; GetClassNameW(mine[i], c, 64); if (!wcscmp(c, cls)) { y = (int)(top + h / 2 + i * (h + 22)); hwnd = mine[i]; return y < 1290; } } return false;
}
static int Cards(VDesk& v) {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; }; auto cls = [](HWND h) { wchar_t c[64] = L"-"; if (h) GetClassNameW(h, c, 64); return std::wstring(c); };
    auto pick = [&](const char* name, const wchar_t* c, int tile, bool close, auto good) {
        HWND h = nullptr; int y = 0; Hot(); if (!Until(true, 2000)) { check(name, false); printf("      did not open\n"); return; } Sleep(900); if (tile) { Click(998 + (tile - 2) * 252, 1270); Sleep(tile == 3 ? 420 : 800); }
        if (!FindCard(v, c, y, h)) { check(name, false); DeskList n; v.List(n); HWND w = FindWindowW(c, nullptr); int at = 0; GUID id{}; ComPtr<IVirtualDesktopManager> vdm; if (w && SUCCEEDED(CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm))) && SUCCEEDED(vdm->GetWindowDesktopId(w, &id))) for (size_t i = 0; i < n.d.size(); ++i) if (n.d[i].id == id) at = (int)i + 1;
            printf("      no card of %ls on desktop %d: window %s, on desktop %d\n", c, n.current + 1, !w ? "gone" : IsWindowVisible(w) ? "visible" : "hidden", at); Hot(); Until(false, 3000); return; }
        if (close) { DWORD pid; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); Sleep(900); check(name, Up()); Hot(); Until(false, 3000); Sleep(300); return; }
        const double t = NowMs(); Click(2230, y); const bool gone = Until(false, 3000); const double back = NowMs() - t - 120; Sleep(250); HWND f = GetForegroundWindow(); const bool ok = gone && good(h, f); check(name, ok); printf("      back after %.0f ms, foreground %ls, minimised %d, maximised %d\n", back, cls(f).c_str(), IsIconic(h), IsZoomed(h));
    };
    DeskList l; v.List(l); if (l.d.size() < 3) { printf("needs three desktops\n"); return 1; } auto front = [](HWND h, HWND f) { return f == h && !IsIconic(h); };
    auto go = [&](int i) { for (int k = 0; k < 5; ++k) { v.Switch(l.d[i].id); Sleep(700); DeskList n; if (v.List(n) && n.current == i) break; } };   // as administrator, the console of the task may open just now and pull Windows 10 back
    go(2); Spawn(L"D"); Sleep(1200); go(0); Spawn(L"R"); Sleep(900); Spawn(L"G"); Sleep(1200);
    pick("window behind another", L"VdRed", 0, false, front);
    ShowWindowAsync(FindWindowW(L"VdGreen", nullptr), SW_MINIMIZE); Sleep(500); pick("minimised window", L"VdGreen", 0, false, front);
    { HWND g = FindWindowW(L"VdGreen", nullptr); ShowWindowAsync(g, SW_MAXIMIZE); Sleep(400); ShowWindowAsync(g, SW_MINIMIZE); Sleep(500); } pick("minimised from maximised", L"VdGreen", 0, false, [&](HWND h, HWND f) { return front(h, f) && IsZoomed(h); });
    pick("another desktop, in a hurry, with a dialog", L"VdDialog", 3, false, [&](HWND h, HWND f) { DeskList n; return v.List(n) && n.current == 2 && GetWindow(f, GW_OWNER) == h; });
    v.Switch(l.d[0].id); Sleep(700);
    if (IsUserAnAdmin()) {   // injected input only gets past Task Manager from here
        ShellExecuteW(nullptr, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL); Sleep(3000); HWND m = FindWindowW(L"TaskManagerWindow", nullptr); ShowWindowAsync(m, SW_MINIMIZE); Sleep(600); printf("      Task Manager minimised: %d\n", IsIconic(m));
        pick("Task Manager, minimised", L"TaskManagerWindow", 0, false, front); PostMessageW(m, WM_CLOSE, 0, 0); Sleep(700);
    }
    pick("window killed meanwhile: the view stays", L"VdRed", 0, true, front);
    printf("%d failed\n", bad); return bad;
}
// ---- Win+Tab and the demo
static void Keys(std::initializer_list<WORD> k) { std::vector<INPUT> in; for (WORD v : k) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = v; in.push_back(i); } for (size_t n = in.size(); n-- > 0;) { INPUT i = in[n]; i.ki.dwFlags = KEYEVENTF_KEYUP; in.push_back(i); } for (auto& i : in) { SendInput(1, &i, sizeof i); Sleep(15); } }
static int KeyTest() {
    auto where = [] { wchar_t c[64] = L"-"; if (HWND f = GetForegroundWindow()) GetClassNameW(f, c, 64); return std::wstring(c); }; int bad = 0; const auto home = where();
    auto step = [&](const char* n, bool up) { Sleep(900); const auto w = where(); const bool ok = Up() == up && w == home; bad += !ok; printf("%s: %s (view %s, foreground %ls)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", w.c_str()); };
    Keys({VK_LWIN, VK_TAB}); step("Win+Tab opens the view, not Task View", true); Keys({VK_LWIN, VK_TAB}); step("Win+Tab goes back, Start stays closed", false); Keys({VK_LWIN, VK_SHIFT, 'Q'}); step("Win+Shift+Q opens", true); Keys({VK_LWIN, VK_SHIFT, 'Q'}); step("and goes back", false);
    { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = VK_LWIN; SendInput(1, &i, sizeof i); for (int k = 0; k < 8; ++k) { INPUT t{INPUT_KEYBOARD}; t.ki.wVk = VK_TAB; SendInput(1, &t, sizeof t); Sleep(40); } INPUT u[2]{}; u[0].type = u[1].type = INPUT_KEYBOARD; u[0].ki.wVk = VK_TAB; u[1].ki.wVk = VK_LWIN; u[0].ki.dwFlags = u[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, u, sizeof(INPUT)); } step("holding it down opens once", true); Keys({VK_ESCAPE}); step("Esc goes back", false); printf("%d failed\n", bad); return bad;
}
static const wchar_t* Cls(HWND h) { static wchar_t c[64]; c[0] = 0; if (h) GetClassNameW(h, c, 64); return c; }
// Where a point of a card is on the screen: the same perspective as the program's.
static POINT OnScreen(bool pin, float x, float y) {
    const float W = 2560, H = 1440, D = 1.15f * W; const Plane p = MakePlane(MakePose(pin ? .743f : .872f, .5f, 1, -20, 0, W, H, D), W, H, D); float c[4]; for (int i = 0; i < 4; ++i) c[i] = p.a[i] + p.b[i] * x + p.c[i] * y; return {(LONG)((c[0] / c[3] + 1) / 2 * W), (LONG)((1 - c[1] / c[3]) / 2 * H)};
}
static float Slot(int i, int n, float h, float gap) { const float total = n * (h + gap) - gap; return (total > 1200 ? -600 : -total / 2) + h / 2 + i * (h + gap); }
static int Manage(VDesk& v) {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow())); bad += !ok; fflush(stdout); };
    auto find = [](const wchar_t* c) { return FindWindowW(c, nullptr); }; auto gone = [&](HWND h, int ms) { for (const double s = NowMs(); IsWindow(h);) { if (NowMs() - s > ms) return false; Sleep(10); } return true; }; auto front = [&](const wchar_t* c) { return !wcscmp(Cls(GetForegroundWindow()), c); };
    auto open = [&] { Keys({VK_LWIN, VK_SHIFT, 'Q'}); const bool u = Until(true, 2000); Sleep(1100); return u; }; auto tap = [](WORD k) { Keys({k}); Sleep(120); };
    auto click = [&](bool pin, int i, int n, float h, int btn) { const float w = pin ? 180.f : 440.f, m = pin ? 17.f : 25.f, step = pin ? 26.f : 36.f, y = Slot(i, n, h, pin ? 16.f : 22.f); const POINT p = OnScreen(pin, btn ? w / 2 - (m + (btn - 1) * step) : 0, btn ? y - h / 2 + (pin ? 17 : 22) : y); Click(p.x, p.y); };
    const float ps = 34 + std::round((180.f - 14) * 9 / 16) + 7; DeskList l; if (!v.List(l) || l.d.size() < 3) { printf("needs three desktops\n"); return 1; } v.Switch(l.d[0].id); Sleep(800);
    Spawn(L"S"); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = find(L"VdRed"), G = find(L"VdGreen"), S = find(L"VdStubborn");   // front to back: red, green, stubborn
    std::vector<HWND> L; HWND pinned = nullptr; auto list = [&] {   // the column, top to bottom, as it will be when the view opens
        static ComPtr<IVirtualDesktopManager> vdm; if (!vdm) CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm)); DeskList d; v.List(d); L.clear();
        for (auto& w : ListWindows(d.current, [&](HWND h) { GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (size_t i = 0; i < d.d.size(); ++i) if (d.d[i].id == id) return (int)i; return -1; })) if ((w.desk == d.current || w.desk < 0) && w.h != pinned) L.push_back(w.h); };
    auto at = [&](HWND h) { return (int)(std::find(L.begin(), L.end(), h) - L.begin()); }; auto size = [&] { return (int)L.size(); }; auto fg = [&](HWND h) { Sleep(400); return h && GetForegroundWindow() == h; }; const float h = kCard;
    auto start = [&] { list(); return open(); };
    check("opens", start()); printf("      %d windows, cards %.0f high, red is number %d\n", size(), h, at(R)); if (at(R) >= size()) return 1;
    click(false, at(R), size(), h, 1); check("the cross closes a window, the view stays", gone(R, 2000) && Up()); Sleep(900); L.erase(L.begin() + at(R));
    Spawn(L"R"); for (int i = 0; i < 40 && !(R = find(L"VdRed")); ++i) Sleep(50); Sleep(1300); L.insert(L.begin(), R); click(false, 0, size(), h, 0); check("a window opened meanwhile has a card that works", Until(false, 3000) && fg(R));
    start(); click(false, at(S), size(), h, 1); Sleep(3000); check("one that will not close stays", IsWindow(S) && Up());
    click(false, at(G), size(), h, 2); Sleep(900); pinned = G; check("the pin does not close or switch", IsWindow(G) && Up()); if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { const POINT q = OnScreen(true, 0, 0); SetCursorPos(q.x, q.y); Sleep(9000); }
    tap('E'); Sleep(1000); v.List(l); check("E: the next desktop", l.current == 1 && Up()); click(true, 0, 1, ps, 0); const bool back = Until(false, 3000); const bool f1 = fg(G); v.List(l); check("a pinned card works from another desktop", back && l.current == 0 && f1);
    start(); tap('Q'); v.List(l); check("Q on the first desktop does nothing", l.current == 0 && Up()); check("the pin is still there next time", at(G) == size()); click(true, 0, 1, ps, 2); Sleep(900); pinned = nullptr; tap(VK_ESCAPE); Until(false, 2000); Sleep(300);
    start(); HWND want = L[1]; tap('S'); tap('S'); tap('S'); tap('W'); tap(VK_SPACE); check("S S S W Space: the second card", Until(false, 3000) && fg(want));
    auto down = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(25); };
    auto hold = [&](std::initializer_list<int> steps, int pause) { list(); want = L.size() > 1 ? L[1] : nullptr; down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(pause); for (int s : steps) { if (s < 0) down(VK_LSHIFT, false); down(VK_TAB, false); down(VK_TAB, true); if (s < 0) down(VK_LSHIFT, true); Sleep(pause); } down(VK_LWIN, true); };
    hold({}, 600); Sleep(500); check("Win+Tab once: stays", Up()); Keys({VK_LWIN, VK_TAB}); check("and again: goes back", Until(false, 2000)); Sleep(300);
    hold({1}, 500); check("Win kept down, Tab, Tab: the window before", Until(false, 3000) && fg(want));
    hold({1}, 30); check("the same in a hurry", Until(false, 3000) && fg(want));
    hold({1, 1, -1}, 200); check("Tab, Tab, Shift+Tab", Until(false, 3000) && fg(want));
    // the letters belong to the window again right after choosing
    open(); tap('S'); Keys({VK_SPACE}); Sleep(60); { const bool free = RegisterHotKey(nullptr, 7, 0, 'W') != 0; if (free) UnregisterHotKey(nullptr, 7); check("letters are free again at once", free); } Until(false, 3000); Sleep(300);
    for (HWND w : {R, G, S}) if (IsWindow(w)) { DWORD pid; GetWindowThreadProcessId(w, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); } printf("%d failed\n", bad); return bad;
}
// Win+Tab, Tab over and over, the next one while the view still flies back; and with a window that is
// always on top. Each round must land on the window used before, as Alt+Tab does.
static int Quick(VDesk& v) {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow())); bad += !ok; };
    DeskList l; v.List(l); v.Switch(l.d[0].id); Sleep(700); Spawn(L"S"); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr), S = FindWindowW(L"VdStubborn", nullptr);
    auto down = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); }; auto go = [&](int gap) {  down(VK_LWIN, false); Sleep(gap); for (int i = 0; i < 2; ++i) { down(VK_TAB, false); Sleep(gap); down(VK_TAB, true); Sleep(gap); } down(VK_LWIN, true); };
    for (int i = 0; i < 4; ++i) {   // begin on one of the two: what is in front may have no card to come back to
        HWND f = GetForegroundWindow(); if (f == R || f == G) break; DWORD cl = 0; DwmGetWindowAttribute(f, DWMWA_CLOAKED, &cl, sizeof cl); RECT r{}; GetWindowRect(f, &r); printf("in front: %ls, visible %d, cloaked %lu, minimised %d, style %lx, %ldx%ld\n", Cls(f), IsWindowVisible(f), cl, IsIconic(f), (long)GetWindowLongW(f, GWL_EXSTYLE), r.right - r.left, r.bottom - r.top); go(60); Until(false, 2500); Sleep(500);
    }
    for (int gap : {15, 30, 60}) for (int pause : {80, 200, 350, 500}) for (int rounds : {2, 3}) { if (Up()) { Keys({VK_ESCAPE}); Until(false, 2000); } Sleep(300); const HWND from = GetForegroundWindow(), other = from == R ? G : R; if (from != R && from != G) { printf("FAIL: starts on %ls\n", Cls(from)); ++bad; } std::wstring way; for (int i = 0; i < rounds; ++i) { go(gap); Sleep(pause); way += std::wstring(L" > ") + Cls(GetForegroundWindow()) + (Up() ? L"*" : L""); } const bool d = Until(false, 2000); Sleep(300); HWND want = rounds == 2 ? from : other; char n[80]; sprintf_s(n, "%d rounds, keys %d ms apart, %d ms between", rounds, gap, pause); check(n, d && GetForegroundWindow() == want); if (GetForegroundWindow() != want) printf("      %ls%ls\n", Cls(from), way.c_str()); }
    if (Up()) { Keys({VK_ESCAPE}); Until(false, 2000); } SetWindowPos(S, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); Sleep(400); const HWND from = GetForegroundWindow(); go(40); const bool d = Until(false, 2000); Sleep(300); check("a window that is always on top does not get in the way", d && GetForegroundWindow() == (from == R ? G : R));
    for (HWND w : {R, G, S}) if (IsWindow(w)) { DWORD pid; GetWindowThreadProcessId(w, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); } printf("%d failed\n", bad); return bad;
}
// For the tests that count on their two windows being the ones used last, whatever else is open: a window made by a program
// that was not in front stays behind.
static void Front(HWND w) { const DWORD f = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), me = GetCurrentThreadId(); AttachThreadInput(me, f, TRUE); SetForegroundWindow(w); BringWindowToTop(w); AttachThreadInput(me, f, FALSE); Sleep(500); }
// A program that is slow to start, and the user goes on in another window: its window opens behind that one. Windows says then that it is in
// front, and says nothing when it really comes to the front for the first time, by a click or by Alt+Tab.
static int Behind(VDesk& v) {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (foreground %ls)\n", ok ? "ok  " : "FAIL", n, Cls(GetForegroundWindow())); bad += !ok; };
    auto key = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(40); };
    auto place = [](HWND w, int n) { SetWindowPos(w, nullptr, 40 + 640 * n, 120, 600, 500, SWP_NOZORDER | SWP_NOACTIVATE); Sleep(200); }; auto click = [](HWND w) { RECT r; GetWindowRect(w, &r); Click(r.left + 200, r.top + 16); Sleep(400); return GetForegroundWindow() == w; };
    auto before = [&] { key(VK_LWIN, false); for (int i = 0; i < 2; ++i) { key(VK_TAB, false); key(VK_TAB, true); Sleep(300); } key(VK_LWIN, true); const bool d = Until(false, 2500); Sleep(400); return d ? GetForegroundWindow() : nullptr; };
    auto end = [](HWND w) { DWORD pid = 0; GetWindowThreadProcessId(w, &pid); if (HANDLE p = pid ? OpenProcess(PROCESS_TERMINATE, FALSE, pid) : nullptr) { TerminateProcess(p, 0); CloseHandle(p); } Sleep(300); };
    DeskList l; v.List(l); v.Switch(l.d[0].id); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(700); const HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr); HWND S = nullptr; place(R, 0); place(G, 1);
    auto late = [&] { Spawn(L"S 1200"); Sleep(500); const bool r = click(R); Sleep(1300); S = FindWindowW(L"VdStubborn", nullptr); if (S) place(S, 2); check("a window opens behind the one in use", r && S && IsWindowVisible(S) && GetForegroundWindow() == R); };
    check("two windows, one used after the other", click(R) && click(G) && click(R)); late();
    check("it does not count as used: Win+Tab, Tab goes to the one before", before() == G);
    check("it comes to the front with a click, then another one", click(S) && click(R)); check("Win+Tab, Tab goes to it", before() == S);
    end(S); check("again", click(G) && click(R)); late(); std::wstring way; for (int n = 1; n < 6 && GetForegroundWindow() != S; ++n) { key(VK_MENU, false); for (int i = 0; i < n; ++i) { key(VK_TAB, false); key(VK_TAB, true); Sleep(150); } key(VK_MENU, true); Sleep(600); way += std::wstring(L" > ") + Cls(GetForegroundWindow()); }
    check("it comes to the front with Alt+Tab, then another one with a click", GetForegroundWindow() == S && click(R)); printf("      Alt+Tab:%ls\n", way.c_str()); check("Win+Tab, Tab goes to it", before() == S);
    for (HWND w : {R, G, S}) end(w); printf("%d failed\n", bad); return bad;
}
// Without Win: Tab takes the chosen card or goes back. A lone Shift once changed to a layout of widgets,
// where there are no cards to choose; the first version comes without it, so the cards must stay.
static int Leave() {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow())); bad += !ok; }; Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr); Front(G); Front(R); HWND a = GetForegroundWindow(), b = a == R ? G : R;   // in front, and the one behind it
    auto open = [&] { Keys({VK_LWIN, VK_TAB}); Until(true, 2000); Sleep(1000); }; auto done = [&](HWND w) { const bool d = Until(false, 2500); Sleep(300); return d && GetForegroundWindow() == w; }; auto tap = [](WORD k) { Keys({k}); Sleep(120); };
    open(); tap(VK_TAB); check("Tab with nothing chosen: back", done(a)); open(); tap('S'); tap('S'); tap(VK_TAB); check("S S Tab: the second card", done(b)); std::swap(a, b);
    open(); tap(VK_SHIFT); Sleep(700); check("Shift: still up", Up()); tap('S'); tap('S'); tap(VK_TAB); check("Shift changes nothing", done(b)); std::swap(a, b);
    open(); Keys({VK_SHIFT, 'X'}); Sleep(200); { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = VK_SHIFT; SendInput(1, &i, sizeof i); Sleep(900); i.ki.dwFlags = KEYEVENTF_KEYUP; SendInput(1, &i, sizeof i); } Sleep(500); tap('S'); tap('S'); tap(VK_TAB); check("Shift+X, or Shift held long: no change", done(b)); std::swap(a, b);
    for (int k = 0; k < 2; ++k) { Keys({VK_LWIN, VK_SHIFT, 'Q'}); Until(k == 0, 2500); Sleep(900); } open(); tap('S'); tap('S'); tap(VK_TAB); check("nor by Win+Shift+Q", done(b));
    for (HWND w : {R, G}) if (IsWindow(w)) PostMessageW(w, WM_CLOSE, 0, 0); printf("%d failed\n", bad); return bad;
}
static int Other() {   // for test\\keys.ps1: the changed keys work, the usual ones go to the window
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; }; Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr); Front(G); Front(R); auto top = [&] { Sleep(400); return GetForegroundWindow(); };
    auto free = [](UINT k) { const bool f = RegisterHotKey(nullptr, 7, 0, k) != 0; if (f) UnregisterHotKey(nullptr, 7); return f; }; auto down = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(25); };
    Keys({VK_LWIN, VK_SHIFT, 'Q'}); Until(true, 2000); Sleep(1000); check("W, S, Tab and Space are left alone", free('W') && free('S') && free(VK_TAB) && free(VK_SPACE)); check("J, K and Enter are taken", !free('J') && !free('K') && !free(VK_RETURN));
    Keys({'J'}); Sleep(100); Keys({'J'}); Sleep(100); Keys({VK_RETURN}); check("J J Enter: the second card", Until(false, 3000) && top() == G);
    down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(500); down(VK_DOWN, false); down(VK_DOWN, true); Sleep(200); down(VK_LWIN, true); check("Win+Tab, then Down with Win kept down", Until(false, 3000) && top() == R);
    for (HWND w : {R, G}) if (IsWindow(w)) PostMessageW(w, WM_CLOSE, 0, 0); printf("%d failed\n", bad); return bad;
}
// The grid layout, and the two keys that came with it. The layout is read from the settings file beside this program, where
// DesktopTilt keeps it.
static std::string InFile(const char* key) { std::string v = "?"; FILE* f = nullptr; if (fopen_s(&f, "DesktopTilt.ini", "rb") || !f) return v; char l[1024]; const size_t n = strlen(key); while (fgets(l, sizeof l, f)) if (!strncmp(l, key, n) && l[n] == ' ') { char b[32] = {}; if (sscanf_s(l + n, " = %31s", b, 32) == 1) v = b; } fclose(f); return v; }
static std::string LayoutInFile() { std::string v = "?"; FILE* f = nullptr; if (fopen_s(&f, "DesktopTilt.ini", "rb") || !f) return v; char l[1024]; while (fgets(l, sizeof l, f)) if (!strncmp(l, "layout", 6)) { char b[32] = {}; if (sscanf_s(l, "layout = %31s", b, 32) == 1) v = b; } fclose(f); return v; }
static int Grid(VDesk& v) {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls, layout %s)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow()), LayoutInFile().c_str()); bad += !ok; };
    Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr);
    Front(G); Front(R); HWND a = GetForegroundWindow(), b = a == R ? G : R; if (a != R) printf("the red window is not in front: %ls\n", Cls(a));   // in front, and the one behind it
    auto open = [&] { Keys({VK_LWIN, VK_TAB}); Until(true, 2000); Sleep(1100); }; auto done = [&](HWND w) { const bool d = Until(false, 2500); Sleep(400); return d && GetForegroundWindow() == w; }; auto tap = [](WORD k) { Keys({k}); Sleep(150); };
    auto desk = [&] { DeskList l; return v.List(l) ? l.current : -1; }; const int home = desk(); DeskList dl; v.List(dl); const int n = (int)dl.d.size();
    check("starts in the tilt layout", LayoutInFile() == "tilt");
    open(); tap(VK_LWIN); check("a lone Win: back, and Start stays shut", done(a)); Sleep(300);
    open(); Keys({VK_LWIN, 0xE9}); Sleep(700); check("Win with another key is not a lone Win", Up()); tap(VK_ESCAPE); Until(false, 2500); Sleep(500);
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1200); check("Win+Shift: the grid layout, kept in the file", Up() && LayoutInFile() == "grid");
    tap('D'); tap('D'); tap(VK_SPACE); check("grid: D D Space, the second window", done(b)); std::swap(a, b);
    open(); tap('S'); tap(VK_SPACE); check("opens in the grid again; S Space, the first window", LayoutInFile() == "grid" && done(a));
    open(); tap('D'); tap('D'); tap('A'); tap('A'); tap('D'); tap(VK_TAB); check("grid: D D A A D Tab, round the end and back to the first", done(a));
    { auto down = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(25); };
      down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(600); down(VK_TAB, false); down(VK_TAB, true); Sleep(300); down(VK_LWIN, true); check("grid: Win kept down, Tab Tab, the window used before", done(b)); std::swap(a, b); }
    open(); if (n > 1) { tap('E'); Sleep(1200); const int e = desk(); tap('Q'); Sleep(1200); check("grid: E and Q change the desktop, the view stays", Up() && e == (home + 1 < n ? home + 1 : home) && desk() == home); }
    Keys({VK_SHIFT, VK_LWIN}); Sleep(1200); check("Shift then Win: back to the tilt layout", Up() && LayoutInFile() == "tilt");
    if (n > 1) { tap('D'); tap('D'); Sleep(1200); const int e = desk(); tap('A'); Sleep(1200); const int f = desk(); tap('E'); Sleep(1200); const int g = desk(); tap('Q'); Sleep(1200); check("tilt: A and D leave the desktop alone, E and Q change it", Up() && e == home && f == home && g == (home + 1 < n ? home + 1 : home) && desk() == home); }
    tap(VK_ESCAPE); check("Esc: back", Until(false, 2500));
    for (HWND w : {R, G}) if (IsWindow(w)) PostMessageW(w, WM_CLOSE, 0, 0); printf("%d failed\n", bad); return bad;
}
// The grid arranged by place, which the settings file says: the arrows where there are no rows, and a click on a window where it is to be. Three windows
// far apart: red at the top left, green at the top right, the stubborn one at the bottom in the middle.
static bool ToFile(const char* key, const char* to) { std::string s; { FILE* f = nullptr; if (fopen_s(&f, "DesktopTilt.ini", "rb") || !f) return false; char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n); fclose(f); } size_t i = s.find(std::string("\n") + key + " ="); if (i == std::string::npos) return false; const size_t e = s.find('\n', ++i); s.replace(i, (e == std::string::npos ? s.size() : e) - i, std::string(key) + " = " + to + "\r"); FILE* f = nullptr; if (fopen_s(&f, "DesktopTilt.ini", "wb") || !f) return false; const bool ok = fwrite(s.data(), 1, s.size(), f) == s.size(); fclose(f); return ok; }
static int Place(VDesk& v) {
    if (GetSystemMetrics(SM_CXSCREEN) != 2560 || GetSystemMetrics(SM_CYSCREEN) != 1440) { printf("FAIL: the screen is %d x %d, not 2560 x 1440: the mouse would miss (VMware changes it with its window)\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); return 1; }
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls, %s)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow()), InFile("grid_arrange").c_str()); bad += !ok; fflush(stdout); };
    DeskList l; v.List(l); v.Switch(l.d[0].id); Sleep(700); Spawn(L"S"); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr), S = FindWindowW(L"VdStubborn", nullptr);
    std::vector<HWND> others; for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (w.h != R && w.h != G && w.h != S && !Cloak(w.h)) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); }
    MoveWindow(R, 60, 60, 1100, 640, TRUE); MoveWindow(G, 1420, 60, 1100, 640, TRUE); MoveWindow(S, 760, 640, 1100, 640, TRUE); Sleep(400);
    auto order = [&] { Front(S); Front(G); Front(R); SetCursorPos(300, 1300); }; auto tap = [](WORD k) { Keys({k}); Sleep(200); }; auto open = [&] { Keys({VK_LWIN, VK_TAB}); const bool u = Until(true, 2000); Sleep(1300); return u; }; auto done = [&](HWND w) { const bool d = Until(false, 2500); Sleep(400); return d && GetForegroundWindow() == w; };
    auto shot = [&](const char* n) { if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { printf("hold %s\n", n); fflush(stdout); Sleep(4000); } }; const POINT corner{2560 - 90 - 52, 28};
    order(); open(); if (LayoutInFile() != "grid") { Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); } check("starts in the grid, in rows", Up() && LayoutInFile() == "grid" && InFile("grid_arrange") == "rows"); shot("place-rows"); Click(corner.x, corner.y); check("no button at the top right: a click there goes back", done(R) && InFile("grid_arrange") == "rows");
    check("by place, in the file", ToFile("grid_arrange", "place")); order(); check("the next opening is by place", open()); shot("place-place");
    Click(1280, 860); check("a click low in the middle: the window that lies there", done(S));
    order(); check("opens again", open()); Click(500, 330); check("a click at the top left: the red one", done(R));
    auto keys = [&](const char* what, const char* k, HWND w) { order(); open(); tap('D'); for (; *k; ++k) tap((WORD)*k); shot(what); tap(VK_SPACE); check(what, done(w)); };   // the first key chooses the first one, red
    keys("D: red, and Space goes there", "", R); keys("D from red: green", "D", G); keys("D D: no further than green", "DD", G); keys("S from red: the one below", "S", S); keys("D S A: round over the one below", "DSA", R); keys("D A: back to red", "DA", R);
    order(); open(); Click(1280, 860, true); check("the right button goes back", done(R));
    order(); open(); PostMessageW(G, WM_CLOSE, 0, 0); Sleep(1500); check("a window closes while the view is up", Up() && !IsWindow(G)); shot("place-closed"); tap(VK_ESCAPE); check("Esc: back", Until(false, 2500));
    check("in rows, in the file", ToFile("grid_arrange", "rows")); order(); check("opens in rows again", open()); shot("place-rows-again"); tap(VK_ESCAPE); check("Esc: back from the rows", Until(false, 2500));
    for (HWND k : {R, G, S}) if (IsWindow(k)) { DWORD pid; GetWindowThreadProcessId(k, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); } for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
// Three windows of one program: this one's. All of them are one stack, in the middle of the column and of the grid.
static int Groups(VDesk& v, const std::wstring& part) {   // part: tilt, mouse, pins, grid, back or many; empty: all of them, one after the other
    if (GetSystemMetrics(SM_CXSCREEN) != 2560 || GetSystemMetrics(SM_CYSCREEN) != 1440) { printf("FAIL: the screen is %d x %d, not 2560 x 1440: the mouse would miss (VMware changes it with its window)\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); return 1; }
    auto want = [&](const wchar_t* p) { return part.empty() || part == p; };
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls, layout %s)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow()), LayoutInFile().c_str()); bad += !ok; fflush(stdout); };
    DeskList l; v.List(l); v.Switch(l.d[0].id); Sleep(700); Spawn(L"S"); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr), S = FindWindowW(L"VdStubborn", nullptr);
    std::vector<HWND> others; for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (w.h != R && w.h != G && w.h != S && !Cloak(w.h)) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); } Sleep(300);   // the terminal this runs in, for one; back at the end
    auto order = [&] { Front(S); Front(G); Front(R); }; auto tap = [](WORD k) { Keys({k}); Sleep(200); }; auto down = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(25); };
    auto open = [&] { Keys({VK_LWIN, VK_TAB}); const bool u = Until(true, 2000); Sleep(1200); return u; }; auto done = [&](HWND w) { const bool d = Until(false, 2500); Sleep(400); return d && GetForegroundWindow() == w; }; auto hover = [](POINT p) { SetCursorPos(p.x + 3, p.y); Sleep(30); SetCursorPos(p.x, p.y); Sleep(700); };
    const float step = .62f * 440, w = 440; const POINT mid = OnScreen(false, 0, 0), away{300, 60}; auto strip = [&](int i) { return OnScreen(false, -i * step - w / 2 + step * .35f, 30); };
    auto shot = [&](const char* n) { if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { printf("hold %s\n", n); fflush(stdout); Sleep(4000); } };
    if (want(L"tilt")) {
    order(); SetCursorPos(away.x, away.y); check("tilt: opens", open()); shot("stack"); Click(mid.x, mid.y); check("tilt: a click on the stack at once, its first window", done(R));
    for (int i : {1, 2}) { order(); SetCursorPos(away.x, away.y); open(); hover(mid); if (i == 1) shot("fan"); const POINT p = strip(i); hover(p); Click(p.x, p.y); check(i == 1 ? "tilt: spread out, the second window" : "tilt: spread out, the third window", done(i == 1 ? G : S)); }
    order(); SetCursorPos(away.x, away.y); open(); { const POINT p = strip(2); hover(p); Click(p.x, p.y); } check("tilt: not spread out, there is no card there", GetForegroundWindow() == R); if (Up()) { tap(VK_ESCAPE); Until(false, 2500); } Sleep(300);
    order(); SetCursorPos(away.x, away.y); open(); tap('S'); tap('A'); shot("fan-keys"); tap(VK_SPACE); check("tilt: S A Space, the second window", done(G));
    auto keys = [&](const char* what, const char* k, HWND w) { order(); open(); for (; *k; ++k) tap((WORD)*k); tap(VK_SPACE); check(what, done(w)); };
    keys("tilt: S A A A Space, the last one and no further", "SAAA", S); keys("tilt: A A D Space, there and back", "AAD", R); keys("tilt: S A D D Space, the first one and no further", "SADD", R); keys("tilt: S A S Space, the stack is one place, and there is no other to go to", "SAS", G);
    { order(); const POINT p = OnScreen(false, -step + w / 2 - 40, 30); SetCursorPos(p.x, p.y); open(); tap('S'); tap('A'); Sleep(600); INPUT in[2]{}; in[0].type = in[1].type = INPUT_MOUSE; in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN; in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(2, in, sizeof(INPUT)); check("tilt: S A, then a click on the first beside it: the first, which still lies in front", done(R)); SetCursorPos(away.x, away.y); }
    order(); Keys({VK_LWIN, VK_TAB}); Sleep(40); Keys({'S'}); Keys({'A'}); Keys({VK_SPACE}); check("tilt: S A Space in a hurry", done(G));
    order(); down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(600); down(VK_TAB, false); down(VK_TAB, true); Sleep(300); down(VK_LWIN, true); check("tilt: Win kept down, Tab Tab, still window by window", done(G));
    }
    if (want(L"mouse")) {   // the keys and the mouse together: what was used last has the one card that stands out
    order(); open(); tap('S'); tap('A'); hover(strip(2)); shot("mouse-after-keys"); tap(VK_SPACE); check("tilt: S A, the mouse to the third, Space: the third", done(S)); SetCursorPos(away.x, away.y);
    order(); open(); hover(mid); tap('S'); tap('A'); Sleep(500); shot("keys-after-mouse"); tap(VK_SPACE); check("tilt: the mouse lies on the first, S A Space: the second", done(G));
    order(); open(); { hover(mid); hover(strip(1)); tap('S'); tap('S'); tap('A'); POINT p; GetCursorPos(&p); SetCursorPos(p.x + 2, p.y); Sleep(300); tap(VK_SPACE); } check("tilt: a nudge of the mouse takes nothing from the keys", done(S)); SetCursorPos(away.x, away.y);
    order(); open(); hover(mid); hover(strip(2)); tap('D'); tap(VK_SPACE); check("tilt: the mouse on the third, D Space: on from there, the second", done(G)); SetCursorPos(away.x, away.y);
    order(); down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(900); down(VK_TAB, false); down(VK_TAB, true); Sleep(200); hover(mid); hover(strip(2)); down(VK_LWIN, true); check("tilt: Win kept down, Tab Tab, the mouse to the third, Win let go: still the second", done(G)); SetCursorPos(away.x, away.y);
    }
    if (want(L"pins")) {   // the keys of pinned windows: the green one is pinned
    order(); SetCursorPos(away.x, away.y); open(); hover(mid); { const POINT q = OnScreen(false, -w / 2 - 61, -kCard / 2 + 22); if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { SetWindowTextW(G, L"A long title that does not fit beside the buttons.txt - Notepad"); Sleep(900); } hover(strip(1)); shot("strip-buttons"); hover(q); Click(q.x, q.y); } Sleep(900); check("tilt: the pin of a window that is spread out", Up() && IsWindow(G)); SetCursorPos(away.x, away.y); Sleep(700); shot("pinned"); if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { SetWindowTextW(R, L"Another long title, on the card of the column, that goes on - Notepad"); Sleep(900); hover(OnScreen(true, 0, -20)); shot("pin-buttons"); hover(mid); shot("card-buttons"); SetCursorPos(away.x, away.y); Sleep(500); }
    tap('S'); tap('A'); tap('A'); shot("pin-keys"); tap(VK_SPACE); check("S A A Space: past the stack, the pinned column", done(G)); Front(R); open(); for (char k : {'S', 'A', 'A', 'A', 'D'}) tap((WORD)k); tap(VK_SPACE); check("S A A A D Space: and back to the stack", done(R)); open();
    tap('1'); check("1: the pinned window", done(G)); Front(R); Keys({VK_LWIN, VK_TAB}); Sleep(40); Keys({'1'}); check("1 in a hurry", done(G)); Front(R);
    down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(500); down('1', false); down('1', true); Sleep(100); down(VK_LWIN, true); check("1 with Win kept down", done(G)); Front(R);
    open(); tap('2'); Sleep(500); check("2: there is none, the view stays", Up()); tap(VK_ESCAPE); Until(false, 2500); { const bool free = RegisterHotKey(nullptr, 7, 0, '1') != 0; if (free) UnregisterHotKey(nullptr, 7); check("the digits are free again", free); }
    if (l.d.size() > 1) { open(); tap('E'); Sleep(1200); tap('1'); const bool d = done(G); v.List(l); check("1 from another desktop", d && l.current == 0); }
    { open(); const float ps = 34 + std::round((180.f - 14) * 9 / 16) + 7; const POINT p = OnScreen(true, 90 - 17 - 26, -ps / 2 + 17); hover(p); Click(p.x, p.y); Sleep(900); tap(VK_ESCAPE); Until(false, 2500); Sleep(300); }
    }
    if (want(L"grid")) {
    SetCursorPos(away.x, away.y); order(); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); shot("grid-stack"); const POINT c{1280, 560}; Click(c.x, c.y); Sleep(900); check("grid: a click on the stack opens it, the view stays", Up()); shot("grid-open"); tap(VK_ESCAPE); Sleep(700); check("grid: Esc closes the second level only", Up()); Sleep(3500); check("grid: and the program is still there", Up());
    Click(c.x, c.y); Sleep(900); Click(40, 700); Sleep(700); check("grid: a click beside the windows closes it, too", Up()); tap(VK_ESCAPE); check("grid: Esc then goes back", done(R));
    order(); open(); tap('D'); tap(VK_SPACE); Sleep(800); check("grid: Space on the stack opens it", Up()); tap('D'); tap(VK_SPACE); check("grid: D Space, the second window", done(G));
    order(); down(VK_LWIN, false); down(VK_TAB, false); down(VK_TAB, true); Sleep(600); down(VK_TAB, false); down(VK_TAB, true); Sleep(300); shot("grid-hold"); down(VK_LWIN, true); check("grid: Win kept down, Tab Tab, the window used before", done(G));
    order(); open(); Click(c.x, c.y); Sleep(900); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); check("Win+Shift from the second level: the tilt layout", Up() && LayoutInFile() == "tilt"); tap(VK_ESCAPE); check("Esc: back", done(R));
    }
    if (want(L"back")) {   // one step at a time: the right button, Esc and Win by itself
    order(); SetCursorPos(away.x, away.y); open(); { const POINT p = strip(1); hover(mid); hover(p); Click(p.x, p.y, true); } check("tilt: the right button on a card goes back, not to it", done(R));
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); const POINT c{1280, 560}; auto level = [&] { Click(c.x, c.y); Sleep(900); };
    level(); Click(c.x, c.y, true); Sleep(700); check("grid: the right button on a window closes the second level only", Up()); Click(c.x, c.y, true); check("grid: once more, and it goes back", done(R));
    open(); level(); Click(40, 700, true); Sleep(700); check("grid: the right button beside the windows, too", Up());
    level(); down(VK_ESCAPE, false); Sleep(900); down(VK_ESCAPE, true); Sleep(500); check("grid: Esc kept down is one step", Up());
    level(); Keys({VK_LWIN}); Sleep(700); check("grid: Win by itself is one step", Up()); tap(VK_ESCAPE); check("grid: and Esc right after it the next", done(R));
    open(); level(); Keys({VK_ESCAPE}); Sleep(90); Keys({VK_ESCAPE}); check("grid: Esc twice in a hurry, all the way back", done(R)); Sleep(3000);
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1200); check("the program is still there, in the tilt layout again", Up() && LayoutInFile() == "tilt"); tap(VK_ESCAPE); check("tilt: Esc", done(R));
    }
    if (want(L"many")) {   // twelve of them: narrow edges, and the one under the mouse comes to the front
    SetCursorPos(away.x, away.y); for (int i = 0; i < 9; ++i) { Spawn(i % 2 ? L"R" : L"G"); Sleep(250); } Sleep(900); order();
    std::vector<HWND> z; for (auto& k : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(k.h)) z.push_back(k.h); const int n = (int)z.size(); const float s = std::min(step, 1300.f / (n - 1)); printf("      %d windows, %.0f px of each\n", n, s);
    open(); hover(mid); const POINT p = OnScreen(false, -8 * s - w / 2 + s / 2, 30); hover(p); shot("many-fan"); Click(p.x, p.y); check("tilt: the ninth of twelve", n == 12 && done(z[8]));
    order(); z.clear(); for (auto& k : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(k.h)) z.push_back(k.h); SetCursorPos(away.x, away.y); open(); tap('S'); for (int i = 0; i < 8; ++i) tap('A'); shot("many-keys"); tap(VK_SPACE); check("tilt: S, A eight times, Space: the ninth", z.size() == 12 && done(z[8]));
    order(); z.clear(); for (auto& k : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(k.h)) z.push_back(k.h);   // the ninth has moved up
    SetCursorPos(away.x, away.y); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); tap('D'); tap(VK_SPACE); Sleep(900); shot("many-level"); for (int i = 0; i < 4; ++i) tap('D'); tap(VK_SPACE); check("grid: D D D D Space among twelve, the fifth", z.size() == 12 && done(z[4]));
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1000); tap(VK_ESCAPE); check("back in the tilt layout", Until(false, 2500) && LayoutInFile() == "tilt"); for (HWND k : z) if (k != R && k != G && k != S && !wcsncmp(Cls(k), L"Vd", 2)) PostMessageW(k, WM_CLOSE, 0, 0); Sleep(400);
    }
    for (HWND k : {R, G, S}) if (IsWindow(k)) { DWORD pid; GetWindowThreadProcessId(k, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); } for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
// Windows puts a window of its own in the place of one that does not answer. Which of the two is in the list, and whose is it?
static void TellWindows() {
    const auto of = [](const char* n) { return (HWND(WINAPI*)(HWND))GetProcAddress(GetModuleHandleW(L"user32.dll"), n); }; const auto real = of("HungWindowFromGhostWindow"), ghost = of("GhostWindowFromHungWindow"); const auto l = ListWindows(0, [](HWND) { return 0; });
    for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) { wchar_t t[128] = {}; GetWindowTextW(h, t, 128); if (!t[0] || !IsWindowVisible(h)) continue; const bool in = std::any_of(l.begin(), l.end(), [&](const WinInfo& w) { return w.h == h; }); printf("      %p %ls '%ls' cloaked %lu, minimized %d, hung %d, listed %d, stands for %p, stand-in %p\n", h, Cls(h), t, Cloak(h), IsIconic(h), IsHungAppWindow(h), in, real ? real(h) : nullptr, ghost && IsHungAppWindow(h) ? ghost(h) : nullptr); }
}
static int Ghost() {
    Spawn(L"H"); Sleep(2600); typedef HWND(WINAPI * F)(HWND); const auto real = (F)GetProcAddress(GetModuleHandleW(L"user32.dll"), "HungWindowFromGhostWindow"); const HWND o = FindWindowW(L"VdHung", nullptr);
    for (int i = 0; i < 8; ++i) {
        if (i == 1) Click(GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2); Sleep(1500); printf("after %.1f s\n", 2.6 + (i + 1) * 1.5);
        for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) { wchar_t c[64] = {}, t[128] = {}; GetClassNameW(h, c, 64); GetWindowTextW(h, t, 128); if (h != o && wcscmp(c, L"Ghost") && !wcsstr(t, L"VdHung")) continue;
            DWORD pid = 0; GetWindowThreadProcessId(h, &pid); wchar_t b[MAX_PATH] = L"?"; DWORD n = MAX_PATH; if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { QueryFullProcessImageNameW(p, 0, b, &n); CloseHandle(p); } bool listed = false; for (auto& w : ListWindows(0, [](HWND) { return 0; })) listed |= w.h == h;
            printf("  %p %ls '%ls' of %lu %ls, visible %d, cloaked %lu, style %08lX/%08lX, hung %d, in the list %d, stands for %p\n", h, c, t, pid, b, IsWindowVisible(h), Cloak(h), GetWindowLongW(h, GWL_STYLE), GetWindowLongW(h, GWL_EXSTYLE), IsHungAppWindow(h), listed, real ? real(h) : nullptr); }
    }
    DWORD pid = 0; GetWindowThreadProcessId(o, &pid); if (HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid)) { TerminateProcess(p, 0); CloseHandle(p); } return 0;
}
static int PressOnce(bool tab) { if (tab) Keys({VK_LWIN, VK_TAB}); else Keys({VK_LWIN, VK_SHIFT, 'Q'}); Sleep(1000); wchar_t c[64] = L"-"; if (HWND f = GetForegroundWindow()) GetClassNameW(f, c, 64); printf("%s: view %s, foreground %ls\n", tab ? "Win+Tab" : "Win+Shift+Q", Up() ? "up" : "down", c); return 0; }
static int Game() {
    WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"VdGame"; RegisterClassW(&c); HWND h = CreateWindowW(L"VdGame", L"VdGame", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, c.hInstance, nullptr); SetForegroundWindow(h);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferDesc.Width = GetSystemMetrics(SM_CXSCREEN); sd.BufferDesc.Height = GetSystemMetrics(SM_CYSCREEN); sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.OutputWindow = h; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    ComPtr<ID3D11Device> d; ComPtr<ID3D11DeviceContext> x; ComPtr<IDXGISwapChain> s; D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &s, &d, nullptr, &x); const HRESULT hr = s->SetFullscreenState(TRUE, nullptr); s->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, sd.Flags);
    ComPtr<ID3D11Texture2D> t; s->GetBuffer(0, IID_PPV_ARGS(&t)); ComPtr<ID3D11RenderTargetView> r; d->CreateRenderTargetView(t.Get(), nullptr, &r); int n = 0; const double a = NowMs(); bool said = false;
    while (NowMs() - a < 15000) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); const float k[4] = {.1f, .3f, (n++ % 120) / 120.f, 1}; x->ClearRenderTargetView(r.Get(), k); s->Present(1, 0); if (!said && NowMs() - a > 2000) { said = true; BOOL fs = FALSE; s->GetFullscreenState(&fs, nullptr); QUERY_USER_NOTIFICATION_STATE q{}; SHQueryUserNotificationState(&q); printf("game: 0x%08X, full screen %d, the system says %d (3 = exclusive)\n", (unsigned)hr, fs, q); fflush(stdout); } }
    s->SetFullscreenState(FALSE, nullptr); return 0;
}
static void Glide(int x, int y, int ms) {
    POINT a; GetCursorPos(&a); const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN); const double s = NowMs();
    for (double t = 0; t < 1;) { t = std::min(1.0, (NowMs() - s) / ms); const double e = t * t * t * (t * (6 * t - 15) + 10); INPUT i{INPUT_MOUSE}; i.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE; i.mi.dx = (LONG)((a.x + (x - a.x) * e + .5) * 65536 / W); i.mi.dy = (LONG)((a.y + (y - a.y) * e + .5) * 65536 / H); SendInput(1, &i, sizeof i); Sleep(5); }
}
static void Press() { INPUT in[2]{}; in[0].type = in[1].type = INPUT_MOUSE; in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN; in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, in, sizeof(INPUT)); Sleep(60); SendInput(1, in + 1, sizeof(INPUT)); }
// ---- dragging
// "Show this window on all desktops", as the menu in Task View does it. Private, and only for this test.
MIDL_INTERFACE("4CE81583-1E4C-4632-A621-07A53543148F") IShellPins : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsAppPinned(PCWSTR id, BOOL* is) = 0; virtual HRESULT STDMETHODCALLTYPE PinApp(PCWSTR id) = 0; virtual HRESULT STDMETHODCALLTYPE UnpinApp(PCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsViewPinned(IUnknown* view, BOOL* is) = 0; virtual HRESULT STDMETHODCALLTYPE PinView(IUnknown* view) = 0; virtual HRESULT STDMETHODCALLTYPE UnpinView(IUnknown* view) = 0;
};
static bool Everywhere(HWND h, bool on) {
    static const GUID shell = {0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}}, svc = {0xB5A399E7, 0x1C87, 0x46B8, {0x88, 0xE9, 0xFC, 0x57, 0x47, 0xB1, 0x71, 0xBD}}; ComPtr<IServiceProvider> sp; ComPtr<IShellPins> p; ComPtr<IUnknown> view; const auto all = VDesk::Views();
    if (!all || FAILED(all->GetViewForHwnd(h, &view)) || !view || FAILED(CoCreateInstance(shell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sp))) || FAILED(sp->QueryService(svc, IID_PPV_ARGS(&p))) || !p) return false;
    BOOL is = !on; return SUCCEEDED(on ? p->PinView(view.Get()) : p->UnpinView(view.Get())) && SUCCEEDED(p->IsViewPinned(view.Get(), &is)) && (is != 0) == on;
}
// ---- store apps
// The window of a store app is a frame of ApplicationFrameHost.exe with the window of the app in it. While its desktop is not on screen, the
// one inside is a window of its own, with the same title, and must not be in the list beside its frame.
static int Store(VDesk& v) {
    ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm)); DeskList l; v.List(l); const GUID one = l.d[0].id, two = l.d[1].id; int bad = 0; v.Switch(one); Sleep(900);
    auto desk = [&](HWND h) { GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (size_t i = 0; i < l.d.size(); ++i) if (l.d[i].id == id) return (int)i; return -1; };
    for (const wchar_t* run : {L"ms-settings:about", L"calculator:"}) {
        std::vector<HWND> old; for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"ApplicationFrameWindow", nullptr));) if (IsWindowVisible(h) && !Cloak(h)) old.push_back(h);   // a hidden one that is left from before may be used again
        ShellExecuteW(nullptr, nullptr, run, nullptr, nullptr, SW_SHOWNORMAL); HWND f = nullptr; wchar_t t[256] = {};
        for (int i = 0; i < 150 && !f; ++i) { Sleep(100); for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"ApplicationFrameWindow", nullptr));) if (IsWindowVisible(h) && !Cloak(h) && GetWindowTextW(h, t, 256) && std::find(old.begin(), old.end(), h) == old.end()) f = h; }
        if (!f) { const bool must = !wcsncmp(run, L"ms-", 3); bad += must; printf("%s: %ls, no window of it came (is it open already?)\n", must ? "FAIL" : "left out", run); continue; }   // the calculator can be missing
        Sleep(2500); GetWindowTextW(f, t, 256);
        auto check = [&](const char* n, int at) {   // at: the desktop it should be on, -1 = on all of them
            Sleep(1200); v.List(l); int frames = 0, more = 0; bool right = false; const auto ws = ListWindows(l.current, desk); for (auto& w : ws) { if (w.h == f) { ++frames; right = w.desk == at || (at < 0 && w.desk < 0); } else if (std::find(old.begin(), old.end(), w.h) == old.end() && (w.title == t || !wcscmp(Cls(w.h), L"Windows.UI.Core.CoreWindow"))) ++more; }
            const bool ok = frames == 1 && !more && right; bad += !ok; printf("%s: %ls, %s (seen from desktop %d: listed %d times, and %d more)\n", ok ? "ok  " : "FAIL", run, n, l.current + 1, frames, more);
            for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) { wchar_t k[256] = {}; GetWindowTextW(h, k, 256); if (h != f && wcscmp(k, t)) continue; RECT r; GetWindowRect(h, &r); const bool in = std::any_of(ws.begin(), ws.end(), [&](const WinInfo& w) { return w.h == h; }); printf("      %p %ls at %ld,%ld %ldx%ld, visible %d, cloaked %lu, minimized %d, desktop %d, listed %d\n", h, Cls(h), r.left, r.top, r.right - r.left, r.bottom - r.top, IsWindowVisible(h), Cloak(h), IsIconic(h), desk(h) + 1, in); }
        };
        check("on the current desktop", 0); ShowWindowAsync(f, SW_MINIMIZE); check("minimized there", 0); ShowWindowAsync(f, SW_RESTORE); check("and back", 0);
        if (!v.Move(f, two)) { printf("FAIL: %ls, moving it: 0x%08X\n", run, (unsigned)v.last); ++bad; } check("moved to another desktop", 1); v.Switch(two); check("gone there", 1); v.Switch(one); check("and left it there", 1);
        v.Switch(two); Sleep(900); ShowWindowAsync(f, SW_MINIMIZE); check("minimized there, too", 1); v.Switch(one); check("minimized on another desktop", 1); v.Switch(two); Sleep(900); ShowWindowAsync(f, SW_RESTORE); check("back on the other one", 1);
        v.Switch(one); Sleep(900); if (!Everywhere(f, true)) { printf("FAIL: %ls cannot be shown on all desktops\n", run); ++bad; } check("on all desktops", -1); v.Switch(two); check("on all desktops, from the other one", -1); Everywhere(f, false); v.Switch(one); Sleep(900); PostMessageW(f, WM_CLOSE, 0, 0); Sleep(1500);
    }
    printf("%d failed\n", bad); return bad;
}
static void Button(DWORD f) { INPUT i{INPUT_MOUSE}; i.mi.dwFlags = f; SendInput(1, &i, sizeof i); }
static int Drag(VDesk& v, const std::wstring& part) {
    if (GetSystemMetrics(SM_CXSCREEN) != 2560 || GetSystemMetrics(SM_CYSCREEN) != 1440) { printf("FAIL: the screen is %d x %d, not 2560 x 1440: the mouse would miss (VMware changes it with its window)\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); return 1; }
    ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm)); DeskList l; v.List(l); if (l.d.size() != 3) { printf("needs three desktops, there are %zu\n", l.d.size()); return 1; } const GUID home = l.d[0].id; v.Switch(home); Sleep(900);
    auto on = [&](HWND h) { DeskList n; GUID id{}; if (h && v.List(n) && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (size_t i = 0; i < n.d.size(); ++i) if (n.d[i].id == id) return (int)i + 1; return 0; }; auto now = [&] { DeskList n; return v.List(n) ? n.current + 1 : 0; }; auto count = [&] { DeskList n; v.List(n); return (int)n.d.size(); };
    int bad = 0; std::vector<HWND> shown; auto check = [&](const char* n, bool ok) { std::string w; for (HWND h : shown) if (IsWindow(h)) { char b[64]; sprintf_s(b, " %ls:%d", Cls(h), on(h)); w += b; } printf("%s: %s (view %s, on desktop %d of %d, foreground %ls;%s)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", now(), count(), Cls(GetForegroundWindow()), w.c_str()); bad += !ok; fflush(stdout); };
    auto want = [&](const wchar_t* p) { return part.empty() ? wcscmp(p, L"refuse") && wcscmp(p, L"none") && wcscmp(p, L"hang") : part == p; }; auto tap = [](WORD k) { Keys({k}); Sleep(200); };
    std::vector<HWND> others; auto alone = [&] { for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(w.h) && std::find(shown.begin(), shown.end(), w.h) == shown.end()) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); Sleep(100); } }; alone();   // the terminal this runs in can come late, and on another desktop
    auto spawn = [&](const wchar_t* a, const wchar_t* cls) { Spawn(a); HWND h = nullptr; for (int i = 0; i < 60 && !(h = FindWindowW(cls, nullptr)); ++i) Sleep(50); Sleep(700); shown.push_back(h); return h; };
    auto kill = [&](HWND h) { if (!IsWindow(h)) return; DWORD pid; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); Sleep(300); };
    auto open = [&] { alone(); SetCursorPos(300, 60); Keys({VK_LWIN, VK_SHIFT, 'Q'}); const bool u = Until(true, 2000); Sleep(1200); return u; }; auto close = [&] { if (Up()) { tap(VK_ESCAPE); Until(false, 2500); } Sleep(400); }; bool grid = false;
    auto tile = [&](int i, int n) { const float x = (i - 1 - (n - 1) * .5f) * 252; if (grid) return POINT{(LONG)(1280 + x), 1274}; const float W = 2560, H = 1440, D = 1.15f * W; const Plane p = MakePlane(MakePose(.39f, .885f, 1, 0, 14, W, H, D), W, H, D); float c[4]; for (int k = 0; k < 4; ++k) c[k] = p.a[k] + p.b[k] * x; return POINT{(LONG)((c[0] / c[3] + 1) / 2 * W), (LONG)((1 - c[1] / c[3]) / 2 * H)}; };
    auto plus = [&](int n) { POINT p = tile(n, n); p.x += 112 + 28 + 28; return p; }; auto card = [](int i, int n) { return OnScreen(false, 20, Slot(i, n, kCard, 22) + 30); };
    auto hold = [](const char* n) { if (!GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) return; const std::string f = std::string("hold.") + n; FILE* o = nullptr; if (!fopen_s(&o, f.c_str(), "w") && o) fclose(o); for (int i = 0; i < 150 && GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(100); DeleteFileA(f.c_str()); };   // the host takes a picture and deletes the file
    auto take = [&](POINT a, POINT b, int ms = 500) { Glide(a.x, a.y, 150); Sleep(250); Button(MOUSEEVENTF_LEFTDOWN); Sleep(60); Glide(b.x, b.y, ms); }; auto drop = [](int ms = 900) { Sleep(80); Button(MOUSEEVENTF_LEFTUP); Sleep(ms); }; const POINT desk{900, 600};
    HWND R = nullptr, G = nullptr, S = nullptr;

    if (want(L"tilt")) {
    G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); check("opens", open()); hold("before");
    take(card(0, 2), desk); Sleep(400); hold("carried"); drop(); check("let go of over the desktop: it goes back", Up() && on(R) == 1);
    take(card(0, 2), tile(1, 3)); drop(); check("onto the desktop it is on: it goes back", Up() && on(R) == 1);
    take(card(0, 2), tile(2, 3)); Sleep(400); hold("over"); drop(); hold("landed"); check("onto the second desktop: it is there, and nothing else has changed", Up() && on(R) == 2 && on(G) == 1 && now() == 1 && count() == 3); check("the keyboard is with the window that is left", GetForegroundWindow() == G);
    { const POINT c = card(0, 1); take(c, {c.x + 3, c.y + 2}, 60); drop(0); check("moved by less than a drag, it is a click: the window that is left, alone in the column now", Until(false, 3000)); Sleep(500); check("and that one is in front", GetForegroundWindow() == G); }
    v.Switch(l.d[1].id); Sleep(900); Front(R); open(); take(card(0, 1), tile(1, 3)); drop(); check("from the second desktop to the first", Up() && on(R) == 1 && now() == 2);
    { const POINT p = tile(1, 3); Click(p.x, p.y); Sleep(1300); check("a click on a desktop still goes there", Up() && now() == 1); }
    take(card(0, 2), desk); tap(VK_ESCAPE); Sleep(500); check("Esc: it goes back, the view stays", Up() && on(R) == 1 && on(G) == 1); drop(600); check("and the button is no click then", Up()); Sleep(3000); check("and the program is still there", Up());
    take(card(0, 2), tile(2, 3)); Button(MOUSEEVENTF_RIGHTDOWN); Sleep(40); Button(MOUSEEVENTF_RIGHTUP); Sleep(500); check("the right button: it goes back, the view stays", Up() && on(R) == 1); drop(600); check("and letting go over a desktop does nothing", Up() && on(R) == 1 && on(G) == 1 && now() == 1);
    take(card(0, 2), tile(3, 3), 40); drop(30); take(card(0, 1), tile(3, 3), 120); drop(1200); check("two, one right after the other", Up() && on(R) == 3 && on(G) == 3); close(); check("Esc closes; the keyboard is with none of them", !Up() && GetForegroundWindow() != R && GetForegroundWindow() != G);
    v.Switch(l.d[2].id); Sleep(900); Front(G); Front(R); open(); take(card(0, 2), plus(3)); Sleep(300); hold("plus"); drop(1500); hold("new"); check("onto the plus: a new desktop with it", Up() && count() == 4 && on(R) == 4 && on(G) == 3 && now() == 3); close();
    v.List(l); v.Remove(l.d[3].id); Sleep(500); v.List(l); for (HWND h : {R, G}) kill(h); v.Switch(home); Sleep(900); shown.clear();
    }
    if (want(L"cases")) {
    G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); ShowWindow(R, SW_MINIMIZE); Sleep(600); Front(G); open();
    { int y = 0; HWND h; const bool found = FindCard(v, L"VdRed", y, h); take({2230, y}, tile(2, 3)); drop(); check("a minimized window: moved, and still minimized", found && on(R) == 2 && IsIconic(R) && Up()); } close();
    ShowWindow(G, SW_MAXIMIZE); Sleep(700); open(); take(card(0, 1), tile(2, 3)); drop(); check("a maximized window: moved, and still maximized", on(G) == 2 && IsZoomed(G) && Up() && now() == 1); close(); for (HWND h : {R, G}) kill(h); shown.clear();
    HWND D = spawn(L"D own", L"VdDialog"); Sleep(500); open(); take(card(0, 1), tile(3, 3)); drop(); { const HWND box = GetLastActivePopup(D); check("a window with a dialog: both", on(D) == 3 && box != D && Cloak(box) && Up() && now() == 1); } close(); Sleep(600); check("and nobody is taken to where it went", now() == 1); kill(D); shown.clear();
    G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); open(); take(card(0, 2), desk); kill(R); Sleep(700); check("the window closes during the drag", Up() && on(G) == 1); { const POINT p = tile(2, 3); Glide(p.x, p.y, 200); } drop(); check("and letting go then does nothing", Up() && on(G) == 1 && now() == 1);
    take(card(0, 1), tile(3, 3)); v.Remove(l.d[2].id); Sleep(900); check("the desktop under it is removed during the drag", Up() && count() == 2); drop(); check("and it goes back", Up() && on(G) == 1 && now() == 1); v.Create(); Sleep(900); v.List(l);
    take(card(0, 1), desk); v.Switch(l.d[1].id); Sleep(1000); drop(); check("another desktop is switched to during the drag: it stays where it was", Up() && on(G) == 1 && now() == 2); v.Switch(home); Sleep(1000);
    { const POINT c = card(0, 1); Glide(c.x, c.y, 100); Sleep(400); const POINT q = OnScreen(false, 220 - 61, -kCard / 2 + 22); Click(q.x, q.y); Sleep(1000); const POINT p = OnScreen(true, 0, 10); take(p, tile(2, 3)); drop(1500); hold("pinned"); check("a pinned one, from its column", Up() && on(G) == 2 && now() == 1); take(p, tile(1, 3)); drop(1500); check("and back to this desktop from there, by the same card", Up() && on(G) == 1 && now() == 1);
      const float ps = 34 + std::round((180.f - 14) * 9 / 16) + 7; const POINT u = OnScreen(true, 90 - 17 - 26, -ps / 2 + 17); Glide(p.x, p.y, 100); Sleep(400); Click(u.x, u.y); Sleep(900); } close();
    Front(G); { const bool set = Everywhere(G, true); Sleep(500); open(); take(card(0, 1), tile(2, 3)); Sleep(300); hold("everywhere"); drop(); check("a window that is on all desktops: it goes back, and is on all of them still", set && Up() && now() == 1); { const POINT p = tile(2, 3); Click(p.x, p.y); Sleep(1200); } check("and is there on the second, too", now() == 2 && !Cloak(G)); v.Switch(home); Sleep(900); close(); Everywhere(G, false); } kill(G); shown.clear();
    }
    if (want(L"place")) {   // the grid by place: while one is with the mouse, nothing is worked out anew (that is a line in the log), so the others stay
    auto worked = [] { int n = 0; FILE* f = nullptr; if (!fopen_s(&f, "DesktopTilt.log", "r") && f) { char b[1024]; while (fgets(b, sizeof b, f)) n += strstr(b, "grid by place") != nullptr; fclose(f); } return n; };
    S = spawn(L"S", L"VdStubborn"); G = spawn(L"G", L"VdGreen"); R = spawn(L"R own", L"VdRed"); MoveWindow(R, 60, 60, 1100, 640, TRUE); MoveWindow(G, 1420, 60, 1100, 640, TRUE); MoveWindow(S, 760, 640, 1100, 640, TRUE); Sleep(400); Front(S); Front(G); Front(R);
    check("by place, in the file", ToFile("grid_arrange", "place")); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); close(); grid = true; const POINT red{560, 360}, stack{2000, 360}, one{674, 631}; const int n0 = worked(); check("place: opens", open() && worked() > n0); hold("place");
    int n = worked(); take(red, {1280, 1000}); Sleep(400); hold("place-carried"); drop(); check("place: put back, and nothing was rearranged", Up() && on(R) == 1 && worked() == n);
    Click(stack.x, stack.y); Sleep(1000); n = worked(); take(one, {1280, 1000}); Sleep(700); hold("place-level"); check("place: one from an open stack, and the others stay", Up() && worked() == n); drop(1000); check("place: put back, and nothing was rearranged then either", Up() && on(G) == 1 && on(S) == 1 && worked() == n); tap(VK_ESCAPE); Sleep(800); check("place: Esc closes the stack only", Up());
    Click(stack.x, stack.y); Sleep(1000); take(one, tile(2, 3), 900); n = worked(); Sleep(300); check("place: over a desktop, and the others stay", worked() == n); drop(1400); hold("place-moved"); check("place: one from an open stack goes alone", Up() && (on(G) == 2) + (on(S) == 2) == 1 && on(R) == 1 && now() == 1);
    take(red, tile(3, 3)); drop(1200); check("place: the other one is where it was, and goes to the third", Up() && on(R) == 3 && now() == 1); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); close(); check("in rows again, and the tilt layout", ToFile("grid_arrange", "rows") && LayoutInFile() == "tilt"); for (HWND h : {R, G, S}) kill(h); shown.clear(); grid = false;
    }
    if (want(L"stack")) {   // three windows of one program: in the tilt layout one of them
    S = spawn(L"S", L"VdStubborn"); G = spawn(L"G", L"VdGreen"); R = spawn(L"R", L"VdRed"); Front(S); Front(G); Front(R); open(); const float step = .62f * 440; const POINT mid = OnScreen(false, 0, 0), two = OnScreen(false, -step - 220 + step * .35f, 30);
    Glide(mid.x, mid.y, 150); Sleep(700); take(two, desk); Sleep(300); hold("from-stack"); drop(); check("tilt: the second of a stack, put back", Up() && on(G) == 1 && on(R) == 1 && on(S) == 1); Glide(300, 60, 100); Sleep(600); hold("stack-again");
    Glide(mid.x, mid.y, 150); Sleep(700); take(two, tile(2, 3)); drop(); check("tilt: the second of a stack goes alone", Up() && on(G) == 2 && on(R) == 1 && on(S) == 1); close();
    Front(R); open(); { POINT p = OnScreen(false, 20, 30); SetCursorPos(p.x, p.y); Button(MOUSEEVENTF_LEFTDOWN); p = tile(3, 3); Glide(p.x, p.y, 300); } drop(); check("tilt: taken before the stack has spread out, still the one in front only", Up() && on(R) == 3 && on(S) == 1); close(); for (HWND h : {R, G, S}) kill(h); shown.clear();
    }
    if (want(L"grid")) {
    G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); grid = true; const POINT a{674, 631}, b{1886, 631}, c{1280, 560}, none{1280, 1390};
    take(a, {1280, 700}); Sleep(400); hold("grid-carried"); { Glide(none.x, none.y, 200); } drop(); check("grid: let go of beside the row, it goes back", Up() && on(R) == 1);
    take(a, tile(2, 3)); Sleep(400); hold("grid-over"); drop(); hold("grid-landed"); check("grid: onto the second desktop", Up() && on(R) == 2 && on(G) == 1 && now() == 1); take(c, tile(3, 3)); drop(); check("grid: and the one that is left, onto the third", Up() && on(G) == 3 && now() == 1); (void)b; close(); check("closes", !Up()); for (HWND h : {R, G}) kill(h); shown.clear();
    S = spawn(L"S", L"VdStubborn"); G = spawn(L"G", L"VdGreen"); R = spawn(L"R", L"VdRed"); Front(S); Front(G); Front(R); open();
    take(c, {1280, 900}); Sleep(400); hold("grid-stack"); tap(VK_ESCAPE); Sleep(400); drop(500); check("grid: a closed stack, put back with Esc", Up() && on(R) == 1 && on(G) == 1 && on(S) == 1);
    Click(c.x, c.y); Sleep(1000); take({1280, 330}, {1280, 1000}); Sleep(500); hold("grid-level"); drop(1000); hold("grid-level-back"); check("grid: one from an open stack, put back", Up() && on(R) == 1 && on(G) == 1 && on(S) == 1); { Click(40, 700); Sleep(800); check("grid: and the stack is open again: a click beside it closes only that", Up()); }
    Click(c.x, c.y); Sleep(1000); take({1280, 330}, tile(2, 3)); drop(); check("grid: one from an open stack goes alone", Up() && (on(R) == 2) + (on(G) == 2) + (on(S) == 2) == 1 && now() == 1); close();
    open(); take(c, tile(3, 3)); drop(1200); check("grid: a closed stack goes as a whole", Up() && (on(R) == 3) + (on(G) == 3) + (on(S) == 3) == 2 && now() == 1); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); check("the tilt layout again", LayoutInFile() == "tilt"); close(); for (HWND h : {R, G, S}) kill(h); shown.clear(); grid = false;
    }
    if (want(L"refuse")) { G = spawn(L"G own", L"VdGreen"); open(); take(card(0, 1), tile(2, 3)); drop(1200); check("refused by the shell: it goes back", Up() && on(G) == 1); take(card(0, 1), plus(3)); drop(1200); check("onto the plus, refused", Up() && on(G) == 1 && count() == 3); const POINT p = card(0, 1); Click(p.x, p.y); check("and works as before", Until(false, 3000)); kill(G); shown.clear(); }
    if (want(L"hang")) { G = spawn(L"G own", L"VdGreen"); open(); take(card(0, 1), tile(2, 3)); drop(1500); hold("hang-waits"); Sleep(2500); hold("hang-back"); check("the shell does not answer: the view goes on", Up() && on(G) == 1); take(card(0, 1), desk); drop(); check("and the card can be taken again", Up() && on(G) == 1); close(); check("and it closes", !Up()); kill(G); shown.clear(); }
    if (want(L"none")) { G = spawn(L"G own", L"VdGreen"); open(); take(card(0, 1), tile(2, 3)); Sleep(300); hold("none"); check("the interface is missing: nothing is dragged", Up() && on(G) == 1); drop(1300); check("it is a click where the button was let go of, as it was", Up() && on(G) == 1 && now() == 2); v.Switch(home); Sleep(900); close(); kill(G); shown.clear(); }
    close(); for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
// keyboard = search. Three windows of one program, so they lie in a stack until something is typed.
static int Search(VDesk& v) {
    if (GetSystemMetrics(SM_CXSCREEN) != 2560 || GetSystemMetrics(SM_CYSCREEN) != 1440) { printf("FAIL: the screen is %d x %d, not 2560 x 1440: the mouse would miss (VMware changes it with its window)\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); return 1; }
    DeskList l; v.List(l); v.Switch(l.d[0].id); Sleep(700); Spawn(L"S"); Sleep(700); Spawn(L"G"); Sleep(700); Spawn(L"R"); Sleep(900); const HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr), S = FindWindowW(L"VdStubborn", nullptr);
    std::vector<HWND> others; for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (w.h != R && w.h != G && w.h != S && !Cloak(w.h)) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); }
    SetWindowTextW(R, L"\u5B63\u5EA6\u62A5\u8868 alpha 2024"); SetWindowTextW(G, L"Budget Review"); SetWindowTextW(S, L"Quick Excel notes"); auto got = [&] { return (int)((INT_PTR)GetPropW(R, L"VdKeys") + (INT_PTR)GetPropW(G, L"VdKeys") + (INT_PTR)GetPropW(S, L"VdKeys")); };
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, foreground %ls, layout %s)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", Cls(GetForegroundWindow()), LayoutInFile().c_str()); bad += !ok; fflush(stdout); };
    auto order = [&] { Front(S); Front(G); Front(R); SetCursorPos(300, 60); }; auto tap = [](WORD k) { Keys({k}); Sleep(90); }; auto toggle = [] { Keys({VK_LWIN, VK_TAB}); }; auto open = [&] { toggle(); const bool u = Until(true, 2000); Sleep(1200); return u; }; auto done = [&](HWND w) { const bool d = Until(false, 2500); Sleep(400); return d && GetForegroundWindow() == w; };
    auto type = [&](const char* t) { for (; *t; ++t) { const SHORT k = VkKeyScanA(*t); if (k & 0x100) Keys({VK_SHIFT, (WORD)(k & 255)}); else Keys({(WORD)(k & 255)}); Sleep(60); } }; auto desk = [&] { DeskList n; return v.List(n) ? n.current : -1; };
    auto shot = [&](const char* n) { if (GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) { const std::string f = std::string("hold.") + n; FILE* o = nullptr; Sleep(700); if (!fopen_s(&o, f.c_str(), "w") && o) fclose(o); for (int i = 0; i < 150 && GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(100); DeleteFileA(f.c_str()); } };
    auto find = [&](const char* what, const char* t, HWND w) { order(); open(); type(t); shot(what); tap(VK_RETURN); check(what, done(w)); };
    check("search, in the file", ToFile("keyboard", "search")); Sleep(1300);
    for (int g = 0; g < 2; ++g) {
        if (g) { order(); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); check("Win+Shift: the grid layout", Up() && LayoutInFile() == "grid"); tap(VK_ESCAPE); check("Esc with nothing typed: back", done(R)); }
        find("budget, Enter", "budget", G); find("BUD, with Shift", "BUD", G); find("quick ex, a space in it", "quick ex", S); find("qe, two keys that change the desktop otherwise", "qe", S); find("rev, a word in the middle", "rev", G);
        order(); Front(G); open(); type("2024"); tap(VK_RETURN); check("2024, digits", done(R)); order(); Front(G); open(); type("jdbb"); tap(VK_RETURN); check("jdbb, the first letters of a Chinese name", done(R));
        order(); open(); type("budx"); tap(VK_BACK); tap(VK_RETURN); check("budx, Backspace", done(G)); order(); open(); type("zzz"); shot(g ? "grid-none" : "tilt-none"); tap(VK_RETURN); Sleep(500); check("zzz, Enter: nothing has it, the view stays", Up()); tap(VK_ESCAPE); Sleep(700); check("Esc: what was typed is gone, the view stays", Up()); Sleep(2800); check("and the program is still there", Up()); Click(1280, 50); Sleep(600); check("a click on the field: the view stays", Up()); SetCursorPos(300, 60); type("bud"); tap(VK_ESCAPE); Sleep(300); tap(VK_ESCAPE); check("Esc twice: back where it was", done(R));
        order(); open(); type("ex"); tap(VK_ESCAPE); Sleep(300); type("e"); shot(g ? "grid-e" : "tilt-e"); tap(VK_DOWN); tap(VK_DOWN); tap(VK_DOWN); if (g) { tap(VK_LEFT); tap(VK_RIGHT); } tap(VK_RETURN); { const bool d = Until(false, 2500); Sleep(400); const HWND f = GetForegroundWindow(); check("e, then the arrows: only among the two that have it", d && (f == G || f == S)); }
        order(); open(); type("bud"); tap(VK_TAB); check("bud, Tab", done(G)); order(); toggle(); Sleep(40); for (char c : {'B', 'U', 'D'}) Keys({(WORD)c}); Keys({VK_RETURN}); check("bud, Enter in a hurry", done(G));
        if (l.d.size() > 1) { order(); open(); tap(VK_OEM_6); Sleep(1200); const int e = desk(); const bool u = Up(); tap(VK_OEM_4); Sleep(1200); check("] and [: the desktops, the view stays", u && Up() && e == 1 && desk() == 0); type("bud"); tap(VK_OEM_6); Sleep(1200); tap(VK_OEM_4); Sleep(1200); tap(VK_RETURN); check("bud, there and back, Enter: it is still looked for", done(G)); }
        { order(); open(); type("bud"); INPUT i{INPUT_KEYBOARD}; i.ki.wVk = VK_RETURN; const double s = NowMs(); while (NowMs() - s < 1800) { SendInput(1, &i, sizeof i); Sleep(NowMs() - s < 400 ? 400 : 40); } i.ki.dwFlags = KEYEVENTF_KEYUP; SendInput(1, &i, sizeof i); check("Enter kept down", done(G)); }
        order(); open(); type("bud"); { const POINT a = g ? POINT{1280, 560} : OnScreen(false, 0, 0); Glide(a.x, a.y, 200); Sleep(250); Button(MOUSEEVENTF_LEFTDOWN); Sleep(60); Glide(900, 700, 400); type("zz"); shot(g ? "grid-drag" : "tilt-drag"); tap(VK_ESCAPE); Sleep(700); Button(MOUSEEVENTF_LEFTUP); Sleep(300); } check("typing while a window is dragged, Esc: it goes back, the view stays", Up()); SetCursorPos(300, 60); Sleep(200); tap(VK_RETURN); check("Enter: what was typed before is still looked for", done(G));
        order(); open(); type("bud"); SetWindowTextW(G, L"Something else"); Sleep(1000); tap(VK_RETURN); Sleep(400); check("its title changes: it is no longer found", Up()); SetWindowTextW(G, L"Budget Review"); Sleep(1000); tap(VK_RETURN); check("and is again", done(G));
    }
    { int no = 0; for (int i = 0; i < 40; ++i) { Front(R); SetCursorPos(300, 60); toggle(); Until(true, 2000); Sleep(250); type("bud"); tap(VK_RETURN); no += !done(G); } printf("      %d of 40 did not get to the window\n", no); check("bud, Enter, 40 times", !no); }
    {   // Alt+Tab has its own keys, and no search
        auto key = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(40); }; ToFile("take_alt_tab", "1"); Sleep(1300); order(); key(VK_MENU, false); key(VK_TAB, false); key(VK_TAB, true); const bool u = Until(true, 2000); Sleep(900); key('Q', false); key('Q', true); Sleep(300); shot("alt"); const bool u2 = Up(); key(VK_MENU, true); check("Alt+Tab, Q: nothing is looked for, the window used before", u && u2 && done(G));
        order(); open(); type("quick"); tap(VK_RETURN); check("and the search is there again after that", done(S)); ToFile("take_alt_tab", "0"); Sleep(1300);
    }
    order(); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); type("bud"); Sleep(900); { const POINT q = OnScreen(false, 440 / 2 - 61, -kCard / 2 + 22), m = OnScreen(false, 0, 0); Glide(m.x, m.y, 100); Sleep(500); Click(q.x, q.y); Sleep(1000); } shot("pinned"); tap(VK_ESCAPE); Sleep(300); tap(VK_ESCAPE); check("tilt: the window that was found is pinned", done(R));
    open(); tap('1'); Sleep(700); check("1: typed", Up()); tap(VK_BACK); { INPUT i{INPUT_KEYBOARD}; auto k = [&](WORD c, bool up) { i.ki.wVk = c; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(40); }; k(VK_LWIN, false); k('1', false); k('1', true); k(VK_LWIN, true); } check("1 with Win kept down: the pinned window", done(G));
    printf("      %d keys got to the windows\n", got()); check("none of the keys got to a window", !got());
    check("navigate, in the file", ToFile("keyboard", "navigate")); Sleep(1300); order(); open(); tap('X'); check("navigate: X is for the window, not for the view", Up() && got() > 0); tap('1'); check("navigate: 1, the pinned window", done(G));
    for (HWND k : {R, G, S}) if (IsWindow(k)) { DWORD pid; GetWindowThreadProcessId(k, &pid); HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); } for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
// ---- the menu of a window. The view cannot be seen from in here; the log says where the menu lies and what is in it.
struct MenuSeen { int n = 0, x = 0, y = 0, w = 0, h = 0; std::map<std::string, POINT> at; std::map<std::string, bool> on; std::string line; };
static MenuSeen LastMenu() {
    MenuSeen m; FILE* f = nullptr; char b[1024]; if (fopen_s(&f, "DesktopTilt.log", "r") || !f) return m; while (fgets(b, sizeof b, f)) if (const char* k = strstr(b, " menu: ")) { ++m.n; m.line = k + 7; } fclose(f); if (!m.n) return m;
    sscanf_s(m.line.c_str(), "%dx%d at %d,%d", &m.w, &m.h, &m.x, &m.y); for (size_t i = m.line.find(';'); i != std::string::npos; i = m.line.find(';', i + 1)) { char w[32] = {}; POINT p{}; if (sscanf_s(m.line.c_str() + i + 1, " %31s %ld,%ld", w, 32u, &p.x, &p.y) == 3) { const size_t e = m.line.find(';', i + 1); m.at[w] = p; m.on[w] = m.line.substr(i, e == std::string::npos ? e : e - i).find(" off") == std::string::npos; } } return m;
}
static void Key(WORD k, bool down) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP; SendInput(1, &i, sizeof i); Sleep(40); }
static int MenuTest(VDesk& v, const std::wstring& part) {
    if (GetSystemMetrics(SM_CXSCREEN) != 2560 || GetSystemMetrics(SM_CYSCREEN) != 1440) { printf("FAIL: the screen is %d x %d, not 2560 x 1440: the mouse would miss\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); return 1; }
    DeskList l; v.List(l); if (l.d.size() != 3) { printf("needs three desktops, there are %zu\n", l.d.size()); return 1; } v.Switch(l.d[0].id); Sleep(900); int bad = 0; std::vector<HWND> shown, others; auto now = [&] { DeskList n; return v.List(n) ? n.current + 1 : 0; };
    auto check = [&](const char* n, bool ok) { printf("%s: %s (view %s, desktop %d, foreground %ls)\n", ok ? "ok  " : "FAIL", n, Up() ? "up" : "down", now(), Cls(GetForegroundWindow())); bad += !ok; fflush(stdout); }; auto want = [&](const wchar_t* p) { return part.empty() || part == p; }; auto tap = [](WORD k) { Keys({k}); Sleep(250); };
    auto alone = [&] { for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(w.h) && std::find(shown.begin(), shown.end(), w.h) == shown.end() && wcsncmp(Cls(w.h), L"Vd", 2)) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); Sleep(100); } }; alone();
    auto wait = [](const wchar_t* cls, const wchar_t* title = nullptr) { HWND h = nullptr; for (int i = 0; i < 120 && !(h = FindWindowW(cls, title)); ++i) Sleep(50); Sleep(900); return h; }; auto spawn = [&](const wchar_t* a, const wchar_t* cls) { Spawn(a); const HWND h = wait(cls); shown.push_back(h); return h; };
    auto gone = [](HWND h, int ms = 3000) { for (int i = 0; i < ms / 20 && IsWindow(h); ++i) Sleep(20); return !IsWindow(h); }; auto kill = [&](HWND h) { DWORD pid = 0; if (!IsWindow(h) || !GetWindowThreadProcessId(h, &pid)) return; HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid); TerminateProcess(p, 0); CloseHandle(p); gone(h); Sleep(300); };
    auto open = [&] { alone(); SetCursorPos(300, 60); Keys({VK_LWIN, VK_SHIFT, 'Q'}); const bool u = Until(true, 2000); Sleep(1200); return u; }; auto close = [&] { for (int i = 0; i < 3 && Up(); ++i) { tap(VK_ESCAPE); Until(false, 1500); } Sleep(400); };
    auto hold = [](const char* n) { if (!GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) return; const std::string f = std::string("hold.") + n; FILE* o = nullptr; if (!fopen_s(&o, f.c_str(), "w") && o) fclose(o); for (int i = 0; i < 150 && GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(100); DeleteFileA(f.c_str()); };
    auto card = [](int i, int n, float dx = 20) { return OnScreen(false, dx, Slot(i, n, kCard, 22) + 30); }; MenuSeen m;
    auto came = [&](int before) { for (int i = 0; i < 75; ++i) { m = LastMenu(); if (m.n > before) { Sleep(200); return true; } Sleep(20); } return false; };
    auto ask = [&](POINT p) { const int n = LastMenu().n; Glide(p.x, p.y, 120); Sleep(200); Key(VK_LSHIFT, true); Button(MOUSEEVENTF_RIGHTDOWN); Sleep(50); Button(MOUSEEVENTF_RIGHTUP); Sleep(50); Key(VK_LSHIFT, false); const bool ok = came(n);   // it lies on the screen, beside the pointer
        if (ok && (m.x < 0 || m.y < 0 || m.x + m.w > 2560 || m.y + m.h > 1440 || (p.x > m.x - 6 && p.x < m.x + m.w + 6))) { printf("FAIL: the menu is under the pointer or not on the screen: %s", m.line.c_str()); ++bad; } return ok; };
    auto pick = [&](const char* row) { const POINT p = m.at[row]; Click(p.x, p.y); Sleep(500); }; auto has = [&](std::initializer_list<const char*> r) { bool ok = m.at.size() == r.size(); for (auto* k : r) ok &= m.at.count(k) != 0; return ok; };
    const POINT desk{900, 600}, tile2 = [] { const float W = 2560, H = 1440, D = 1.15f * W; const Plane p = MakePlane(MakePose(.39f, .885f, 1, 0, 14, W, H, D), W, H, D); return POINT{(LONG)((p.a[0] / p.a[3] + 1) / 2 * W), (LONG)((1 - p.a[1] / p.a[3]) / 2 * H)}; }(); HWND R = nullptr, G = nullptr, S = nullptr, M = nullptr;
    if (LayoutInFile() != "tilt") { printf("the settings file has to say layout = tilt\n"); return 1; }

    if (want(L"tilt")) {
    G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); check("opens", open());
    check("the menu of a card", ask(card(0, 2)) && Up() && has({"minimize", "close", "end"}) && m.on["minimize"] && m.on["close"] && m.on["end"]); hold("menu"); tap(VK_ESCAPE); Sleep(1200); check("Esc: the menu only", Up()); Sleep(3000); check("and the program is still there", Up()); tap(VK_ESCAPE); check("Esc once more: back", Until(false, 2500)); Sleep(400); check("to the same window", GetForegroundWindow() == R);
    open(); ask(card(0, 2)); { const POINT p = card(1, 2, -80); Click(p.x, p.y); Sleep(900); } check("a click on another card with the menu there: the menu only", Up() && GetForegroundWindow() == R); ask(card(0, 2)); Click(desk.x, desk.y, true); Sleep(900); check("the right button with the menu there: the menu only", Up()); Click(desk.x, desk.y, true); check("and once more: back", Until(false, 2500)); Sleep(300);
    open(); check("beside the cards: no menu, and the view stays", !ask(desk) && Up()); check("on a desktop below: neither", !ask(tile2) && Up() && now() == 1); { const POINT p = card(0, 2); Click(p.x, p.y, true); } check("without Shift on a card: back", Until(false, 2500)); Sleep(300);
    open(); ask(card(0, 2)); { const int n = m.n; const POINT p = card(1, 2, -150); check("and from there the menu of another card", ask(p) && m.n > n); } pick("close"); check("which closes that one", gone(G) && IsWindow(R) && Up()); G = spawn(L"G own", L"VdGreen"); close();
    Front(R); open(); { const POINT p = card(0, 2); Glide(p.x, p.y, 100); Sleep(200); const int n = LastMenu().n; Key(VK_LSHIFT, true); for (int i = 0; i < 2; ++i) { Button(MOUSEEVENTF_RIGHTDOWN); Sleep(30); Button(MOUSEEVENTF_RIGHTUP); Sleep(60); } Key(VK_LSHIFT, false); Sleep(700); check("a double click with the right button: nothing is chosen", Up() && LastMenu().n > n && IsWindow(R) && !IsIconic(R)); INPUT in[4]{}; for (int i = 0; i < 4; ++i) { in[i].type = INPUT_MOUSE; in[i].mi.dwFlags = i & 1 ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; } SendInput(4, in, sizeof(INPUT)); Sleep(900); check("a double click with the left one where the menu was opened: nothing either", Up() && IsWindow(R) && !IsIconic(R)); } close();
    Front(R); open(); ask(card(0, 2)); pick("minimize"); Sleep(500); check("minimize: it is, and the view stays", IsIconic(R) && Up()); hold("minimized"); close(); check("then the other window has the keyboard", GetForegroundWindow() == G);
    open(); { int y = 0; HWND h; FindCard(v, L"VdRed", y, h); check("of a minimized one", ask({2230, y}) && !m.on["minimize"] && m.on["close"] && m.on["end"]); hold("menu-minimized"); pick("minimize"); check("a row that is off does nothing", Up() && IsIconic(R)); pick("close"); check("and the menu is still there: close", gone(R) && Up()); } close();
    ShowWindow(G, SW_MAXIMIZE); Sleep(500); open(); const POINT low = OnScreen(false, 200, Slot(0, 1, kCard, 22) + 110); check("at the right edge", ask(low)); { INPUT in[4]{}; for (int i = 0; i < 4; ++i) { in[i].type = INPUT_MOUSE; in[i].mi.dwFlags = i & 1 ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; } const POINT p = m.at["minimize"]; SetCursorPos(p.x, p.y); Sleep(150); SendInput(4, in, sizeof(INPUT)); } Sleep(1000); check("a double click on a row: once, and no click on the view after it", Up() && IsIconic(G)); close(); ShowWindow(G, SW_RESTORE); Sleep(400);
    R = spawn(L"R own", L"VdRed"); Front(R); open(); ask(card(0, 2)); kill(R); Sleep(900); check("its window goes under the menu", Up()); tap(VK_ESCAPE); check("and the menu with it: Esc goes back", Until(false, 2500)); Sleep(300);
    open(); { const POINT c = card(0, 1); Glide(c.x, c.y, 100); Sleep(400); const POINT q = OnScreen(false, 220 - 61, -kCard / 2 + 22); Click(q.x, q.y); Sleep(1000); const POINT p = OnScreen(true, 0, 10); check("a pinned window", ask(p) && has({"minimize", "close", "end"})); hold("menu-pinned"); pick("minimize"); check("minimize", IsIconic(G) && Up()); ask(p); pick("end"); check("end task", gone(G) && Up()); } close(); shown.clear();
    S = spawn(L"D own", L"VdDialog"); Sleep(400); open(); check("a window with a dialog", ask(card(0, 1)) && !m.on["minimize"] && m.on["close"]); pick("close"); check("close: to it, as by its cross", Until(false, 2500) && IsWindow(S)); kill(S); shown.clear(); Sleep(300);
    }
    if (want(L"end")) {
    G = spawn(L"G own", L"VdGreen"); S = spawn(L"S own", L"VdStubborn"); Front(S); open(); ask(card(0, 2)); pick("close"); Sleep(2800); check("one that does not close", IsWindow(S) && Up()); hold("stuck"); ask(card(0, 2)); pick("end"); check("end task", gone(S) && IsWindow(G) && Up()); close(); shown.clear(); shown.push_back(G);
    ShowWindow(G, SW_MINIMIZE); const HWND H = spawn(L"H own", L"VdHung"); DWORD hp = 0; GetWindowThreadProcessId(H, &hp); const HANDLE q = OpenProcess(SYNCHRONIZE, FALSE, hp); Sleep(1500); Click(1280, 720); Sleep(6500); ShowWindow(G, SW_RESTORE); Front(G); HWND ghost = nullptr; for (int i = 0; i < 100 && !ghost; ++i) { Sleep(50); for (HWND h = GetTopWindow(nullptr); h && !ghost; h = GetWindow(h, GW_HWNDNEXT)) if (!wcscmp(Cls(h), L"Ghost")) ghost = h; } Sleep(500); shown.push_back(ghost); { int own = 0, theirs = 0; for (auto& w : ListWindows(0, [](HWND) { return 0; })) { own += w.h == H; theirs += w.h == ghost; } check("one that does not answer, for which Windows shows a window of its own: one card", ghost && !own && theirs == 1); if (!ghost || own || theirs != 1) TellWindows(); }
    open(); check("its menu", ask(card(1, 2)) && m.on["end"]); hold("hung"); pick("end"); check("end task: that program, and no other", q && WaitForSingleObject(q, 3000) == WAIT_OBJECT_0 && gone(H) && Up() && IsWindow(G)); CloseHandle(q); check("and Windows' own window goes with it", gone(ghost) && Up()); close(); kill(G); shown.clear();
    struct { const wchar_t* run; const wchar_t* cls; const char* n; } sys[] = {{L"C:\\Windows\\explorer.exe C:\\r", L"CabinetWClass", "a folder: not to be ended"}, {L"C:\\Windows\\explorer.exe ms-settings:about", L"ApplicationFrameWindow", "a store app: not to be ended"}, {L"C:\\r\\DesktopTiltSettings.exe", L"DesktopTilt.settings", "the program's own settings: not to be ended"}, {L"C:\\Windows\\System32\\charmap.exe", L"#32770", "an ordinary program of Windows: that can"}};
    for (auto& k : sys) { std::wstring c = k.run; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { check(k.n, false); continue; } CloseHandle(pi.hThread); HWND h = nullptr; for (int i = 0; i < 300 && !h; ++i) { Sleep(50); for (HWND w = nullptr; !h && (w = FindWindowExW(nullptr, w, k.cls, nullptr)) != nullptr;) if (IsWindowVisible(w) && !Cloak(w) && GetWindowTextLengthW(w)) h = w; } Sleep(2500); shown.push_back(h); Front(h); const bool last = &k == sys + 3; open(); const bool ok = ask(card(0, 1)); if (!ok) { TellWindows(); hold("no-menu"); } check(k.n, ok && m.on["close"] && m.on["end"] == last); hold(last ? "charmap" : k.cls[0] == L'C' ? "explorer" : "other"); pick(last ? "end" : "close"); check(last ? "and it is" : "close", (gone(h) || !IsWindowVisible(h) || Cloak(h)) && Up()); close(); if (IsWindow(h)) PostMessageW(h, WM_CLOSE, 0, 0); CloseHandle(pi.hProcess); shown.clear(); Sleep(500); }
    }
    if (want(L"stack")) {   // three windows of one process
    const float step = .62f * 440; const POINT mid = OnScreen(false, 0, 0), two = OnScreen(false, -step - 220 + step * .35f, 30); auto left = [] { int n = 0; for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr;) ++n; return n; }; auto many = [&] { M = spawn(L"M", L"VdMany"); for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr;) shown.push_back(h); };
    many(); open(); Glide(mid.x, mid.y, 150); Sleep(700); check("tilt: one of a stack that is spread out", ask(two) && has({"minimize", "close", "all", "end"})); hold("menu-stack"); pick("close"); Sleep(900); check("close: that one only", left() == 2 && Up()); Glide(300, 60, 100); Sleep(600); Glide(mid.x, mid.y, 150); Sleep(700); ask(mid); pick("all"); Sleep(900); check("close all windows", left() == 0 && Up()); close(); shown.clear();
    many(); G = spawn(L"G own", L"VdGreen"); Front(G); open(); const POINT s2 = OnScreen(false, 0, Slot(1, 2, kCard, 22)); Glide(s2.x, s2.y, 150); Sleep(700); ask(s2); pick("end"); for (int i = 0; i < 60 && left(); ++i) Sleep(50); check("end task: all windows of that process, and no other", left() == 0 && IsWindow(G) && Up()); close(); kill(G); shown.clear();
    S = spawn(L"S", L"VdStubborn"); G = spawn(L"G", L"VdGreen"); R = spawn(L"R", L"VdRed"); Front(S); Front(G); Front(R); open(); Glide(mid.x, mid.y, 150); Sleep(700); ask(mid); pick("all"); Sleep(3200); check("close all windows: one of them stays, for it does not close", IsWindow(S) && !IsWindow(G) && !IsWindow(R) && Up()); hold("one-left"); close(); kill(S); shown.clear();
    }
    for (int place = 0; place < 2; ++place) if (want(place ? L"place" : L"grid")) {
    const char* n = place ? "by place" : "grid"; auto say = [&](const char* t, bool ok) { check((std::string(n) + ": " + t).c_str(), ok); }; auto left = [] { int n = 0; for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr;) ++n; return n; }; if (place) say("in the file", ToFile("grid_arrange", "place"));
    M = spawn(L"M", L"VdMany"); for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr;) { shown.push_back(h); if (place) MoveWindow(h, 1300, 160, 1100, 640, TRUE); } R = spawn(L"R own", L"VdRed"); if (place) MoveWindow(R, 60, 160, 1100, 640, TRUE); Sleep(300); Front(R); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500);
    const POINT red = place ? POINT{610, 480} : POINT{674, 560}, stack = place ? POINT{1850, 480} : POINT{1886, 560}, one{1280, 330}, left2{674, 640}; say("one window", ask(red) && has({"minimize", "close", "end"})); hold(place ? "place-menu" : "grid-menu"); tap(VK_ESCAPE); Sleep(700); say("Esc: the menu only", Up());
    say("a closed stack: only what is for all of it", ask(stack) && has({"all"})); hold(place ? "place-stack" : "grid-stack"); tap(VK_ESCAPE); Click(stack.x, stack.y); Sleep(1100); say("one of an open stack", ask(one) && has({"minimize", "close", "all", "end"})); hold(place ? "place-level" : "grid-level"); tap(VK_ESCAPE); Sleep(700); say("Esc: the menu, not the stack", Up() && ask(one)); pick("close"); Sleep(1000); say("close: one of them", left() == 2 && Up());
    say("beside the windows: no menu, and the stack stays open", !ask({40, 700}) && Up() && ask(left2)); pick("all"); Sleep(1200); say("close all windows", left() == 0 && IsWindow(R) && Up()); ask(place ? red : POINT{1280, 560}); pick("minimize"); Sleep(900); say("minimize", IsIconic(R) && Up()); hold(place ? "place-minimized" : "grid-minimized"); close();
    ShowWindow(R, SW_RESTORE); Sleep(400); open(); ask(place ? red : POINT{1280, 560}); pick("end"); say("end task", gone(R) && Up()); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); close(); if (place) ToFile("grid_arrange", "rows"); say("the tilt layout again", LayoutInFile() == "tilt"); shown.clear();
    }
    if (want(L"keys")) {
    DeleteFileA("keys.txt"); const HWND K = spawn(L"K own", L"VdKeys"); R = spawn(L"R own", L"VdRed"); auto typed = [] { std::string s; FILE* f = nullptr; if (!fopen_s(&f, "keys.txt", "r") && f) { char b[4096]; while (fgets(b, sizeof b, f)) s += b; fclose(f); } DeleteFileA("keys.txt"); return s; };
    const WORD sh = VK_LSHIFT, win = VK_LWIN; const POINT p = card(1, 2); auto button = [](bool down) { Button(down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP); Sleep(50); };
    // what is done, in this order: S s Shift down and up, W w Win, B b the right button
    for (const char* o : {"SBbs", "SBsb", "WSBbsw", "WSBbws", "SWBbsw", "SWBbws", "WSBsbw", "WSBwsb", "SBWbws", "SBbWsw"}) {
        Front(R); Front(K); open(); Glide(p.x, p.y, 100); Sleep(200); typed(); const int n = LastMenu().n; for (const char* c = o; *c; ++c) switch (*c) { case 'S': Key(sh, true); break; case 's': Key(sh, false); break; case 'W': Key(win, true); break; case 'w': Key(win, false); break; default: button(*c == 'B'); }
        const bool menu = came(n); Sleep(700); const std::string t = typed(), order = std::string("keys ") + o + ": the menu, no other layout, no Start"; const bool there = Up() && LayoutInFile() == "tilt" && GetForegroundWindow() == K; tap(VK_ESCAPE); Sleep(800); const bool still = Up(); check(order.c_str(), menu && there && still);
        const size_t e = t.rfind("10u"); const bool filled = e != std::string::npos && e >= 8 && t.compare(e - 8, 8, "E8d E8u ") == 0; check("      an unused key right before Shift is let go of", filled); if (!filled) printf("      %s\n", t.c_str()); close(); check("      and the same window has the keyboard", GetForegroundWindow() == K); }
    Front(K); Front(R); SetCursorPos(300, 60); Key(win, true); Keys({VK_TAB}); Until(true, 2000); Sleep(1100); Keys({VK_TAB}); Sleep(300); { const int n = LastMenu().n; Glide(p.x, p.y, 100); Sleep(200); Key(sh, true); button(true); button(false); Key(sh, false); const bool menu = came(n); Key(win, false); Sleep(900); check("Win kept down, a window chosen with Tab, then the menu: letting go of Win switches to nothing", menu && Up() && GetForegroundWindow() == R); } close();
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1400); check("Win+Shift by itself still changes the layout", Up() && LayoutInFile() == "grid"); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); check("and back", LayoutInFile() == "tilt"); tap(VK_LWIN); check("Win by itself still goes back", Until(false, 2500)); Sleep(400); check("and no Start", GetForegroundWindow() == R);
    Front(R); open(); ask(card(0, 2)); Glide(300, 60, 100); tap(VK_DOWN); Glide(500, 80, 60); hold("keys-down"); tap(VK_RETURN); Sleep(600); check("Down, Enter: the first row", IsIconic(R) && Up()); close(); ShowWindow(R, SW_RESTORE); Sleep(300); Front(R); open(); ask(card(0, 2)); Glide(300, 60, 100); tap('S'); tap('S'); tap(VK_SPACE); check("S, S, Space: the second row", gone(R) && Up()); close();
    R = spawn(L"R own", L"VdRed"); Front(R); open(); ask(card(0, 2)); Glide(300, 60, 100); tap(VK_UP); hold("keys-up"); tap(VK_RETURN); check("Up, Enter: the last row", gone(R) && Up()); typed(); tap(VK_DOWN); tap(VK_RETURN); check("with no menu these keys are the window's again", typed().find("28d") != std::string::npos && Up()); close();
    R = spawn(L"R own", L"VdRed"); Front(R); open(); ask(card(0, 2)); tap('E'); Sleep(900); check("E with the menu there: the next desktop, without it", Up() && now() == 2); tap('Q'); Sleep(900); tap(VK_ESCAPE); check("Q, Esc: back", Until(false, 2500) && now() == 1); for (HWND h : {K, R}) kill(h); shown.clear(); DeleteFileA("keys.txt");
    }
    if (want(L"search")) {   // keyboard = search: with the menu there nothing is typed, and the keys that are left are the menu's
    check("search, in the file", ToFile("keyboard", "search")); Sleep(1300); DeleteFileA("keys.txt"); const HWND K = spawn(L"K own", L"VdKeys"); G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); SetWindowTextW(K, L"Quick notes"); SetWindowTextW(G, L"Budget Review"); SetWindowTextW(R, L"Annual report"); auto type = [&](const char* s) { for (; *s; ++s) { Keys({(WORD)(VkKeyScanA(*s) & 255)}); Sleep(60); } Sleep(900); };
    auto order = [&] { Front(R); Front(G); Front(K); open(); }; auto back = [&] { tap(VK_ESCAPE); return Until(false, 2500); }; const POINT field{1280, 50};
    order(); check("nothing typed yet: the menu of a card", ask(card(0, 3)) && has({"minimize", "close", "end"})); type("rev 7"); tap(VK_BACK); hold("search-menu"); { const int n = LastMenu().n; tap(VK_ESCAPE); Sleep(700); check("letters, a digit, Space: the menu stays, Esc closes it only", Up() && LastMenu().n == n); } check("and nothing has been typed: Esc goes back", back()); Sleep(400); check("to the same window", GetForegroundWindow() == K);
    order(); type("bud"); check("one that was found has a menu", ask(card(0, 1)) && has({"minimize", "close", "end"})); type("x "); hold("search-found"); tap(VK_ESCAPE); Sleep(600); tap(VK_RETURN); check("bud, the menu, x: still bud, Enter goes there", Until(false, 2500)); Sleep(400); check("to that window", GetForegroundWindow() == G);
    order(); type("bud"); ask(card(0, 1)); Glide(300, 60, 100); tap(VK_DOWN); tap(VK_RETURN); Sleep(600); check("Down, Enter: the first row, not the window", IsIconic(G) && Up()); ask(card(0, 1)); Glide(300, 60, 100); tap(VK_RETURN); Sleep(300); check("Enter with no row chosen: nothing", Up() && IsIconic(G)); close(); ShowWindow(G, SW_RESTORE); Sleep(300);
    order(); type("bud"); ask(card(0, 1)); SetWindowTextW(G, L"Something else"); Sleep(1200); tap(VK_ESCAPE); Sleep(500); check("its title changes, it is no longer found: the menu goes with it, Esc clears", Up()); check("Esc: back", back()); SetWindowTextW(G, L"Budget Review"); Sleep(300);
    order(); type("bud"); check("on the field: no menu, and the view stays", !ask(field) && Up()); ask(card(0, 1)); tap(VK_OEM_6); Sleep(1000); check("] with the menu there: the next desktop, without it", Up() && now() == 2); tap(VK_OEM_4); Sleep(1000); pick("minimize"); check("[: back, and no menu any more", now() == 1 && !IsIconic(G)); close();
    M = spawn(L"M", L"VdMany"); { int i = 0; for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr; ++i) { shown.push_back(h); SetWindowTextW(h, (L"Folder " + std::to_wstring(i)).c_str()); } } order(); type("fold"); check("of a stack that the search has spread out: for the one window", ask(card(1, 3)) && has({"minimize", "close", "end"})); hold("search-stack"); pick("close"); Sleep(900); { int n = 0; for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"VdMany", nullptr)) != nullptr;) ++n; check("close: that one", n == 2 && Up()); } close(); kill(FindWindowW(L"VdMany", nullptr));
    order(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); type("bud"); check("grid: one that was found", ask({1280, 600}) && has({"minimize", "close", "end"})); type("x"); hold("search-grid"); pick("end"); check("end task", gone(G) && IsWindow(R) && IsWindow(K) && Up()); Keys({VK_LWIN, VK_SHIFT}); Sleep(1300); close(); check("the tilt layout again", LayoutInFile() == "tilt");
    { std::string s; FILE* o = nullptr; if (!fopen_s(&o, "keys.txt", "r") && o) { char b[4096]; while (fgets(b, sizeof b, o)) s += b; fclose(o); } bool none = true; for (const char* k : {"52d", "45d", "42d", "58d", "20d", "08d", "0Dd", "28d", "DBd", "DDd"}) none &= s.find(k) == std::string::npos; check("none of these keys got to the window in front", none); if (!none) printf("      %s\n", s.c_str()); }
    check("navigate, in the file", ToFile("keyboard", "navigate")); Sleep(1000); for (HWND h : {K, R}) kill(h); shown.clear(); DeleteFileA("keys.txt");
    }
    if (part == L"admin") {   // by name only: "vdprobe child G own" runs as administrator already, DesktopTilt and this do not. Windows lets them end it all the same
    G = wait(L"VdGreen"); shown.push_back(G); DWORD pid = 0; GetWindowThreadProcessId(G, &pid); { const HANDLE p = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid); check("a program that is run as administrator", G && pid && !p); if (p) CloseHandle(p); } R = spawn(L"R own", L"VdRed"); Front(R); open();
    check("its menu: it can be ended", ask(card(1, 2)) && has({"minimize", "close", "end"}) && m.on["end"]); hold("admin"); tap(VK_ESCAPE); check("Esc: the menu only", Up() && IsWindow(G)); check("the menu once more", ask(card(1, 2)) && m.on["end"]); pick("end");
    bool gone = false; for (int k = 0; k < 40 && !gone; ++k) { Sleep(100); gone = !IsWindow(G); } check("End task ends it, the view stays", gone && Up()); check("the one beside it is still there", IsWindow(R) && ask(card(0, 1))); close();
    kill(R); for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
    }
    if (part == L"alt") {   // by name only: in the Alt+Tab view there is no menu, and the right button leaves it, with Shift or without
    check("in the file", ToFile("take_alt_tab", "1")); Sleep(800); G = spawn(L"G own", L"VdGreen"); R = spawn(L"R own", L"VdRed"); Front(G); Front(R); for (int i = 0; i < 2; ++i) { SetCursorPos(1280, 60); Key(VK_LMENU, true); Keys({VK_TAB}); check("Alt+Tab opens", Until(true, 2000)); Sleep(900); const int n = LastMenu().n; Glide(700, 700, 100); Sleep(200); if (!i) Key(VK_LSHIFT, true); Button(MOUSEEVENTF_RIGHTDOWN); Sleep(50); Button(MOUSEEVENTF_RIGHTUP); Sleep(50); if (!i) Key(VK_LSHIFT, false); const bool down = Until(false, 2500); Key(VK_LMENU, false); Sleep(600); check(i ? "the right button: back" : "Shift and the right button: back, and no menu", down && !Up() && LastMenu().n == n && GetForegroundWindow() == R); }
    ToFile("take_alt_tab", "0"); for (HWND h : {G, R}) kill(h); shown.clear();
    }
    if (part == L"front") {   // by name only, with DesktopTilt.exe --test-hold 1: the view is in front itself, and gives that back as it goes
    G = spawn(L"G own", L"VdGreen"); const auto held = [&] { const HWND f = GetForegroundWindow(); DWORD a = 0, b = 0; GetWindowThreadProcessId(f, &a); if (const HWND w = FindWindowW(nullptr, L"DesktopTilt")) GetWindowThreadProcessId(w, &b); return f && f != G && f != R && (a == b || !wcsncmp(Cls(f), L"DesktopTilt", 11)); }; auto go = [&](const char* row) { R = spawn(L"R own", L"VdRed"); Front(G); Front(R); open(); check("the view is in front", held()); const bool ok = ask(card(0, 2)) && m.on[row]; check(row, ok && held()); pick(row); Sleep(500); };
    go("minimize"); check("the window that was in front is minimized, the view stays", IsIconic(R) && Up()); close(); check("then the next one is in front, and it is still minimized", GetForegroundWindow() == G && IsIconic(R)); kill(R);
    go("close"); check("closed, the view stays", gone(R) && Up()); close(); check("then the next one is in front", GetForegroundWindow() == G);
    go("end"); check("ended, the view stays", gone(R) && Up()); close(); check("then the next one is in front", GetForegroundWindow() == G);
    R = spawn(L"R own", L"VdRed"); Front(G); Front(R); open(); check("the view is in front", held()); ask(card(1, 2)); tap(VK_DOWN); tap(VK_RETURN); check("Down, Enter reach the menu", IsIconic(G) && Up()); ask(card(0, 2)); tap(VK_ESCAPE); check("Esc: the menu only", Up()); close(); check("back to the window from before", GetForegroundWindow() == R); for (HWND h : {G, R}) kill(h); shown.clear();
    }
    close(); for (int i = 0; i < 40; ++i) for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) if (!wcsncmp(Cls(h), L"Vd", 2)) { kill(h); break; }   // what a failure has left behind
    for (HWND o : others) ShowWindow(o, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
static int Demo(VDesk& v) {
    auto view = [] { Keys({VK_LWIN, VK_TAB}); }; auto card = [&](const wchar_t* c) { int y = 720; HWND h; if (!FindCard(v, c, y, h)) printf("no card of %ls\n", c); Glide(2230, y, 800); Sleep(350); Press(); Until(false, 3000); };
    Glide(1500, 800, 10); Sleep(1200); view(); Sleep(1700); Glide(998, 1270, 900); Sleep(300); Press(); Sleep(1500); Glide(1250, 1270, 500); Sleep(200); Press(); Sleep(1500); Glide(746, 1270, 700); Sleep(200); Press(); Sleep(1300);
    card(L"Notepad"); Sleep(1300); view(); Sleep(1300); card(L"CabinetWClass"); Sleep(1200); view(); Sleep(1300); Glide(900, 600, 700); Sleep(300); Press(); Until(false, 3000); Sleep(1000); return 0;
}
// ---- the taskbar and the view: which of the two is in front, and for how long
static bool TrayInFront() { HWND o = FindWindowW(L"DesktopTilt.overlay", nullptr), t = FindWindowW(L"Shell_TrayWnd", nullptr); for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) { if (h == o) return false; if (h == t) return true; } return false; }
static void AutoHide(bool on) { APPBARDATA d{sizeof d}; d.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr); d.lParam = on ? ABS_AUTOHIDE : ABS_ALWAYSONTOP; SHAppBarMessage(ABM_SETSTATE, &d); Sleep(900); }
static int Taskbar(VDesk& v, bool shot) {
    int bad = 0; const auto quit = [](const wchar_t* c) { if (HWND h = FindWindowW(c, nullptr)) { PostMessageW(h, WM_CLOSE, 0, 0); Sleep(300); } };
    DeskList l; v.List(l); for (int i = (int)l.d.size(); i-- > 2;) v.Remove(l.d[i].id); Sleep(400); v.List(l);
    auto watch = [&](const char* n, int ms, int desk) {   // from the moment the key or the button went down; desk: where that leads
        double first = -1, sum = 0, was = NowMs(); const double s = was; bool now = false; while (NowMs() - s < ms) { Sleep(1); now = TrayInFront(); const double t = NowMs(); if (now) { if (first < 0) first = t - s; sum += t - was; } was = t; }
        DeskList d; v.List(d); const bool up = Up(), ok = up && d.current + 1 == desk && !now && sum < 17;   // less than a picture of the screen, at 60 Hz
        bad += !ok; printf("%s: %s, on desktop %d of %zu, view %s", ok ? "ok  " : "FAIL", n, d.current + 1, d.d.size(), up ? "up" : "down"); if (first >= 0) printf("; the taskbar came in front after %.0f ms, for %.1f ms%s", first, sum, now ? " AND STILL IS" : ""); printf(", foreground %ls\n", Cls(GetForegroundWindow())); };
    // For a while after a switch a window of explorer lies over the middle of the row, not to be seen, and takes the clicks.
    auto click = [&](float x, float y) { SetCursorPos((int)x, (int)y); const double s = NowMs(); while (NowMs() - s < 5000 && wcscmp(Cls(WindowFromPoint({(LONG)x, (LONG)y})), L"DesktopTilt.overlay")) Sleep(20); if (NowMs() - s > 100) printf("      (the view got the mouse after %.0f ms)\n", NowMs() - s); Click((int)x, (int)y); };
    timeBeginPeriod(1); const APPBARDATA q{sizeof q}; const bool hid = (SHAppBarMessage(ABM_GETSTATE, (APPBARDATA*)&q) & ABS_AUTOHIDE) != 0;
    for (int hide = 0; hide < (shot ? 1 : 2); ++hide) for (int full = shot; full < 2; ++full) {
        printf("== taskbar %s, %s\n", hide ? "hidden by itself" : "always there", full ? "a full-screen window on desktop 1" : "ordinary windows"); AutoHide(hide != 0);
        v.Switch(l.d[1].id); Sleep(700); Spawn(L"G"); Sleep(800); v.Switch(l.d[0].id); Sleep(700); Spawn(full ? L"F" : L"R"); Sleep(900); if (HWND w = FindWindowW(full ? L"VdFull" : L"VdRed", nullptr)) Front(w); Sleep(400); SetCursorPos(900, 500);
        Hot(); if (!Until(true, 2000)) { printf("FAIL: did not open\n"); ++bad; continue; } watch("opens", 900, 1);
        auto tile = [&](float i, float n) { click(998 + (i - 1 - (n - 1) / 2) * 252, 1290); };
        Keys({'E'}); watch("E", shot ? 10000 : 900, 2);
        if (!shot) {
            Keys({'Q'}); watch("Q", 900, 1); tile(2, 2); watch("a click on the second", 900, 2); tile(1, 2); watch("a click on the first", 900, 1);
            Keys({VK_CONTROL, VK_LWIN, VK_RIGHT}); watch("Ctrl+Win+Right", 1100, 2); Keys({VK_CONTROL, VK_LWIN, VK_LEFT}); watch("Ctrl+Win+Left", 1100, 1);
            click(998 + 126 + 112 + 28 + 28, 1274); watch("the plus", 1100, 1); Keys({'E'}); Sleep(700); Keys({'E'}); watch("E twice", 900, 3); click(998 + 252 + 112 - 17, 1274 - 63 + 17); watch("the cross of the one on show", 1300, 2);
        }
        Keys({VK_ESCAPE}); Until(false, 2500); Sleep(300); { DeskList d; v.List(d); for (int i = (int)d.d.size(); i-- > 2;) v.Remove(d.d[i].id); } for (const wchar_t* c : {L"VdFull", L"VdRed", L"VdGreen"}) quit(c);
    }
    AutoHide(hid); printf("%d failed\n", bad); return bad;
}
// A screen of any shape: where things are comes from narrow.h, as in the program.
static int Screen(VDesk& v) {
    const float W = (float)GetSystemMetrics(SM_CXSCREEN), H = (float)GetSystemMetrics(SM_CYSCREEN), S = H / 1440, U = W / S, D = 1.15f * W; DeskList l; v.List(l); const int n = (int)l.d.size(); printf("      %.0f x %.0f, %d desktops\n", W, H, n); if (n < 2) { printf("needs two desktops\n"); return 1; }
    auto places = [&](bool roof) { Places p{1.15f, .66f, .39f, 12, 440, .872f, 1200, 20, 180, .743f, .885f, 224}; p.Fit(U, roof ? 92.f : 0.f); return p; }; const Places at = places(false);
    auto seen = [&](const Pose& ps, float x, float y) { const Plane p = MakePlane(ps, W, H, D); float c[4]; for (int i = 0; i < 4; ++i) c[i] = p.a[i] + p.b[i] * x * S + p.c[i] * y * S; return POINT{(LONG)((c[0] / c[3] + 1) / 2 * W), (LONG)((1 - c[1] / c[3]) / 2 * H)}; };
    const float ch = 56 + std::round((at.colW - 20) * 9 / 16), ps = 34 + std::round((at.pinW - 14) * 9 / 16) + 7;
    auto slot = [&](int i, int k, float h, float gap) { const float total = k * (h + gap) - gap; return (total > at.colH ? -at.colH / 2 : -total / 2) + h / 2 + i * (h + gap); };
    auto card = [&](int i, int k, float x, float y) { return seen(MakePose(at.colX, at.colY, 1, -20, 0, W, H, D), x, slot(i, k, ch, 22) + y); }; auto pin = [&](float x, float y) { return seen(MakePose(at.pinX, at.colY, 1, -20, 0, W, H, D), x, y); };
    const int most = 16; auto tileW = [&](int k) { return at.Tile(U, k, k < most, 28); }; auto gapW = [&](int k) { return at.Gap(U, k, k < most, 28); }; auto tile = [&](int i, int k, float side = 0) { const float w = tileW(k); return seen(MakePose(at.rowX, .885f, 1, 0, 14, W, H, D), (i - 1 - (k - 1) * .5f) * (w + gapW(k)) + side * w * .5f, 0); };
    ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm)); auto on = [&](HWND h) { DeskList d; GUID id{}; if (v.List(d) && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (size_t i = 0; i < d.d.size(); ++i) if (d.d[i].id == id) return (int)i + 1; return 0; }; auto now = [&] { DeskList d; return v.List(d) ? d.current + 1 : 0; };
    int bad = 0; auto check = [&](const char* w, bool ok) { printf("%s: %s (view %s, on desktop %d, foreground %ls)\n", ok ? "ok  " : "FAIL", w, Up() ? "up" : "down", now(), Cls(GetForegroundWindow())); bad += !ok; fflush(stdout); }; auto inside = [&](POINT p) { return p.x >= 0 && p.x < W && p.y >= 0 && p.y < H; };
    v.Switch(l.d[0].id); Sleep(800); for (const wchar_t* c : {L"S own", L"G own", L"R own"}) { Spawn(c); Sleep(900); } const HWND R = FindWindowW(L"VdRed", nullptr), G = FindWindowW(L"VdGreen", nullptr), T = FindWindowW(L"VdStubborn", nullptr);
    std::vector<HWND> others; auto alone = [&] { for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (w.h != R && w.h != G && w.h != T && !Cloak(w.h)) { others.push_back(w.h); ShowWindow(w.h, SW_HIDE); Sleep(100); } };
    std::vector<HWND> L; auto list = [&](HWND without = nullptr) { L.clear(); for (auto& w : ListWindows(0, [](HWND) { return 0; })) if (!Cloak(w.h) && w.h != without) L.push_back(w.h); }; auto place = [&](HWND h) { return (int)(std::find(L.begin(), L.end(), h) - L.begin()); };
    auto tap = [](WORD k) { Keys({k}); Sleep(200); }; auto open = [&](HWND without = nullptr) { alone(); Front(T); Front(G); Front(R); list(without); SetCursorPos((int)W / 3, 6); Keys({VK_LWIN, VK_TAB}); const bool u = Until(true, 2000); Sleep(1500); return u; }; auto shut = [&] { if (Up()) { tap(VK_ESCAPE); Until(false, 2500); } Sleep(400); }; auto done = [&](HWND w) { const bool d = Until(false, 3000); Sleep(400); return d && GetForegroundWindow() == w; };
    auto hold = [](const char* n) { if (!GetEnvironmentVariableW(L"VDHOLD", nullptr, 0)) return; const std::string f = std::string("hold.") + n; FILE* o = nullptr; if (!fopen_s(&o, f.c_str(), "w") && o) fclose(o); for (int i = 0; i < 150 && GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) Sleep(100); DeleteFileA(f.c_str()); };
    auto click = [](POINT p) { SetCursorPos(p.x - 4, p.y); Sleep(100); Click(p.x, p.y); }; const float half = at.colW / 2, ph = at.pinW / 2;
    if (U < Places::kWide) { bool in = inside(card(0, 1, half, -ch / 2)) && inside(card(0, 1, half, ch / 2)) && inside(pin(-ph, 0)); for (int i = 1; i <= n; ++i) in &= inside(tile(i, n, -1)) && inside(tile(i, n, 1)); check("all of it is inside the screen", in); }
    check("opens", open()); hold("open"); click(card(place(G), (int)L.size(), half - 10, ch / 2 - 20)); check("a click at the right end of a card: that window", done(G));
    open(); click(card(place(T), (int)L.size(), 12 - half, ch / 2 - 20)); check("at the left end: that one", done(T));
    open(); { const POINT p = tile(n, n); SetCursorPos(p.x, p.y); Sleep(500); hold("row"); click(p); } Sleep(1500); check("the last desktop", Up() && now() == n); click(tile(1, n)); Sleep(1500); check("and the first one", Up() && now() == 1); shut();
    open(); click(card(place(G), (int)L.size(), half - 61, 22 - ch / 2)); Sleep(1200); check("the pin leaves the view open", Up() && IsWindow(G)); SetCursorPos((int)W / 3, 6); Sleep(500); hold("pinned"); click(pin(ph - 45, ps / 2 - 12)); check("a click on the pinned card: that window", done(G));
    open(G); click(card(place(T), (int)L.size(), 0, 20)); check("the column has closed up", done(T)); open(G); click(pin(ph - 43, 17 - ps / 2)); Sleep(1000); check("not pinned any more", Up()); shut(); Sleep(300);
    { open(); const POINT a = card(place(R), (int)L.size(), 0, 30), b = tile(2, n); SetCursorPos(a.x, a.y); Sleep(300); Button(MOUSEEVENTF_LEFTDOWN); Sleep(60); Glide(b.x, b.y, 600); Sleep(400); hold("drag"); Button(MOUSEEVENTF_LEFTUP); Sleep(1200); check("dragged onto the second desktop: it is there", Up() && on(R) == 2 && on(G) == 1 && now() == 1); shut();
      v.Switch(l.d[1].id); Sleep(1000); alone(); Front(R); Keys({VK_LWIN, VK_TAB}); Until(true, 2000); Sleep(1500); const POINT c = card(0, 1, 0, 30), d = tile(1, n); SetCursorPos(c.x, c.y); Sleep(300); Button(MOUSEEVENTF_LEFTDOWN); Sleep(60); Glide(d.x, d.y, 600); Sleep(300); Button(MOUSEEVENTF_LEFTUP); Sleep(1200); check("and back to the first", Up() && on(R) == 1); shut(); v.Switch(l.d[0].id); Sleep(1000); }
    open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1800); hold("grid"); check("Win+Shift: the grid layout", Up() && LayoutInFile() == "grid"); { const Pose r = MakePose(.5f, .885f, 1, 0, 0, W, H, D); const POINT p = seen(r, (n - 1) * .5f * (tileW(n) + gapW(n)), 0); click(p); } Sleep(1500); check("the last desktop there", Up() && now() == n); shut(); v.Switch(l.d[0].id); Sleep(1000); open(); Keys({VK_LWIN, VK_SHIFT}); Sleep(1500); check("back to the tilt layout", LayoutInFile() == "tilt"); shut();
    ToFile("keyboard", "search"); Sleep(1300); SetWindowTextW(G, L"Budget Review"); check("search first: opens", open()); hold("search"); for (const char* t = "budget"; *t; ++t) { Keys({(WORD)toupper(*t)}); Sleep(60); } Sleep(700); hold("found"); { const Places q = places(true); const POINT p = seen(MakePose(q.colX, q.colY, 1, -20, 0, W, H, D), half - 10, 20); click(p); } check("typed, and the one card that is left clicked", done(G)); ToFile("keyboard", "navigate"); Sleep(1300);
    ToFile("take_alt_tab", "1"); Sleep(1300); Front(T); Front(G); Front(R); { auto key = [](WORD k, bool up) { INPUT i{INPUT_KEYBOARD}; i.ki.wVk = k; i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(40); }; key(VK_MENU, false); key(VK_TAB, false); key(VK_TAB, true); const bool u = Until(true, 2000); Sleep(1000); hold("alt"); key(VK_MENU, true); check("Alt+Tab: the window used before", u && done(G)); } ToFile("take_alt_tab", "0"); Sleep(1300);
    for (HWND h : {R, G, T}) { DWORD pid; GetWindowThreadProcessId(h, &pid); if (HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid)) { TerminateProcess(p, 0); CloseHandle(p); } } for (HWND h : others) ShowWindow(h, SW_SHOWNA); printf("%d failed\n", bad); return bad;
}
int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && !wcscmp(argv[1], L"--capture")) return CaptureMain(wcsstr(GetCommandLineW(), L"--capture"));
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); const int late = argc > 3 ? _wtoi(argv[3]) : 0; if (argc > 3 && !late) g_own = argv[3]; if (argc > 2) { g_stubborn = argv[2][0] == L'S'; g_full = argv[2][0] == L'F'; g_many = argv[2][0] == L'M'; g_hung = argv[2][0] == L'H'; g_keys = argv[2][0] == L'K'; } if (argc > 2 && !wcscmp(argv[1], L"child")) { if (late) Sleep(late); return Child(argv[2][0] == L'R', argv[2][0] == L'D'); }
    setvbuf(stdout, nullptr, _IONBF, 0); winrt::init_apartment(winrt::apartment_type::multi_threaded); VDesk v; const double t = NowMs(); if (!v.Connect()) { printf("connect failed 0x%08X\n", (unsigned)v.last); return 1; } printf("connected in %.1f ms\n", NowMs() - t);
    DeskList l; if (!v.List(l)) { printf("list failed 0x%08X\n", (unsigned)v.last); return 1; } if (l.d.size() < 2) { v.Create(); printf("create desktop 0x%08X\n", (unsigned)v.last); Sleep(500); v.List(l); }
    if (argc > 2 && !wcscmp(argv[1], L"make")) { for (int i = (int)l.d.size(); i < _wtoi(argv[2]); ++i) v.Create(); v.List(l); printf("%zu desktops, on %d\n", l.d.size(), l.current + 1); return 0; }
    if (argc > 2 && !wcscmp(argv[1], L"keep")) { for (int i = (int)l.d.size(); i-- > std::max(1, _wtoi(argv[2]));) v.Remove(l.d[i].id); v.List(l); printf("%zu desktops, on %d\n", l.d.size(), l.current + 1); return 0; }
    if (argc > 1 && (!wcscmp(argv[1], L"papers") || (argc > 2 && (!wcscmp(argv[1], L"paper") || !wcscmp(argv[1], L"colour") || !wcscmp(argv[1], L"slides"))))) {
        ComPtr<IDesktopWallpaper> dw; HRESULT hr = CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw)); if (FAILED(hr)) { printf("no wallpapers 0x%08X\n", (unsigned)hr); return 1; }
        if (!wcscmp(argv[1], L"paper")) { dw->Enable(TRUE); LPWSTR id = nullptr; if (argc > 3) hr = dw->GetMonitorDevicePathAt(_wtoi(argv[3]) - 1, &id); if (SUCCEEDED(hr)) hr = dw->SetWallpaper(id, argv[2]); CoTaskMemFree(id); }
        else if (!wcscmp(argv[1], L"colour")) { const DWORD c = wcstoul(argv[2], nullptr, 16); hr = dw->SetBackgroundColor(RGB(c >> 16, c >> 8 & 255, c & 255)); if (SUCCEEDED(hr)) hr = dw->Enable(FALSE); }
        else if (!wcscmp(argv[1], L"slides")) { ComPtr<IShellItem> f; ComPtr<IShellItemArray> a; dw->Enable(TRUE); hr = SHCreateItemFromParsingName(argv[2], nullptr, IID_PPV_ARGS(&f)); if (SUCCEEDED(hr)) hr = SHCreateShellItemArrayFromShellItem(f.Get(), IID_PPV_ARGS(&a)); if (SUCCEEDED(hr)) hr = dw->SetSlideshow(a.Get()); }
        if (argc > 2) { Sleep(700); printf("%ls: 0x%08X\n", argv[1], (unsigned)hr); } v.List(l);
        auto say = [](const wchar_t* n, const std::wstring& p) { printf("  %ls: %ls (%s)\n", n, p.empty() ? L"-" : p.c_str(), p.empty() ? "none" : GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES ? "there" : "gone"); };
        for (size_t i = 0; i < l.d.size(); ++i) say(((int)i == l.current ? L"desktop " + std::to_wstring(i + 1) + L", on screen" : L"desktop " + std::to_wstring(i + 1)).c_str(), l.d[i].wallpaper); LPWSTR s = nullptr; dw->GetWallpaper(nullptr, &s); say(L"common", s ? s : L""); COLORREF c = 0; dw->GetBackgroundColor(&c); printf("  background colour %d %d %d\n", GetRValue(c), GetGValue(c), GetBValue(c)); return FAILED(hr);
    }
    if (argc > 2 && !wcscmp(argv[1], L"go")) { const int i = _wtoi(argv[2]) - 1; return i >= 0 && i < (int)l.d.size() && v.Switch(l.d[i].id) ? 0 : 1; }
    if (argc > 1 && !wcscmp(argv[1], L"cards")) return Cards(v);
    if (argc > 1 && !wcscmp(argv[1], L"keys")) return KeyTest();
    if (argc > 1 && !wcscmp(argv[1], L"quick")) return Quick(v);
    if (argc > 1 && !wcscmp(argv[1], L"behind")) return Behind(v);
    if (argc > 1 && !wcscmp(argv[1], L"leave")) return Leave();
    if (argc > 1 && !wcscmp(argv[1], L"grid")) return Grid(v);
    if (argc > 1 && !wcscmp(argv[1], L"place")) return Place(v);
    if (argc > 1 && !wcscmp(argv[1], L"screen")) return Screen(v);
    if (argc > 1 && !wcscmp(argv[1], L"other")) return Other();
    if (argc > 1 && !wcscmp(argv[1], L"groups")) return Groups(v, argc > 2 ? argv[2] : L"");
    if (argc > 1 && !wcscmp(argv[1], L"drag")) return Drag(v, argc > 2 ? argv[2] : L"");
    if (argc > 1 && !wcscmp(argv[1], L"search")) return Search(v);
    if (argc > 1 && !wcscmp(argv[1], L"menu")) return MenuTest(v, argc > 2 ? argv[2] : L"");
    if (argc > 1 && !wcscmp(argv[1], L"manage")) return Manage(v);
    if (argc > 1 && (!wcscmp(argv[1], L"tab") || !wcscmp(argv[1], L"q"))) return PressOnce(argv[1][0] == L't');
    if (argc > 1 && !wcscmp(argv[1], L"fs")) return Game();
    if (argc > 1 && !wcscmp(argv[1], L"ghost")) return Ghost();
    if (argc > 1 && !wcscmp(argv[1], L"store")) return Store(v);
    if (argc > 1 && !wcscmp(argv[1], L"taskbar")) return Taskbar(v, argc > 2);
    if (argc > 1 && !wcscmp(argv[1], L"demo")) return Demo(v);
    const double t2 = NowMs(); if (!v.List(l)) { printf("list failed 0x%08X\n", (unsigned)v.last); return 1; } printf("%zu desktops, current %d, listed in %.1f ms\n", l.d.size(), l.current, NowMs() - t2); for (auto& d : l.d) printf("  %08lX name '%ls' wallpaper '%ls'\n", d.id.Data1, d.name.c_str(), d.wallpaper.c_str()); if (l.d.size() < 2) return 1;
    Gpu g; if (!g.Init()) { printf("no gpu\n"); return 1; } const GUID a = l.d[0].id, b = l.d[1].id;
    v.Switch(b); Sleep(800); Spawn(L"G"); Sleep(1200); v.Switch(a); Sleep(800); Spawn(L"R"); Sleep(1200);
    Window(g, L"VdRed"); Window(g, L"VdGreen");
    Watch(g, v, b, nullptr, "== switch 1 -> 2, no overlay"); Sleep(500); Watch(g, v, a, nullptr, "== switch 2 -> 1, no overlay"); Sleep(500);
    std::atomic<HWND> ov{nullptr}; std::thread([&] { WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"VdOverlay"; c.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH); RegisterClassW(&c);
        HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, c.hInstance, nullptr); SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE); ShowWindow(h, SW_SHOWNOACTIVATE); ov = h; MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); }).detach();
    while (!ov) Sleep(10); Sleep(500); Watch(g, v, b, ov, "== switch 1 -> 2, overlay up"); Sleep(500); Watch(g, v, a, ov, "== switch 2 -> 1, overlay up");
    for (const wchar_t* c : {L"VdRed", L"VdGreen"}) if (HWND h = FindWindowW(c, nullptr)) PostMessageW(h, WM_CLOSE, 0, 0); ShowWindow(ov, SW_HIDE); fflush(stdout); TerminateProcess(GetCurrentProcess(), 0); return 0;
}
