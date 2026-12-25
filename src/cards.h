// Everything in the right-hand column and the bottom row that is not the desktop itself:
// textures drawn on the CPU (so creating them never touches the immediate context the
// animation is using) and live window pictures through Windows.Graphics.Capture.
#pragma once
#include "util.h"
#include <d2d1_1.h>
#include <d3d11_4.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <dxgi1_6.h>
#include <memory>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.h>
using Microsoft::WRL::ComPtr;
namespace wgc = winrt::Windows::Graphics::Capture;
namespace wgd = winrt::Windows::Graphics::DirectX;

struct Tex { ComPtr<ID3D11ShaderResourceView> srv; int w = 0, h = 0; };
static const float kLabW = 420, kLabH = 30, kLabText = 28;   // the title of a window in the grid layout, plane px: its icon, then its name from kLabText on

// ---- live picture of one window
struct WinCap {
    HWND hwnd = nullptr; wgc::GraphicsCaptureItem item{nullptr}; wgc::Direct3D11CaptureFramePool pool{nullptr};
    wgc::GraphicsCaptureSession session{nullptr}; wgd::Direct3D11::IDirect3DDevice dev{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{}; DXGI_FORMAT fmt{};
    ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> srv; int tw = 0, th = 0; int frames = 0;

    bool Start(ID3D11Device* d, HWND h, bool hdr, int minIntervalMs) {
        try {
            hwnd = h; ComPtr<IDXGIDevice> dx; d->QueryInterface(IID_PPV_ARGS(&dx));
            winrt::com_ptr<::IInspectable> insp;
            winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dx.Get(), insp.put()));
            dev = insp.as<wgd::Direct3D11::IDirect3DDevice>();
            auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
            winrt::check_hresult(interop->CreateForWindow(h, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(item)));
            size = item.Size(); if (size.Width < 1 || size.Height < 1) return false;
            fmt = hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
            pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(dev, (wgd::DirectXPixelFormat)fmt, 2, size);
            session = pool.CreateCaptureSession(item);
            session.IsCursorCaptureEnabled(false);
            // The yellow frame would be drawn on the real window and so show up in the desktop picture.
            // If it cannot be turned off, do without the live picture.
            session.IsBorderRequired(false);
            using winrt::Windows::Foundation::Metadata::ApiInformation;
            if (ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"MinUpdateInterval"))
                session.MinUpdateInterval(std::chrono::milliseconds(minIntervalMs));
            session.StartCapture(); return true;
        } catch (winrt::hresult_error const& e) { Log(L"window capture failed 0x%08X %ls", (unsigned)e.code(), e.message().c_str()); Stop(); return false; }
    }
    // Render thread. True when there is a new picture.
    bool Update(ID3D11Device* d, ID3D11DeviceContext* c) {
        if (!pool) return false;
        try {
            wgc::Direct3D11CaptureFrame f{nullptr}, n{nullptr};
            while ((n = pool.TryGetNextFrame())) { if (f) f.Close(); f = n; }
            if (!f) return false;
            auto cs = f.ContentSize();
            auto acc = f.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
            ComPtr<ID3D11Texture2D> src; winrt::check_hresult(acc->GetInterface(IID_PPV_ARGS(&src)));
            D3D11_TEXTURE2D_DESC sd; src->GetDesc(&sd);
            const int w = std::min<int>(cs.Width, sd.Width), h = std::min<int>(cs.Height, sd.Height);
            if (w > 0 && h > 0) {
                if (!tex || tw != w || th != h) {
                    tex.Reset(); srv.Reset();
                    const bool f16 = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT;
                    CD3D11_TEXTURE2D_DESC td(f16 ? fmt : DXGI_FORMAT_B8G8R8A8_TYPELESS, w, h, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
                    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                    winrt::check_hresult(d->CreateTexture2D(&td, nullptr, &tex));
                    CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1);
                    winrt::check_hresult(d->CreateShaderResourceView(tex.Get(), &vd, &srv)); tw = w; th = h;
                }
                D3D11_BOX b{0, 0, 0, (UINT)w, (UINT)h, 1};
                c->CopySubresourceRegion(tex.Get(), 0, 0, 0, 0, src.Get(), 0, &b); c->GenerateMips(srv.Get()); frames++;
            }
            f.Close();
            if (cs.Width != size.Width || cs.Height != size.Height) if (cs.Width > 0 && cs.Height > 0) { size = cs; pool.Recreate(dev, (wgd::DirectXPixelFormat)fmt, 2, size); }
            return w > 0 && h > 0;
        } catch (winrt::hresult_error const& e) { Log(L"window frame failed 0x%08X", (unsigned)e.code()); pool = nullptr; return false; }
    }
    void Stop() {
        try { if (session) session.Close(); } catch (...) {}
        try { if (pool) pool.Close(); } catch (...) {}
        session = nullptr; pool = nullptr; item = nullptr; dev = nullptr;
    }
    ~WinCap() { Stop(); }
};

