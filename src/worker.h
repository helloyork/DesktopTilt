// Worker thread: draws the placeholder widgets once, and on every open lists the windows of all
// desktops, draws their cards, loads the wallpapers and starts the window captures. Units are
// pixels at 1440p; S scales them.
#pragma once
#include <shobjidl_core.h>
static std::atomic<bool> g_workReady{false};
static const float kCardW = 440;

static void LayoutSet(CardSet& v, float S, float colH, float gap) {   // cards carry their height already
    float total = -gap; for (auto& c : v) total += c->h / S + gap; float y = total > colH ? -colH / 2 : -total / 2;
    for (auto& c : v) { const float h = c->h / S; c->y = (y + h / 2) * S; y += h + gap; }
}
struct CardPainter {
    Painter& p; float S, W; float ss() const { return S * 1.5f; }
    using C = Painter::Canvas;
    template <class F> std::shared_ptr<Card> Make(float h, F draw) {
        auto c = std::make_shared<Card>(); C k; if (!p.Begin(k, W, h, ss())) return c; k.rt->Clear(D2D1::ColorF(0x1f2126)); draw(k); c->base = p.End(k); c->w = W * S; c->h = h * S; return c;
    }
    void Header(C& k, const std::wstring& title, HICON ic) {
        if (ic) k.Icon(ic, 14, 11, 22); else k.Box(14, 11, 22, 22, 6, 0x5b6170);
        k.Text(title, 46, 0, W - 62, 44, 15.5f, 0xf2f3f5, .95f);
    }
    std::shared_ptr<Card> Window(const WinInfo& w, float h) {
        bool own; HICON ic = WindowIcon(w.h, own);
        auto c = Make(h, [&](C& k) { Header(k, w.title, ic); k.Box(10, 46, W - 20, h - 56, 9, 0x16171b); k.Icon(ic, W / 2 - 24, 46 + (h - 56) / 2 - (w.minimized ? 36 : 24), 48); if (w.minimized) k.Text(L"已最小化", 10, 46 + (h - 56) / 2 + 18, W - 20, 26, 13, 0xffffff, .5f, 1); });
        if (own) DestroyIcon(ic); c->hwnd = w.h; c->title = w.title; c->rect = w.r; c->minimized = w.minimized; c->maximized = w.maximized; c->tx = 0; c->ty = (46 + (h - 56) / 2 - h / 2) * S; c->tw = (W - 20) * S; c->th = (h - 56) * S; return c;
    }
    Tex Label(const std::wstring& s, float w) { C k; if (!p.Begin(k, w, 30, ss())) return {}; k.Text(s, 0, 0, w, 30, 15, 0xffffff, 1, 1); return p.End(k); }
    std::shared_ptr<Card> Clock() { return Make(210, [&](C& k) { k.Text(L"10:24", 28, 32, 300, 96, 84, 0xffffff, .97f, 0, 300); k.Text(L"12 月 23 日 · 星期三", 32, 138, 300, 32, 18, 0xffffff, .62f); k.Text(L"占位", W - 70, 14, 50, 24, 12, 0xffffff, .38f, 2); }); }
    std::shared_ptr<Card> Playing() { return Make(250, [&](C& k) {
        k.Grad(24, 28, 118, 118, 14, 0x5a7bd8, 0x9a5fc7); k.Disc(83, 87, 26, 0xffffff, .22f); k.Text(L"歌曲名（占位）", 162, 40, 250, 34, 21, 0xffffff, .95f, 0, 600); k.Text(L"歌手 · 专辑", 162, 78, 250, 28, 16, 0xffffff, .55f);
        k.Box(24, 172, W - 48, 5, 2.5f, 0xffffff, .16f); k.Box(24, 172, 150, 5, 2.5f, 0xffffff, .85f); k.Disc(174, 174.5f, 7, 0xffffff);
        k.Box(W / 2 - 8, 202, 5, 22, 2, 0xffffff, .92f); k.Box(W / 2 + 4, 202, 5, 22, 2, 0xffffff, .92f); for (int s : {-1, 1}) { k.Disc(W / 2 + s * 66.f, 213, 5, 0xffffff, .6f); k.Disc(W / 2 + s * 82.f, 213, 5, 0xffffff, .6f); }
        k.Text(L"占位", W - 70, 14, 50, 24, 12, 0xffffff, .38f, 2); }); }
    std::shared_ptr<Card> Volume() { return Make(330, [&](C& k) {
        k.Text(L"音量", 28, 16, 200, 40, 19, 0xffffff, .95f, 0, 600); k.Text(L"占位", W - 70, 14, 50, 24, 12, 0xffffff, .38f, 2); const wchar_t* n[] = {L"主音量", L"浏览器", L"音乐", L"游戏"}; const float v[] = {.62f, .8f, .45f, .3f}; const uint32_t a[] = {0x4f9dff, 0x46c98b, 0xe07ab0, 0xf0a94a};
        for (int i = 0; i < 4; ++i) { const float y = 70 + i * 62.f; k.Text(n[i], 28, y, 200, 24, 15, 0xffffff, .75f); k.Text(std::to_wstring((int)(v[i] * 100)), W - 90, y, 62, 24, 15, 0xffffff, .55f, 2); k.Box(28, y + 32, W - 56, 8, 4, 0xffffff, .13f); k.Box(28, y + 32, (W - 56) * v[i], 8, 4, a[i]); k.Disc(28 + (W - 56) * v[i], y + 36, 9, 0xffffff); } }); }
};
// Wallpapers at screen size, as Windows would place them. Kept until the file changes.
struct Wallpapers {
    Painter& p; int W, H; ComPtr<IDesktopWallpaper> dw; struct Entry { FILETIME t{}; Tex tex; }; std::map<std::wstring, Entry> all;
    Wallpapers(Painter& p, int W, int H) : p(p), W(W), H(H) { CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw)); }
    Tex Get(std::wstring path) {   // empty: the common one
        COLORREF bg = GetSysColor(COLOR_DESKTOP); DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL;
        if (dw) { LPWSTR s = nullptr; if (path.empty() && SUCCEEDED(dw->GetWallpaper(nullptr, &s)) && s) { path = s; CoTaskMemFree(s); } dw->GetBackgroundColor(&bg); dw->GetPosition(&pos); }
        if (path.empty()) { wchar_t b[MAX_PATH] = {}; SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, b, 0); path = b; }
        WIN32_FILE_ATTRIBUTE_DATA d{}; if (!path.empty()) GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d);
        const std::wstring key = path + L'|' + std::to_wstring(bg) + L'|' + std::to_wstring(pos); auto i = all.find(key); if (i != all.end() && !CompareFileTime(&i->second.t, &d.ftLastWriteTime)) return i->second.tex;
        if (all.size() > 16) all.clear(); Entry e; e.t = d.ftLastWriteTime; e.tex = Load(path, bg, pos); all[key] = e; return e.tex;
    }
    Tex Load(const std::wstring& path, COLORREF bg, DESKTOP_WALLPAPER_POSITION pos) {
        Painter::Canvas k; if (!p.Begin(k, (float)W, (float)H, 1)) return {}; k.rt->Clear(D2D1::ColorF(GetRValue(bg) / 255.f, GetGValue(bg) / 255.f, GetBValue(bg) / 255.f));
        ComPtr<IWICBitmapDecoder> de; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICBitmapScaler> sc; ComPtr<IWICFormatConverter> cv; ComPtr<ID2D1Bitmap> bm; UINT w = 0, h = 0;
        if (!path.empty() && SUCCEEDED(p.wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &de)) && SUCCEEDED(de->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&w, &h)) && w && h) {
            const float fx = (float)W / w, fy = (float)H / h; float sx = std::max(fx, fy), sy = sx; if (pos == DWPOS_FIT) sx = sy = std::min(fx, fy); else if (pos == DWPOS_STRETCH) { sx = fx; sy = fy; } else if (pos == DWPOS_CENTER) sx = sy = 1;   // tile and span: like fill
            const UINT dw2 = std::max(1u, (UINT)std::lround(w * sx)), dh = std::max(1u, (UINT)std::lround(h * sy)); p.wic->CreateBitmapScaler(&sc); p.wic->CreateFormatConverter(&cv);
            if (SUCCEEDED(sc->Initialize(fr.Get(), dw2, dh, WICBitmapInterpolationModeFant)) && SUCCEEDED(cv->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(k.rt->CreateBitmapFromWicBitmap(cv.Get(), nullptr, &bm))) {
                const float x = std::floor((W - (float)dw2) / 2), y = std::floor((H - (float)dh) / 2); k.rt->DrawBitmap(bm.Get(), D2D1::RectF(x, y, x + dw2, y + dh), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); }
        }
        return p.End(k);
    }
};
static void WorkerMain() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Painter p; if (!p.Init(g_r.dev.Get())) { Log(L"painter init failed"); return; } const int H = GetSystemMetrics(SM_CYSCREEN); const float S = H / 1440.f; CardPainter cp{p, S, g_r.t.colW}; const float gap = g_r.t.colGap;
    Wallpapers wp(p, GetSystemMetrics(SM_CXSCREEN), H); wp.Get(L""); ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm));
    { CardSet b = {cp.Clock(), cp.Playing(), cp.Volume()}; LayoutSet(b, S, g_r.t.colH, gap); std::lock_guard<std::mutex> k(g_r.setM); g_r.sets[kSetB] = b; g_r.setReady[kSetB] = true; }
    g_workReady = true; int seen = 0;
    for (;;) {
        { std::unique_lock<std::mutex> l(g_workM); g_workCv.wait(l, [&] { return g_quit || g_workGen != seen; }); if (g_quit) return; seen = g_workGen; } if (!g_visible && !g_r.open) continue;
        auto stale = [&] { std::lock_guard<std::mutex> l(g_workM); return g_quit || g_workGen != seen; };
        DeskList dl; int gen; { std::lock_guard<std::mutex> l(g_desks.m); dl = g_desks.list; gen = g_desks.listGen; } const int n = (int)dl.d.size(); if (!n) continue;
        const auto ws = ListWindows(dl.current, [&](HWND h) { GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (int i = 0; i < n; ++i) if (dl.d[i].id == id) return i; return -1; });
        std::map<HWND, std::vector<std::shared_ptr<Card>>> todo; std::vector<HWND> order; bool dropped = false;
        for (int k = 0; k < n && !dropped; ++k) {   // the current desktop first, its cards are on show
            const int q = k == 0 ? dl.current : k <= dl.current ? k - 1 : k; std::vector<const WinInfo*> mine; for (auto& w : ws) if ((w.desk == q || w.desk < 0) && mine.size() < 24) mine.push_back(&w);
            const float m = std::max(1.f, (float)mine.size()), h = std::clamp((g_r.t.colH - (m - 1) * gap) / m, 200.f, 262.f); CardSet v; for (auto* w : mine) { v.push_back(cp.Window(*w, h)); if (!w->minimized) { if (todo[w->h].empty()) order.push_back(w->h); todo[w->h].push_back(v.back()); } } LayoutSet(v, S, g_r.t.colH, gap);
            const Tex lab = cp.Label(dl.d[q].name.empty() ? L"桌面 " + std::to_wstring(q + 1) : dl.d[q].name, g_r.t.TileW(n)), wall = wp.Get(dl.d[q].wallpaper); if ((dropped = stale())) break;
            { std::lock_guard<std::mutex> l(g_r.setM); g_r.sets[q] = v; g_r.setReady[q] = true; g_r.setGen[q] = gen; g_r.label[q] = lab; g_r.wall[q] = wall; g_r.pic[q].stale = true; } SetEvent(g_wake);
        }
        if (dropped) continue;
        for (HWND h : order) { if (stale()) break; auto cap = std::make_shared<WinCap>(); if (cap->Start(g_r.dev.Get(), h, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, g_r.t.cardMs)) { std::lock_guard<std::mutex> l(g_r.setM); for (auto& c : todo[h]) c->cap = cap; } }
    }
}
