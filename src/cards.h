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
#include <map>
#include <memory>
#include <propsys.h>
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
static const int kStoreIcon = 48;   // px
static const float kLabW = 420, kLabH = 30, kLabText = 28;   // the title of a window in the grid layout, plane px: its icon, then its name from kLabText on

#include "capture.h"   // WinCap: the live picture of one window

struct MoveJob;   // desks.h
// One that is on its way by the mouse, or the cards of one stack: drag.h.
struct Carry {   // of one card, or of the cards of one stack
    enum At { With, Land, Back, Fade } at = With;   // with the mouse; on its way to a desktop, or there; on its way back; its window has gone
    Spring k, lift, s, land, lx, lq, out;           // k: 1 with the mouse, 0 in its place. lift: how far it has turned to face the screen. s: its size. land: 1 on the desktop. lx, lq: where that is in the row, and how large the screen is there. out: 1 not to be seen any more
    POINT m{}; float w = 1, h = 1;                  // where the mouse has it, px of the screen; its size in its place
    std::wstring level;                             // the second level of the grid it was taken from
    std::shared_ptr<MoveJob> job; bool sent = false, told = false; double t = 0, there = 0;   // t: since when it is on its way there or back; there: when it had landed
    size_t f0 = 0;                                  // the first frame of the drag, for the log
};

struct Card {
    HWND hwnd = nullptr; std::wstring title; Tex base; std::shared_ptr<WinCap> cap, next; double capT = 0;   // cap: shared when a window is on every desktop. next: one with a picture of another size, which takes its place once it has one
    RECT rect{}; bool minimized = false, maximized = false;
    float y = 0, w = 0, h = 0;               // plane px, y = centre
    float tx = 0, ty = 0, tw = 0, th = 0;    // picture area inside the card, centre-relative
    Spring in, hover, hot[2]; float delay = 0; bool want = false; Spring fade; bool clickable = true;
    Spring pos; bool placed = false;         // where it is drawn, on its way to y
    Tex tlab; float tlx = 0, tlw = 0, tlh = 0;   // the title, apart from the card: how far from its left edge, and how large
    bool pin = false, pinned = false;        // pin: a small card in the pinned column. pinned: the window has one, so its ordinary card is not shown
    int desk = -1, z = 0; double missing = 0;   // z: 0 = in front. missing: since when the window is not in the list
    double closeAt = 0; bool stuck = false, capTried = false; Spring dim;   // asked to close; and still there after a while
    // The grid layout: the window itself is the card. glab: icon and title, to go above it; gbody: what to show while there is no
    // picture of it; ga: its width over its height. gx, gy, gw: its place in the grid, screen px from the centre, on its way there.
    // rdy: there is something to show, so it may leave its place on the desktop. gi: its number in the grid.
    // bare: nothing has been drawn for it yet. The grid needs to know at once where the windows are, their names can follow.
    Tex glab, gbody; float ga = 1.6f; Spring gx, gy, gw, rdy; bool gplaced = false, bare = false; int gi = 0;
    // Windows of one program lie on one another as a stack. app: which program. gn: how many windows the stack has, 1 = none.
    // si: its place in it, 0 in front; gs: the same in the grid, where the chosen one comes to the front (top: how much it is
    // there). stk: 1 = in the stack, 0 = spread out. ox: how far it is moved sideways in the column; vis: how much of it is to
    // be seen there beside the card before it. up: on the second level of the grid; high: drawn above the blur, until that has gone.
    std::wstring app; int gn = 1, si = 0, gs = 0; Spring ox, stk, top; float vis = 0, ghm = 1e9f;   // ghm: under the first one of a stack in the grid, half as high at the most
     bool oplaced = false, up = false, high = false;
    // On its way by the mouse (drag.h). rx, ry: where its centre is from the point it was taken at, at full size, on the plane it lies
    // on. loose: taken out of a stack, which goes on without it; its place is there until it is let go of.
    std::shared_ptr<Carry> carry; float rx = 0, ry = 0; bool loose = false;
    int num = 0;                             // a pinned window: its key, 1 to 10 (10 is the 0), or 0
    // What a card made anew, for another title or picture, takes over from the one it replaces.
    void Follow(const Card& o) { ox = o.ox; stk = o.stk; top = o.top; vis = o.vis; ghm = o.ghm; oplaced = o.oplaced; up = o.up; high = o.high; gn = o.gn; si = o.si; gs = o.gs; num = o.num; carry = o.carry; rx = o.rx; ry = o.ry; loose = o.loose; hit = o.hit; sought = o.sought; }
    // The search: hit is 0 for a window that does not have what was typed, above 0 how well it fits, and -1 while nothing is looked for.
    // keyLow, keyIni: its title made ready for that, once. sought: it has been left out before, so it fades in when it is back.
    int hit = -1; std::wstring keyLow, keyIni; bool sought = false;
};
using CardSet = std::vector<std::shared_ptr<Card>>;