struct Card {
    HWND hwnd = nullptr; std::wstring title; Tex base; std::shared_ptr<WinCap> cap; double capT = 0;   // cap: shared when a window is on every desktop
    RECT rect{}; bool minimized = false, maximized = false;
    float y = 0, w = 0, h = 0;               // plane px, y = centre
    float tx = 0, ty = 0, tw = 0, th = 0;    // picture area inside the card, centre-relative
    Spring in, hover, hot[2]; float delay = 0; bool want = false; Spring fade; bool clickable = true;
    Spring pos; bool placed = false;         // where it is drawn, on its way to y
    bool pin = false, pinned = false;        // pin: a small card in the pinned column. pinned: the window has one, so its ordinary card is not shown
    int desk = -1, z = 0; double missing = 0;   // z: 0 = in front. missing: since when the window is not in the list
    double closeAt = 0; bool stuck = false, capTried = false; Spring dim;   // asked to close; and still there after a while
    // The grid layout: the window itself is the card. glab: icon and title, to go above it; gbody: what to show while there is no
    // picture of it; ga: its width over its height. gx, gy, gw: its place in the grid, screen px from the centre, on its way there.
    // rdy: there is something to show, so it may leave its place on the desktop. gi: its number in the grid.
    // bare: nothing has been drawn for it yet. The grid needs to know at once where the windows are, their names can follow.
    Tex glab, gbody; float ga = 1.6f; Spring gx, gy, gw, rdy; bool gplaced = false, bare = false; int gi = 0;
};
using CardSet = std::vector<std::shared_ptr<Card>>;

