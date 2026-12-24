// Virtual desktop probe, VM only: it creates a desktop and switches back and forth.
// vdprobe            run everything, print findings
// vdprobe make N     make sure there are at least N desktops, print the current one
// vdprobe go N       switch to desktop N
// vdprobe child R    a window (R = red, G = green) that repaints ten times a second
#include "../src/cards.h"
#include "../src/vdesk.h"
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
#pragma comment(lib, "windowscodecs.lib")

static bool g_red; static int g_tick;
static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER) { ++g_tick; InvalidateRect(h, nullptr, FALSE); return 0; }
    if (m == WM_PAINT) { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); RECT r; GetClientRect(h, &r); const int lo = (g_tick % 10) * 10; HBRUSH b = CreateSolidBrush(g_red ? RGB(200, 0, lo) : RGB(0, 200, lo)); FillRect(d, &r, b); DeleteObject(b); EndPaint(h, &p); return 0; }
    if (m == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(h, m, w, l);
}
static int Child(bool red) {
    g_red = red; WNDCLASSW c{}; c.lpfnWndProc = ChildProc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = red ? L"VdRed" : L"VdGreen"; RegisterClassW(&c);
    const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN); HWND h = CreateWindowW(c.lpszClassName, c.lpszClassName, WS_OVERLAPPEDWINDOW | WS_VISIBLE, W / 4, H / 4, W / 2, H / 2, nullptr, nullptr, c.hInstance, nullptr);
    SetForegroundWindow(h); SetTimer(h, 1, 100, nullptr); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); return 0;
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
    WinCap c; if (!c.Start(g.d.Get(), h, false, 16)) { printf("Start failed\n"); return; } const double s = NowMs(); double first = 0; int distinct = 0; uint32_t last = 0;
    while (NowMs() - s < 2000) { if (c.Update(g.d.Get(), g.c.Get())) { if (!first) first = NowMs() - s; const uint32_t p = g.Pixel(c.tex.Get(), c.tw / 2, c.th / 2); if (p != last) { ++distinct; last = p; } } Sleep(5); }
    printf("%d frames, first after %.0f ms, %d different colours, last %06X (%s), %dx%d\n", c.frames, first, distinct, last, Name(last), c.tw, c.th);
}
int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if (argc > 2 && !wcscmp(argv[1], L"child")) return Child(argv[2][0] == L'R');
    setvbuf(stdout, nullptr, _IONBF, 0); winrt::init_apartment(winrt::apartment_type::multi_threaded); VDesk v; const double t = NowMs(); if (!v.Connect()) { printf("connect failed 0x%08X\n", (unsigned)v.last); return 1; } printf("connected in %.1f ms\n", NowMs() - t);
    DeskList l; if (!v.List(l)) { printf("list failed 0x%08X\n", (unsigned)v.last); return 1; } if (l.d.size() < 2) { Microsoft::WRL::ComPtr<IShellDesktop> d; printf("create desktop 0x%08X\n", (unsigned)v.m->CreateDesktop(&d)); Sleep(500); }
    if (argc > 2 && !wcscmp(argv[1], L"make")) { for (int i = (int)l.d.size(); i < _wtoi(argv[2]); ++i) { Microsoft::WRL::ComPtr<IShellDesktop> d; v.m->CreateDesktop(&d); } v.List(l); printf("%zu desktops, on %d\n", l.d.size(), l.current + 1); return 0; }
    if (argc > 2 && !wcscmp(argv[1], L"go")) { const int i = _wtoi(argv[2]) - 1; return i >= 0 && i < (int)l.d.size() && v.Switch(l.d[i].id) ? 0 : 1; }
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
