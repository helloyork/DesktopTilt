// The monitors of this PC: what the overview has to know of each, and ways to rearrange them for a test. Changes hold until the next sign-in.
// monprobe list                every monitor: adapter, place, rotation, scaling, color; whether it can be captured, how large the
//                              picture is, and how long each step takes
// monprobe rotate <dev> <0..3> turns a display (for this session only), monprobe place <dev> <x> <y> moves one,
// monprobe mode <dev> <w> <h> <hz> changes its mode, monprobe reset puts back what the registry has
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <shellscalingapi.h>
#include <wrl/client.h>
#include <cstdio>
#include <string>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shcore.lib")
using Microsoft::WRL::ComPtr;
static double Now() { static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / f.QuadPart; }
static ComPtr<ID3D11Device> Device(IDXGIAdapter1* a, double& ms) { ComPtr<ID3D11Device> d; const double t = Now(); D3D11CreateDevice(a, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, nullptr); ms = Now() - t; return d; }
static int List() {
    for (int i = 0; i < 3; ++i) { const double t = Now(); ComPtr<IDXGIFactory1> f; CreateDXGIFactory1(IID_PPV_ARGS(&f)); ComPtr<IDXGIAdapter1> a; int n = 0; for (UINT k = 0; f->EnumAdapters1(k, &a) == S_OK; ++k) { ComPtr<IDXGIOutput> o; for (UINT j = 0; a->EnumOutputs(j, &o) == S_OK; ++j) { ComPtr<IDXGIOutput6> o6; DXGI_OUTPUT_DESC1 d; if (SUCCEEDED(o.As(&o6))) o6->GetDesc1(&d); ++n; } } printf("looking for the outputs: %.2f ms, %d of them\n", Now() - t, n); }
    ComPtr<IDXGIFactory1> f; CreateDXGIFactory1(IID_PPV_ARGS(&f)); ComPtr<IDXGIAdapter1> a, other;
    for (UINT k = 0; f->EnumAdapters1(k, &a) == S_OK; ++k) {
        DXGI_ADAPTER_DESC1 ad; a->GetDesc1(&ad); double ms; auto dev = Device(a.Get(), ms); printf("adapter %u: %ls, LUID %08lX:%08lX, flags %u, device %.1f ms %s\n", k, ad.Description, ad.AdapterLuid.HighPart, ad.AdapterLuid.LowPart, ad.Flags, ms, dev ? "" : "FAILED"); ComPtr<IDXGIOutput> o;
        for (UINT j = 0; a->EnumOutputs(j, &o) == S_OK; ++j) {
            ComPtr<IDXGIOutput6> o6; o.As(&o6); DXGI_OUTPUT_DESC1 d; o6->GetDesc1(&d); const RECT& r = d.DesktopCoordinates; MONITORINFO mi{sizeof mi}; GetMonitorInfoW(d.Monitor, &mi); UINT dx = 0, dy = 0; GetDpiForMonitor(d.Monitor, MDT_EFFECTIVE_DPI, &dx, &dy);
            printf("  %ls%s: (%ld,%ld)-(%ld,%ld), rotation %d, dpi %u, color space %d, %u bits, work (%ld,%ld)-(%ld,%ld)\n", d.DeviceName, mi.dwFlags & MONITORINFOF_PRIMARY ? " primary" : "", r.left, r.top, r.right, r.bottom, d.Rotation, dx, d.ColorSpace, d.BitsPerColor, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom);
            ComPtr<IDXGIOutput5> o5; o.As(&o5); if (!dev || !o5) continue; const DXGI_FORMAT fm[] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM}; ComPtr<IDXGIOutputDuplication> dup;
            const double t = Now(); HRESULT hr = o5->DuplicateOutput1(dev.Get(), 0, 2, fm, &dup); const double td = Now() - t; if (FAILED(hr)) { printf("    capture: 0x%08lX\n", hr); continue; } DXGI_OUTDUPL_DESC dd; dup->GetDesc(&dd);
            printf("    capture: made in %.1f ms, mode %ux%u at %.2f Hz, rotation %d, format %d\n", td, dd.ModeDesc.Width, dd.ModeDesc.Height, dd.ModeDesc.RefreshRate.Denominator ? (double)dd.ModeDesc.RefreshRate.Numerator / dd.ModeDesc.RefreshRate.Denominator : 0, dd.Rotation, dd.ModeDesc.Format);
            for (int i = 0; i < 20; ++i) { DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> rs; if (dup->AcquireNextFrame(100, &fi, &rs) != S_OK) continue; if (fi.LastPresentTime.QuadPart) { ComPtr<ID3D11Texture2D> tx; rs.As(&tx); D3D11_TEXTURE2D_DESC td2; tx->GetDesc(&td2); printf("    picture: %ux%u format %d after %.1f ms\n", td2.Width, td2.Height, td2.Format, Now() - t); i = 99; } dup->ReleaseFrame(); }
            dup.Reset(); ComPtr<IDXGIAdapter1> b; for (UINT q = 0; f->EnumAdapters1(q, &b) == S_OK; ++q) if (q != k) { double m2; auto wrong = Device(b.Get(), m2); if (!wrong) continue; ComPtr<IDXGIOutputDuplication> w; hr = o5->DuplicateOutput1(wrong.Get(), 0, 2, fm, &w); printf("    with a device on adapter %u: 0x%08lX\n", q, hr); }
        }
    }
    POINT p; GetCursorPos(&p); printf("pointer %ld,%ld; virtual screen %d,%d %dx%d\n", p.x, p.y, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)); return 0;
}
int wmain(int n, wchar_t** v) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); const std::wstring c = n > 1 ? v[1] : L"list"; if (c == L"list") return List();
    if (c == L"reset") { printf("reset: %ld\n", ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr)); return 0; }
    DEVMODEW m{}; m.dmSize = sizeof m; if (n < 4 || !EnumDisplaySettingsW(v[2], ENUM_CURRENT_SETTINGS, &m)) { printf("no such display\n"); return 1; }
    if (c == L"rotate") { const DWORD to = _wtoi(v[3]); if ((to ^ m.dmDisplayOrientation) & 1) std::swap(m.dmPelsWidth, m.dmPelsHeight); m.dmDisplayOrientation = to; m.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT; }
    else if (c == L"place") { m.dmPosition.x = _wtoi(v[3]); m.dmPosition.y = _wtoi(v[4]); m.dmFields = DM_POSITION; }
    else if (c == L"mode") { m.dmPelsWidth = _wtoi(v[3]); m.dmPelsHeight = _wtoi(v[4]); m.dmDisplayFrequency = _wtoi(v[5]); m.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY; }
    printf("%ls %ls: %ld\n", c.c_str(), v[2], ChangeDisplaySettingsExW(v[2], &m, nullptr, 0, nullptr)); return 0;
}