// ---- CPU drawing
struct Painter {
    ComPtr<ID2D1Factory> d2d; ComPtr<IDWriteFactory> dw; ComPtr<IWICImagingFactory> wic; ID3D11Device* dev = nullptr;
    bool Init(ID3D11Device* d) {
        dev = d;
        return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, IID_PPV_ARGS(&d2d))) &&
               SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf())) &&
               SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    }
    struct Canvas {
        Painter* p; ComPtr<IWICBitmap> bmp; ComPtr<ID2D1RenderTarget> rt; ComPtr<ID2D1SolidColorBrush> br; float w, h;
        void Col(uint32_t rgb, float a = 1) { br->SetColor(D2D1::ColorF(rgb, a)); }
        void Box(float x, float y, float bw, float bh, float r, uint32_t rgb, float a = 1) { Col(rgb, a); rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + bw, y + bh), r, r), br.Get()); }
        void Grad(float x, float y, float bw, float bh, float r, uint32_t c0, uint32_t c1) {
            D2D1_GRADIENT_STOP s[2] = {{0, D2D1::ColorF(c0)}, {1, D2D1::ColorF(c1)}}; ComPtr<ID2D1GradientStopCollection> sc; rt->CreateGradientStopCollection(s, 2, &sc);
            ComPtr<ID2D1LinearGradientBrush> g; rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({x, y}, {x + bw, y + bh}), sc.Get(), &g);
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + bw, y + bh), r, r), g.Get());
        }
        void Disc(float x, float y, float r, uint32_t rgb, float a = 1) { Col(rgb, a); rt->FillEllipse(D2D1::Ellipse({x, y}, r, r), br.Get()); }
        // align: 0 left, 1 centre, 2 right; vertically centred in the box, one line, ellipsis
        void Text(const std::wstring& s, float x, float y, float bw, float bh, float size, uint32_t rgb, float a = 1, int align = 0, int weight = 400, const wchar_t* font = L"Microsoft YaHei UI") {
            ComPtr<IDWriteTextFormat> f; p->dw->CreateTextFormat(font, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-cn", &f);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            f->SetTextAlignment(align == 0 ? DWRITE_TEXT_ALIGNMENT_LEADING : align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_TRAILING);
            DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER}; ComPtr<IDWriteInlineObject> e; p->dw->CreateEllipsisTrimmingSign(f.Get(), &e); f->SetTrimming(&t, e.Get());
            Col(rgb, a); rt->DrawText(s.c_str(), (UINT)s.size(), f.Get(), D2D1::RectF(x, y, x + bw, y + bh), br.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        void Icon(HICON ic, float x, float y, float s) {
            if (!ic) return; ComPtr<IWICBitmap> b; if (FAILED(p->wic->CreateBitmapFromHICON(ic, &b))) return;
            ComPtr<IWICFormatConverter> c; p->wic->CreateFormatConverter(&c);
            if (FAILED(c->Initialize(b.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return;
            ComPtr<ID2D1Bitmap> d; if (SUCCEEDED(rt->CreateBitmapFromWicBitmap(c.Get(), nullptr, &d))) rt->DrawBitmap(d.Get(), D2D1::RectF(x, y, x + s, y + s), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
    };
    bool Begin(Canvas& c, float w, float h, float ss) {   // drawn in plane px, rasterised at ss times that
        c.p = this; c.w = w; c.h = h; const UINT pw = (UINT)std::ceil(w * ss), ph = (UINT)std::ceil(h * ss);
        if (FAILED(wic->CreateBitmap(pw, ph, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &c.bmp))) return false;
        auto rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * ss, 96 * ss);
        if (FAILED(d2d->CreateWicBitmapRenderTarget(c.bmp.Get(), rp, &c.rt))) return false;
        c.rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); c.rt->CreateSolidColorBrush(D2D1::ColorF(0xffffff), &c.br);
        c.rt->BeginDraw(); c.rt->Clear(D2D1::ColorF(0, 0, 0, 0)); return true;
    }
    Tex End(Canvas& c) {
        Tex t; if (FAILED(c.rt->EndDraw())) return t; UINT w, h; c.bmp->GetSize(&w, &h);
        ComPtr<IWICBitmapLock> l; WICRect r{0, 0, (INT)w, (INT)h}; if (FAILED(c.bmp->Lock(&r, WICBitmapLockRead, &l))) return t;
        UINT st, n; BYTE* src; l->GetStride(&st); l->GetDataPointer(&n, &src);
        std::vector<std::vector<uint8_t>> m; std::vector<D3D11_SUBRESOURCE_DATA> sd; UINT mw = w, mh = h;
        m.emplace_back(size_t(w) * h * 4); for (UINT y = 0; y < h; ++y) memcpy(&m[0][size_t(y) * w * 4], src + size_t(y) * st, w * 4);
        while (mw > 1 || mh > 1) {
            const UINT nw = std::max(1u, mw / 2), nh = std::max(1u, mh / 2); std::vector<uint8_t> o(size_t(nw) * nh * 4); const auto& q = m.back();
            for (UINT y = 0; y < nh; ++y) for (UINT x = 0; x < nw; ++x) {
                const UINT x0 = std::min(x * 2, mw - 1), x1 = std::min(x * 2 + 1, mw - 1), y0 = std::min(y * 2, mh - 1), y1 = std::min(y * 2 + 1, mh - 1);
                for (int k = 0; k < 4; ++k) o[(size_t(y) * nw + x) * 4 + k] = uint8_t((q[(size_t(y0) * mw + x0) * 4 + k] + q[(size_t(y0) * mw + x1) * 4 + k] + q[(size_t(y1) * mw + x0) * 4 + k] + q[(size_t(y1) * mw + x1) * 4 + k] + 2) / 4);
            }
            m.push_back(std::move(o)); mw = nw; mh = nh;
        }
        mw = w; for (auto& v : m) { sd.push_back({v.data(), mw * 4, 0}); mw = std::max(1u, mw / 2); }
        CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, w, h, 1, (UINT)m.size(), D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE);
        ComPtr<ID3D11Texture2D> tx; if (FAILED(dev->CreateTexture2D(&td, sd.data(), &tx))) return t;
        dev->CreateShaderResourceView(tx.Get(), nullptr, &t.srv); t.w = w; t.h = h; return t;
    }
};

// ---- mouse pointer, as the user has set it up (scheme and size)
struct Pointer { ComPtr<ID3D11ShaderResourceView> srv; int w = 0, h = 0, hx = 0, hy = 0; };
inline bool PointerPicture(ID3D11Device* dev, HCURSOR cur, Pointer& out);
inline bool LoadPointer(ID3D11Device* dev, const wchar_t* regName, const wchar_t* idc, UINT dpi, Pointer& out) {
    DWORD base = 32, n = sizeof base; RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, nullptr, &base, &n); const int size = std::clamp(MulDiv((int)base, dpi, 96), 16, 256);
    wchar_t raw[MAX_PATH] = {}, path[MAX_PATH] = {}; n = sizeof raw; HCURSOR own = nullptr; if (!RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", regName, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, raw, &n) && raw[0] && ExpandEnvironmentStringsW(raw, path, MAX_PATH)) own = (HCURSOR)LoadImageW(nullptr, path, IMAGE_CURSOR, size, size, LR_LOADFROMFILE);
    const bool ok = PointerPicture(dev, own ? own : LoadCursorW(nullptr, idc), out); if (own) DestroyCursor(own); return ok;
}
inline bool PointerPicture(ID3D11Device* dev, HCURSOR cur, Pointer& out) {
    ICONINFO ii{}; if (!cur || !GetIconInfo(cur, &ii)) return false; BITMAP bm{}; GetObjectW(ii.hbmColor ? ii.hbmColor : ii.hbmMask, sizeof bm, &bm); const int w = bm.bmWidth, h = ii.hbmColor ? bm.bmHeight : bm.bmHeight / 2; if (ii.hbmColor) DeleteObject(ii.hbmColor); DeleteObject(ii.hbmMask);
    // Drawn on black and on white: the difference is the transparency, whatever kind of cursor it is.
    BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; std::vector<uint8_t> px[2]; HDC dc = CreateCompatibleDC(nullptr);
    for (int k = 0; k < 2; ++k) { void* bits = nullptr; HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); if (!b) continue; HGDIOBJ o = SelectObject(dc, b); memset(bits, k ? 255 : 0, size_t(w) * h * 4); DrawIconEx(dc, 0, 0, cur, w, h, 0, nullptr, DI_NORMAL); GdiFlush(); px[k].assign((uint8_t*)bits, (uint8_t*)bits + size_t(w) * h * 4); SelectObject(dc, o); DeleteObject(b); }
    DeleteDC(dc); if (px[0].empty() || px[1].empty()) return false; bool any = false;
    for (size_t i = 0; i < px[0].size(); i += 4) { const int a = std::clamp(255 - (px[1][i + 1] - px[0][i + 1]), 0, 255); for (int c = 0; c < 3; ++c) px[0][i + c] = a ? (uint8_t)std::min(255, px[0][i + c] * 255 / a) : 0; px[0][i + 3] = (uint8_t)a; any |= a > 0; }
    CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE); D3D11_SUBRESOURCE_DATA sd{px[0].data(), (UINT)w * 4, 0}; ComPtr<ID3D11Texture2D> t; if (!any || FAILED(dev->CreateTexture2D(&td, &sd, &t)) || FAILED(dev->CreateShaderResourceView(t.Get(), nullptr, &out.srv))) return false;
    out.w = w; out.h = h; out.hx = ii.xHotspot; out.hy = ii.yHotspot; return true;
}