// ---- CPU drawing
struct Painter {
    ComPtr<ID2D1Factory> d2d; ComPtr<IDWriteFactory> dw; ComPtr<IWICImagingFactory> wic; ID3D11Device* dev = nullptr; std::map<std::wstring, ComPtr<IWICBitmap>> store;   // store: icons of store apps (StoreIcon)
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
        float Measure(const std::wstring& s, float size, int weight = 400, const wchar_t* font = L"Microsoft YaHei UI") {   // how wide it comes out, same settings as Text
            ComPtr<IDWriteTextFormat> f; if (FAILED(p->dw->CreateTextFormat(font, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-cn", &f))) return 0;
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); ComPtr<IDWriteTextLayout> l;
            if (FAILED(p->dw->CreateTextLayout(s.c_str(), (UINT)s.size(), f.Get(), 1e5f, size * 2, &l))) return 0;
            DWRITE_TEXT_METRICS m{}; return l && SUCCEEDED(l->GetMetrics(&m)) ? m.widthIncludingTrailingWhitespace : 0;
        }
        void Icon(IWICBitmap* b, float x, float y, float s) {
            if (!b) return; ComPtr<IWICFormatConverter> c; p->wic->CreateFormatConverter(&c);
            if (FAILED(c->Initialize(b, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return;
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
// Windows does not scale the pointer evenly but in steps: at 125% it is as large as at 100%, at 175% as at 150% (issue #29).
inline int PointerSize(UINT dpi) { DWORD base = 32, n = sizeof base; RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, nullptr, &base, &n); return std::clamp(MulDiv((int)base, GetSystemMetricsForDpi(SM_CXCURSOR, dpi), 32), 16, 256); }
inline std::wstring PointerFile(const wchar_t* regName) { wchar_t raw[MAX_PATH] = {}, path[MAX_PATH] = {}; DWORD n = sizeof raw; return !RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", regName, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, raw, &n) && raw[0] && ExpandEnvironmentStringsW(raw, path, MAX_PATH) ? path : L""; }
inline bool LoadPointer(ID3D11Device* dev, const std::wstring& file, const wchar_t* idc, int size, Pointer& out) {
    HCURSOR own = file.empty() ? nullptr : (HCURSOR)LoadImageW(nullptr, file.c_str(), IMAGE_CURSOR, size, size, LR_LOADFROMFILE);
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
struct WinInfo { HWND h; std::wstring title; bool minimized, maximized; RECT r; int desk; std::wstring app; bool here = true; };   // here: on the monitor the view is on (worker.h). desk: -1 = on all of them. app: filled in by who needs it (AppOf)
// deskOf gives the desktop of a window (-1 unknown). Windows on other desktops are cloaked by the shell.
// While a program does not answer, Windows hides its window and shows one of its own in that place, of the class "Ghost". That one is
// of dwm.exe, which draws the whole desktop. This gives the program's own window for it, or nullptr. Not documented, but
// there since Windows Vista. The other way round: whether this window has such a stand-in. It still counts as visible, but is not to be seen.
inline HWND OwnWindow(HWND h) {
    wchar_t c[16] = {}; if (!GetClassNameW(h, c, 16) || wcscmp(c, L"Ghost")) return h;
    static const auto real = (HWND(WINAPI*)(HWND))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "HungWindowFromGhostWindow"); const HWND r = real ? real(h) : nullptr; return r && r != h && IsWindow(r) ? r : nullptr;
}
inline bool HasGhost(HWND h) {
    static const auto ghost = (HWND(WINAPI*)(HWND))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GhostWindowFromHungWindow"); if (!ghost || !IsHungAppWindow(h)) return false; const HWND g = ghost(h); return g && g != h && IsWindowVisible(g);
}
// The window of a store app is a frame of ApplicationFrameHost.exe, with the app's own window, a CoreWindow, in it. While the frame is minimized or
// on another desktop, and while the app is suspended, the one inside is a window of its own, cloaked, not minimized and in the top left corner. It is never one to list.
template <class F> std::vector<WinInfo> ListWindows(int current, F deskOf) {
    std::vector<WinInfo> v; const DWORD me = GetCurrentProcessId();
    for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) {
        if (!IsWindowVisible(h)) continue; DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == me) continue;
        const LONG ex = GetWindowLongW(h, GWL_EXSTYLE); if ((ex & WS_EX_TOOLWINDOW) || ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW))) continue;
        if (GetWindow(h, GW_OWNER) && !(ex & WS_EX_APPWINDOW)) continue;
        DWORD cl = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cl, sizeof cl); if (cl && cl != DWM_CLOAKED_SHELL) continue; const int desk = deskOf(h); if (cl && (desk < 0 || desk == current)) continue;
        wchar_t c[64] = {}, t[256] = {}; GetClassNameW(h, c, 64); if (!wcscmp(c, L"Progman") || !wcscmp(c, L"WorkerW") || !wcscmp(c, L"Windows.UI.Core.CoreWindow") || HasGhost(h)) continue;
        GetWindowTextW(h, t, 256); if (!t[0]) continue;
        RECT r{}; if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
        const bool mn = IsIconic(h) != 0; if (!mn && (r.right - r.left < 40 || r.bottom - r.top < 40)) continue;
        v.push_back({h, t, mn, IsZoomed(h) != 0, r, desk});
    }
    return v;
}
// The program a window belongs to, as the taskbar sees it: the ID the window carries (web apps and store apps have one, though
// their windows are made by a browser or by one process of the system), or the file of its process.
inline std::wstring AppId(HWND h) {
    static const PROPERTYKEY id = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5}; ComPtr<IPropertyStore> ps; PROPVARIANT v; PropVariantInit(&v); std::wstring s;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(&ps))) && SUCCEEDED(ps->GetValue(id, &v)) && v.vt == VT_LPWSTR && v.pwszVal) s = v.pwszVal; PropVariantClear(&v); return s;
}
inline std::wstring AppOf(HWND h, DWORD pid) {
    if (const HWND own = OwnWindow(h); own && own != h) { h = own; GetWindowThreadProcessId(h, &pid); }   // or all programs that do not answer would be one
    std::wstring s = AppId(h); if (!s.empty()) s = L"id:" + s;
    if (s.empty()) if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { wchar_t b[1024]; DWORD n = 1024; if (QueryFullProcessImageNameW(p, 0, b, &n)) s = b; CloseHandle(p); }
    if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size()); const wchar_t host[] = L"\\applicationframehost.exe"; const size_t n = ARRAYSIZE(host) - 1;
    if (s.empty()) return L"pid:" + std::to_wstring(pid); if (s.size() > n && !s.compare(s.size() - n, n, host)) return L"wnd:" + std::to_wstring((size_t)h); return s;   // the frame of store apps, and it does not say which: by itself
}
// The icon the system has for a store app. Its window is one of ApplicationFrameHost.exe: it has no icon of its own, and that of the
// file is the one Windows has for programs without any. Reading it takes 15 to 65 ms, so it is kept, and an ID without one too.
inline ComPtr<IWICBitmap> StoreIcon(Painter& p, const std::wstring& id) {
    if (const auto i = p.store.find(id); i != p.store.end()) return i->second; auto& out = p.store[id]; ComPtr<IShellItemImageFactory> f; HBITMAP hb = nullptr;
    if (FAILED(SHCreateItemInKnownFolder(FOLDERID_AppsFolder, KF_FLAG_DONT_VERIFY, id.c_str(), IID_PPV_ARGS(&f))) || FAILED(f->GetImage({kStoreIcon, kStoreIcon}, SIIGBF_ICONONLY, &hb))) return out;
    BITMAP m{}; if (GetObjectW(hb, sizeof m, &m) && m.bmBitsPixel == 32 && m.bmBits) {   // its colours are as they are or already times its alpha: that is not said, but one brighter than its alpha gives it away
        bool plain = false; const BYTE* b = (const BYTE*)m.bmBits; for (LONG y = 0; y < m.bmHeight && !plain; ++y) for (LONG x = 0; x < m.bmWidth; ++x) { const BYTE* q = b + size_t(y) * m.bmWidthBytes + size_t(x) * 4; if (std::max({q[0], q[1], q[2]}) > q[3]) { plain = true; break; } }
        p.wic->CreateBitmapFromHBITMAP(hb, nullptr, plain ? WICBitmapUseAlpha : WICBitmapUsePremultipliedAlpha, &out);
    }
    DeleteObject(hb); return out;
}
inline ComPtr<IWICBitmap> WindowIcon(Painter& p, HWND h) {
    DWORD_PTR r = 0; ComPtr<IWICBitmap> b; auto has = [&] { return r && SUCCEEDED(p.wic->CreateBitmapFromHICON((HICON)r, &b)); };
    for (WPARAM k : {ICON_BIG, ICON_SMALL2, ICON_SMALL}) if (SendMessageTimeoutW(h, WM_GETICON, k, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 25, &r) && has()) return b;
    for (int k : {GCLP_HICON, GCLP_HICONSM}) { r = GetClassLongPtrW(h, k); if (has()) return b; }
    if (const std::wstring id = AppId(h); !id.empty()) if (auto s = StoreIcon(p, id)) return s;
    DWORD pid; GetWindowThreadProcessId(h, &pid); HANDLE o = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!o) return b;
    wchar_t path[MAX_PATH]; DWORD n = MAX_PATH; SHFILEINFOW si{}; if (QueryFullProcessImageNameW(o, 0, path, &n)) SHGetFileInfoW(path, 0, &si, sizeof si, SHGFI_ICON | SHGFI_LARGEICON);
    CloseHandle(o); r = (DWORD_PTR)si.hIcon; has(); if (si.hIcon) DestroyIcon(si.hIcon); return b;
}