// ---- window list, in Alt+Tab terms
struct WinInfo { HWND h; std::wstring title; bool minimized, maximized; RECT r; int desk; };   // desk: -1 = on all of them
// deskOf gives the desktop of a window (-1 unknown). Windows on other desktops are cloaked by the shell.
template <class F> std::vector<WinInfo> ListWindows(int current, F deskOf) {
    std::vector<WinInfo> v; const DWORD me = GetCurrentProcessId();
    for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) {
        if (!IsWindowVisible(h)) continue; DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == me) continue;
        const LONG ex = GetWindowLongW(h, GWL_EXSTYLE); if ((ex & WS_EX_TOOLWINDOW) || ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW))) continue;
        if (GetWindow(h, GW_OWNER) && !(ex & WS_EX_APPWINDOW)) continue;
        DWORD cl = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cl, sizeof cl); if (cl && cl != DWM_CLOAKED_SHELL) continue; const int desk = deskOf(h); if (cl && (desk < 0 || desk == current)) continue;
        wchar_t c[64] = {}, t[256] = {}; GetClassNameW(h, c, 64); if (!wcscmp(c, L"Progman") || !wcscmp(c, L"WorkerW")) continue;
        GetWindowTextW(h, t, 256); if (!t[0]) continue;
        RECT r{}; if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
        const bool mn = IsIconic(h) != 0; if (!mn && (r.right - r.left < 40 || r.bottom - r.top < 40)) continue;
        v.push_back({h, t, mn, IsZoomed(h) != 0, r, desk});
    }
    return v;
}
inline HICON WindowIcon(HWND h, bool& owned) {
    owned = false; DWORD_PTR r = 0;
    for (WPARAM k : {ICON_BIG, ICON_SMALL2, ICON_SMALL}) if (SendMessageTimeoutW(h, WM_GETICON, k, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 25, &r) && r) return (HICON)r;
    if ((r = GetClassLongPtrW(h, GCLP_HICON))) return (HICON)r; if ((r = GetClassLongPtrW(h, GCLP_HICONSM))) return (HICON)r;
    DWORD pid; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return nullptr;
    wchar_t path[MAX_PATH]; DWORD n = MAX_PATH; SHFILEINFOW si{};
    if (QueryFullProcessImageNameW(p, 0, path, &n)) SHGetFileInfoW(path, 0, &si, sizeof si, SHGFI_ICON | SHGFI_LARGEICON);
    CloseHandle(p); owned = si.hIcon != nullptr; return si.hIcon;
}
