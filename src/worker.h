// Worker thread: draws the placeholder widgets once, and on every open lists the windows of all
// desktops, draws their cards, loads the wallpapers and starts the window captures. Units are
// pixels at 1440p; S scales them.
#pragma once
#include <map>
#include <set>
#include <shobjidl_core.h>
static std::atomic<bool> g_workReady{false};
static const float kCardW = 440;
static const int kMaxWins = 40;   // of one desktop

// Which cards lie on one another, and the keys of the pinned ones, in the order they were pinned in.
static void Stack(CardSet& v, bool on) {
    std::map<std::wstring, std::vector<Card*>> m; int num = 0;
    for (auto& c : v) { c->si = 0; c->gn = 1; if (c->pin) c->num = ++num <= 10 ? num : 0; else if (on && !c->pinned && !c->app.empty()) m[c->app].push_back(c.get()); }
    for (auto& g : m) for (size_t i = 0; i < g.second.size(); ++i) { g.second[i]->si = (int)i; g.second[i]->gn = (int)g.second.size(); }
}
// Puts the cards one below the other, centred; a stack has one place. The ones already on show glide to their new place.
static void LayoutSet(CardSet& v, float S, float colH, float gap) {   // cards carry their height already
    float total = -gap; for (auto& c : v) if (!c->pinned && !c->si) total += c->h / S + gap; float y = total > colH ? -colH / 2 : -total / 2; std::map<std::wstring, float> at;
    for (auto& c : v) { if (c->pinned) continue; if (c->si) c->y = at[c->app]; else { const float h = c->h / S; c->y = (y + h / 2) * S; y += h + gap; if (c->gn > 1) at[c->app] = c->y; } if (!c->placed || c->in.x < .02f) { c->pos = Spring{}; c->pos.x = c->y; c->placed = true; } c->pos.target = c->y; }
}
struct CardPainter {
    Painter& p; float S, W; float ss() const { return S * 1.5f; }
    using C = Painter::Canvas;
    template <class F> std::shared_ptr<Card> Make(float h, F draw) {
        auto c = std::make_shared<Card>(); c->w = W * S; c->h = h * S; C k; if (!p.Begin(k, W, h, ss())) { c->bare = true; c->paintRetryAt = NowMs() + 2000; return c; } k.rt->Clear(D2D1::ColorF(0x1f2126)); draw(k); c->base = p.End(k); if (!c->base.srv) { c->bare = true; c->paintRetryAt = NowMs() + 2000; } return c;
    }
    // The title is a picture of its own: it is cut short where another card or the buttons need the room.
    void Title(Card& c, const std::wstring& s, float x, float w, float h, float size) { C k; if (!p.Begin(k, w, h, ss())) return; k.Text(s, 0, 0, w, h, size, 0xffffff); c.tlab = p.End(k); c.tlx = x * S; c.tlw = w * S; c.tlh = h * S; }
    // bare: only what it is and where, nothing drawn. That takes no time, and is all the grid needs to let the windows go.
    std::shared_ptr<Card> Blank(const WinInfo& w, float h) { auto c = std::make_shared<Card>(); c->w = W * S; c->h = h * S; c->bare = true; Shape(*c, w); return c; }
    std::shared_ptr<Card> Window(const WinInfo& w, float h, bool bare = false) {
        ComPtr<IWICBitmap> icon; if (!bare) icon = WindowIcon(p, w.identity); IWICBitmap* ic = icon.Get();
        auto c = bare ? Blank(w, h) : Make(h, [&](C& k) { if (ic) k.Icon(ic, 14, 11, 22); else k.Box(14, 11, 22, 22, 6, 0x5b6170); k.Box(10, 46, W - 20, h - 56, 9, 0x16171b); k.Icon(ic, W / 2 - 24, 46 + (h - 56) / 2 - (w.minimized ? 36 : 24), 48); if (w.minimized) k.Text(TR(L"已最小化", L"Minimized"), 10, 46 + (h - 56) / 2 + 18, W - 20, 26, 13, 0xffffff, .5f, 1); });
        if (!bare) { Title(*c, w.title, 46, W - 62, 44, 15.5f); Grid(*c, w, ic); } Take(*c, w); c->tx = 0; c->ty = (46 + (h - 56) / 2 - h / 2) * S; c->tw = (W - 20) * S; c->th = (h - 56) * S; return c;
    }
    // For the grid layout, where the window itself is the card: its title, and a ground with its icon for as long as there is no
    // picture of it, in the shape of the window. A minimized window has the shape it will have when it is back.
    static void Shape(Card& c, const WinInfo& w) {
        RECT r = w.r; if (w.minimized) { WINDOWPLACEMENT wp{sizeof wp}; r = RECT{}; if (GetWindowPlacement(w.h, &wp)) r = (wp.flags & WPF_RESTORETOMAXIMIZED) ? RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)} : wp.rcNormalPosition; }
        if (r.right - r.left > 40 && r.bottom - r.top > 40) c.ga = std::clamp(float(r.right - r.left) / float(r.bottom - r.top), .45f, 2.8f);
    }
    void GridLabel(Card& c, const WinInfo& w, IWICBitmap* ic) {
        { C k; if (p.Begin(k, kLabW, kLabH, ss())) { if (ic) k.Icon(ic, 0, 5, 20); else k.Box(0, 5, 20, 20, 5, 0x5b6170); k.Text(w.title, kLabText, 0, kLabW - kLabText, kLabH, 14.5f, 0xffffff); c.glab = p.End(k); } }
    }
    void Grid(Card& c, const WinInfo& w, IWICBitmap* ic) { GridLabel(c, w, ic);
        Shape(c, w);
        const float bw = 360, bh = std::round(bw / c.ga); C k; if (!p.Begin(k, bw, bh, ss())) return; k.rt->Clear(D2D1::ColorF(0x16171b)); k.Icon(ic, bw / 2 - 24, bh / 2 - (w.minimized ? 36 : 24), 48);
        if (w.minimized) k.Text(TR(L"已最小化", L"Minimized"), 0, bh / 2 + 18, bw, 26, 13, 0xffffff, .5f, 1); c.gbody = p.End(k);
    }
    bool Labels(Card& patch, const WinInfo& w, bool pin) {
        auto icon = WindowIcon(p, w.identity);
        if (pin) Title(patch, w.title, 33, W - 42, 34, 12.5f); else Title(patch, w.title, 46, W - 62, 44, 15.5f);
        GridLabel(patch, w, icon.Get()); return patch.tlab.srv && patch.glab.srv;
    }
    static void Take(Card& c, const WinInfo& w) { c.hwnd = w.h; c.identity = w.identity; c.title = w.title; c.rect = w.r; c.minimized = w.minimized; c.maximized = w.maximized; c.desk = w.desk; c.app = w.app; }
    std::shared_ptr<Card> Small(const WinInfo& w, bool bare = false) {   // for the pinned column
        ComPtr<IWICBitmap> icon; if (!bare) icon = WindowIcon(p, w.identity); IWICBitmap* ic = icon.Get(); const float ph = std::round((W - 14) * 9 / 16), h = 34 + ph + 7;
        auto c = bare ? Blank(w, h) : Make(h, [&](C& k) { if (ic) k.Icon(ic, 9, 8, 18); else k.Box(9, 8, 18, 18, 5, 0x5b6170); k.Box(7, 34, W - 14, ph, 6, 0x16171b); k.Icon(ic, W / 2 - 16, 34 + ph / 2 - (w.minimized ? 25 : 16), 32); if (w.minimized) k.Text(TR(L"已最小化", L"Minimized"), 7, 34 + ph / 2 + 12, W - 14, 20, 11, 0xffffff, .5f, 1); });
        if (!bare) { Title(*c, w.title, 33, W - 42, 34, 12.5f); Grid(*c, w, ic); } Take(*c, w); c->pin = true; c->tx = 0; c->ty = (34 + ph / 2 - h / 2) * S; c->tw = (W - 14) * S; c->th = ph * S; return c;
    }
    Tex Glyph(wchar_t g) { ComPtr<IDWriteFontCollection> fc; UINT32 at; BOOL has = FALSE; p.dw->GetSystemFontCollection(&fc); if (fc) fc->FindFamilyName(L"Segoe Fluent Icons", &at, &has); C k; if (!p.Begin(k, 32, 32, ss())) return {}; k.Text(std::wstring(1, g), 0, 0, 32, 32, 15, 0xffffff, 1, 1, 400, has ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets"); return p.End(k); }
    Tex Digit(wchar_t g) { C k; if (!p.Begin(k, 24, 32, ss() * 1.5f)) return {}; k.Text(std::wstring(1, g), 0, 0, 24, 32, 20, 0xffffff, 1, 1, 600, L"Segoe UI"); return p.End(k); }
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
    Painter& p; int W, H; ComPtr<IDesktopWallpaper> dw; struct Entry { FILETIME t{}; Tex tex; uint64_t used = 0; }; std::map<std::wstring, Entry> all; uint64_t clock = 0;
    Wallpapers(Painter& p, int W, int H) : p(p), W(W), H(H) { CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw)); }
    Tex Get(std::wstring path) {   // empty: the common one
        COLORREF bg = GetSysColor(COLOR_DESKTOP); DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL;
        if (dw) { LPWSTR s = nullptr; if (path.empty() && SUCCEEDED(dw->GetWallpaper(nullptr, &s)) && s) { path = s; CoTaskMemFree(s); } dw->GetBackgroundColor(&bg); dw->GetPosition(&pos); }
        if (path.empty()) { wchar_t b[MAX_PATH] = {}; SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, b, 0); path = b; }
        WIN32_FILE_ATTRIBUTE_DATA d{}; if (!path.empty()) GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d);
        const std::wstring key = path + L'|' + std::to_wstring(bg) + L'|' + std::to_wstring(pos); auto i = all.find(key); if (i != all.end() && !CompareFileTime(&i->second.t, &d.ftLastWriteTime)) { i->second.used = ++clock; return i->second.tex; }
        // Cache only a bounded working set after the view closes (~128 MiB, at least one
        // wallpaper; actual texture and driver storage may differ).
        const size_t cost = std::max<size_t>(1, size_t(W) * H * 6);
        const size_t limit = std::clamp<size_t>((128u * 1024 * 1024) / cost, 1, 8);
        if (i != all.end()) all.erase(i);
        while (all.size() >= limit) { const auto old = std::min_element(all.begin(), all.end(), [](auto& a, auto& b) { return a.second.used < b.second.used; }); all.erase(old); }
        Entry e; e.t = d.ftLastWriteTime; e.tex = Load(path, bg, pos); e.used = ++clock; if (e.tex.srv) all[key] = e; return e.tex;
    }
    Tex Load(const std::wstring& path, COLORREF bg, DESKTOP_WALLPAPER_POSITION pos) {
        Painter::Canvas k; if (!p.Begin(k, (float)W, (float)H, 1)) return {}; k.rt->Clear(D2D1::ColorF(GetRValue(bg) / 255.f, GetGValue(bg) / 255.f, GetBValue(bg) / 255.f));
        ComPtr<IWICBitmapDecoder> de; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICBitmapScaler> sc; ComPtr<IWICFormatConverter> cv; ComPtr<ID2D1Bitmap> bm; UINT w = 0, h = 0;
        if (!path.empty() && SUCCEEDED(p.wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &de)) && SUCCEEDED(de->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&w, &h)) && w && h) {
            const float fx = (float)W / w, fy = (float)H / h; float sx = std::max(fx, fy), sy = sx; if (pos == DWPOS_FIT) sx = sy = std::min(fx, fy); else if (pos == DWPOS_STRETCH) { sx = fx; sy = fy; } else if (pos == DWPOS_CENTER) sx = sy = 1;   // tile and span: like fill
            if (!std::isfinite(w * sx) || !std::isfinite(h * sy) || w * sx > 16384 || h * sy > 16384) return p.End(k);
            const UINT dw2 = std::max(1u, (UINT)std::lround(w * sx)), dh = std::max(1u, (UINT)std::lround(h * sy)); if (FAILED(p.wic->CreateBitmapScaler(&sc)) || FAILED(p.wic->CreateFormatConverter(&cv))) return p.End(k);
            if (SUCCEEDED(sc->Initialize(fr.Get(), dw2, dh, WICBitmapInterpolationModeFant)) && SUCCEEDED(cv->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(k.rt->CreateBitmapFromWicBitmap(cv.Get(), nullptr, &bm))) {
                const float x = std::floor((W - (float)dw2) / 2), y = std::floor((H - (float)dh) / 2); k.rt->DrawBitmap(bm.Get(), D2D1::RectF(x, y, x + dw2, y + dh), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); }
        }
        return p.End(k);
    }
};
static void WorkerMain() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Tune tune = g_r.TuneSnapshot(); Painter p; if (!p.Init(nullptr)) { Log(L"painter init failed"); return; } int H = std::max(1, GetSystemMetrics(SM_CYSCREEN)); float S = H / 1440.f; CardPainter cp{p, S, tune.colW}; float gap = tune.colGap, colH = tune.colH;
    Wallpapers wp(p, GetSystemMetrics(SM_CXSCREEN), H); ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm));
    auto layoutB = [&] { if (!kWidgets) return; CardSet b = {cp.Clock(), cp.Playing(), cp.Volume()}; LayoutSet(b, S, colH, gap); std::lock_guard<std::mutex> k(g_r.setM); if (g_r.dev.Get() != p.dev) return; g_r.sets[kSetB] = b; g_r.setReady[kSetB] = true; };
    CardPainter sp{p, S, tune.pinW};
    // The renderer's device, held here for as long as this thread draws with it. The renderer makes a new one when the
    // primary monitor is on another graphics adapter (NewDevice); what was drawn for the old one is then of no use and is
    // drawn again. False: there is none, or it changed again meanwhile.
    ComPtr<ID3D11Device> dev;
    // The helper that takes the pictures of the windows (capture.h), on the same graphics adapter as the device. A new one
    // takes the place of one that has been used, or has gone.
    std::shared_ptr<CapHost> host; stability::Retry hostRetry; double hostBorn = 0; bool hostReady = false;
    auto helper = [&] {
        LUID on{}; { ComPtr<IDXGIDevice> x; ComPtr<IDXGIAdapter> a; DXGI_ADAPTER_DESC d{}; if (dev && SUCCEEDED(dev.As(&x)) && SUCCEEDED(x->GetAdapter(&a)) && SUCCEEDED(a->GetDesc(&d))) on = d.AdapterLuid; }
        if (host) host->End(); host = dev ? CapHost::Launch(on) : nullptr;
        hostBorn = NowMs(); hostReady = false; if (dev && !host) hostRetry.Failure(hostBorn);
        std::lock_guard<std::mutex> l(g_capM); if (g_quit) host = nullptr; g_capHost = host;
    };
    auto device = [&] {
        ComPtr<ID3D11Device> d; { std::lock_guard<std::mutex> k(g_r.setM); d = g_r.dev; } if (d.Get() == dev.Get()) return d.Get() != nullptr;
        dev = d; p.dev = d.Get(); wp.all.clear(); helper(); if (!d) return false;
        const Tex a = cp.Glyph(0xE711), b = cp.Glyph(0xE718), c = cp.Glyph(0xE77A), e = cp.Glyph(0xE710); Tex num[11]; for (int i = 0; i < 11; ++i) num[i] = cp.Digit(i < 10 ? wchar_t(L'0' + i) : L'\u00D7');
        { std::lock_guard<std::mutex> k(g_r.setM); if (g_r.dev.Get() != d.Get()) return false; g_r.icon[0] = a; g_r.icon[1] = b; g_r.icon[2] = c; g_r.icon[3] = e; for (int i = 0; i < 11; ++i) g_r.num[i] = num[i]; g_r.poke = true; }
        layoutB(); wp.Get(L""); return true;
    };
    device(); g_workReady = true; for (auto& w : ListWindows(-1, [](HWND) { return 0; })) if (const auto id = AppId(w.h); !id.empty()) StoreIcon(p, id);   // the first opening does not wait for these
    int seen = 0;
    // Which program a window is of is asked for once, and again now and then: a web app says so only a moment after its window is there.
    struct App { DWORD pid; std::wstring name; double at; }; std::map<HWND, App> apps;
    auto name = [&](std::vector<WinInfo>& ws, bool hurry) { std::map<HWND, App> now; for (auto& w : ws) { const DWORD pid = w.identity.pid; auto i = apps.find(w.h); App a = i != apps.end() && i->second.pid == pid && (hurry || NowMs() - i->second.at < 3000) ? i->second : App{pid, AppOf(w.h, pid), NowMs()}; w.app = a.name; now[w.h] = std::move(a); } apps = std::move(now); };
    // One pass over all windows. The first after opening makes the cards; the later ones, four times a
    // second, only touch what has changed, so a view at rest draws nothing.
    for (;;) {
        {
            std::unique_lock<std::mutex> l(g_workM); auto due = [&] { return g_quit || g_workGen != seen || g_workSoon; };
            if (g_visible || g_r.open) g_workCv.wait_for(l, std::chrono::milliseconds(NowMs() < g_workHurry ? 40 : 250), due); else g_workCv.wait(l, due);
            if (g_quit) return; seen = g_workGen; g_workSoon = false;
        }
        if (!device()) continue;   // the device first, also with the view down: the old one is let go of now
        if (!g_visible && !g_r.open) {
            if (g_idleTrimRequest.exchange(false)) {
                wp.all.clear();
                if (host) host->End(); host.reset(); hostReady = false;
                { std::lock_guard<std::mutex> l(g_capM); g_capHost.reset(); }
            } else if (host && (host->used || host->Gone())) helper();
            continue;
        }
        g_idleTrimRequest = false;   // the view has closed: its captures end with their process, and the next one waits
        if (host && (host->Gone() || host->sh->ready < 0 || (!hostReady && host->sh->ready == 0 && NowMs() - hostBorn > 3000))) {
            // Clear references under setM; the renderer cannot use textures belonging to a dead helper.
            { std::lock_guard<std::mutex> l(g_r.setM);
              for (auto& set : g_r.sets) for (auto& c : set) { c->cap.reset(); c->capTried = false; c->capRetryAt = 0; c->fade = Spring{}; }
              g_r.iconCap.reset(); g_r.iconTried = false; g_r.stalePictures = (1u << kMaxDesks) - 1; g_r.poke = true; }
            host->End(); host.reset(); hostReady = false; hostRetry.Failure(NowMs());
            { std::lock_guard<std::mutex> l(g_capM); g_capHost.reset(); }
            SetEvent(g_wake);
        }
        if (!host && hostRetry.Due(NowMs())) helper();
        if (host && host->sh->ready == 1 && !host->Gone()) {
            hostReady = true;
            if (NowMs() - hostBorn > 10000) hostRetry.Success();
        }
        uint64_t view; { std::lock_guard<std::mutex> l(g_r.setM); view = g_r.viewGen; } tune = g_r.TuneSnapshot();
        const int height = GetSystemMetrics(SM_CYSCREEN), width = GetSystemMetrics(SM_CXSCREEN);
        if (height > 0 && width > 0 && (height != H || width != wp.W)) {
            H = height; S = H / 1440.f; cp.S = sp.S = S; wp.H = height; wp.W = width; wp.all.clear(); layoutB();
        }
        sp.W = tune.pinW; if (cp.W != tune.colW || gap != tune.colGap || colH != tune.colH) { cp.W = tune.colW; gap = tune.colGap; colH = tune.colH; layoutB(); }   // settings changed since the last opening
        DeskList dl; int gen; { std::lock_guard<std::mutex> l(g_desks.m); dl = g_desks.list; gen = g_desks.listGen; } const int n = (int)dl.d.size(); if (!n) continue;
        auto valid = [&] { if (!g_r.open || view != g_r.viewGen || gen <= g_r.openGen || g_r.dev.Get() != dev.Get()) return false; if (const int ig = g_r.instGen; ig && ig != gen) return false; std::lock_guard<std::mutex> l(g_desks.m); return gen == g_desks.listGen; };   // setM held: still the same opening, the same device and the same desktops, and after the first list only one the scene has been laid out for (it wakes this thread then)
        std::vector<Renderer::Pin> pins; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; auto& v = g_r.pins; v.erase(std::remove_if(v.begin(), v.end(), [](const Renderer::Pin& k) { return !k.identity.Matches(); }), v.end()); pins = v; }
        auto isPin = [&](const WindowId& id) { return std::any_of(pins.begin(), pins.end(), [&](const Renderer::Pin& k) { return k.identity == id; }); };
        auto ws = ListWindows(dl.current, [&](HWND h) { GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (int i = 0; i < n; ++i) if (dl.d[i].id == id) return i; return -1; }); const bool stacks = tune.group;
        if (stacks) { bool hurry; { std::lock_guard<std::mutex> l(g_r.setM); hurry = !g_r.setReady[std::clamp(dl.current, 0, n - 1)]; } name(ws, hurry); }
        auto known = [&](HWND h) { return std::any_of(ws.begin(), ws.end(), [&](const WinInfo& w) { return w.h == h; }); };
        // Brings one set of cards in line with the windows it should show. False: the view has closed.
        auto sync = [&](int q, const std::vector<const WinInfo*>& mine, bool bare = false) {
            CardSet old; bool fresh; float h; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) return false; fresh = !g_r.setReady[q] || g_r.setGen[q] != gen; old = g_r.sets[q]; h = g_r.setH[q]; }   // fresh with cards: the desktops changed while the view is up, and these stayed
            if (fresh && q != kSetPin && (old.empty() || h <= 0)) { std::set<std::wstring> one; int k = 0; for (auto* w : mine) if (!isPin(w->identity) && (w->app.empty() || one.insert(w->app).second)) ++k; const float m = std::max(1.f, (float)k); h = std::clamp((tune.colH - (m - 1) * gap) / m, 200.f, 262.f); }   // kept until the view closes
            Tex lab, wall; if (fresh && q != kSetPin) { lab = cp.Label(dl.d[q].name.empty() ? TR(L"桌面 ", L"Desktop ") + std::to_wstring(q + 1) : dl.d[q].name, tune.TileW(n)); wall = wp.Get(dl.d[q].wallpaper); }
            std::vector<std::shared_ptr<Card>> now(mine.size());
            std::vector<std::unique_ptr<Card>> labels(mine.size()); std::vector<bool> failedLabel(mine.size());
            for (size_t i = 0; i < mine.size(); ++i) {
                const WinInfo& w = *mine[i];
                for (auto& o : old) if (o->identity == w.identity) { now[i] = o; break; }
                if (!now[i] || (now[i]->bare && !bare && NowMs() >= now[i]->paintRetryAt) || now[i]->minimized != w.minimized) {
                    now[i] = q == kSetPin ? sp.Small(w, bare) : cp.Window(w, h, bare);
                } else if (!bare && !now[i]->bare && now[i]->title != w.title && NowMs() >= now[i]->labelRetryAt) {
                    auto patch = std::make_unique<Card>(); CardPainter& painter = q == kSetPin ? sp : cp;
                    if (painter.Labels(*patch, w, q == kSetPin)) labels[i] = std::move(patch);
                    else failedLabel[i] = true;
                }
            }


            std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) return false; CardSet v; std::vector<bool> used(mine.size()); bool change = fresh;
            for (auto& o : old) {
                size_t i = 0; while (i < mine.size() && mine[i]->identity != o->identity) ++i;
                if (i < mine.size()) { auto& c = now[i]; used[i] = true; c->missing = 0; if (c != o) { change = true; c->in = o->in; c->hover = o->hover; c->hot[0] = o->hot[0]; c->hot[1] = o->hot[1]; c->pos = o->pos; c->placed = o->placed; c->delay = o->delay; c->want = o->want; c->dim = o->dim; c->closeAt = o->closeAt; c->stuck = o->stuck; c->pinned = o->pinned; c->gx = o->gx; c->gy = o->gy; c->gw = o->gw; c->gplaced = o->gplaced; c->gi = o->gi; c->rdy = o->rdy; c->Follow(*o); if (c->minimized == o->minimized) { c->cap = o->cap; c->capT = o->capT; c->capTried = o->capTried; c->budgetBlocked = o->budgetBlocked; c->capRetryAt = o->capRetryAt; c->fade = o->fade; } } v.push_back(c); continue; }
                // Gone from the list. A window may drop out for a moment while desktops are being switched.
                if (!known(o->hwnd) && o->identity.Matches() && IsWindowVisible(o->hwnd)) { if (!o->missing) o->missing = NowMs(); if (NowMs() - o->missing < 600) { v.push_back(o); continue; } }
                change = true; if (o->want && o->in.x > .05f) { o->want = false; o->pos.x -= g_r.scroll[q].x; o->pos.v = 0; o->pos.target = o->pos.x; g_r.sets[kSetGone].push_back(o); }
            }
            CardSet add; for (size_t i = 0; i < mine.size(); ++i) if (!used[i]) { add.push_back(now[i]); change = true; } v.insert(q == kSetPin ? v.end() : v.begin(), add.begin(), add.end());   // new windows are on top
            for (size_t i = 0; i < mine.size(); ++i) { Card& c = *now[i]; const WinInfo& w = *mine[i];
                if (labels[i]) { auto& k = *labels[i]; c.tlab = std::move(k.tlab); c.glab = std::move(k.glab); c.tlx = k.tlx; c.tlw = k.tlw; c.tlh = k.tlh; c.title = w.title; c.labelRetryAt = 0; change = true; }
                else if (failedLabel[i]) c.labelRetryAt = NowMs() + 1000;
                const bool pd = q != kSetPin && isPin(w.identity); if (pd != c.pinned) { c.pinned = pd; change = true; } if (!EqualRect(&c.rect, &w.r) || c.maximized != w.maximized || c.z != (int)i) { c.rect = w.r; c.maximized = w.maximized; c.z = (int)i; if (q < kMaxDesks) g_r.stalePictures.fetch_or(1u << q); } c.desk = w.desk; if (c.app != w.app) { c.app = w.app; change = true; } }
            for (auto& c : v) if (c->closeAt && !c->stuck && NowMs() - c->closeAt > 2500) { c->stuck = true; c->closeAt = 0; change = true; }
            Stack(v, stacks); LayoutSet(v, S, tune.colH, q == kSetPin ? 16.f : gap); g_r.sets[q] = v; auto& sc = g_r.scroll[q]; sc.target = std::clamp(sc.target, 0.f, [&] { float m = 0; for (auto& c : v) if (!c->pinned) m = std::max(m, c->y + c->h * .5f - tune.colH * S * .5f); return m > 1 ? m : 0.f; }());
            if (fresh) { g_r.setReady[q] = true; g_r.setGen[q] = gen; g_r.setH[q] = h; if (q != kSetPin) { g_r.label[q] = lab; g_r.wall[q] = wall; } }
            if (change) { if (q < kMaxDesks) g_r.stalePictures.fetch_or(1u << q); g_r.poke = true; SetEvent(g_wake); } return true;
        };
        bool ok = true; const int cur = std::clamp(dl.current, 0, n - 1);
        // Build the ordered card lists once. Capture budgeting, foreground priority,
        // placeholder creation and card synchronization all use the same snapshot.
        std::vector<int> order{cur, kSetPin}; for (int q = 0; q < n; ++q) if (q != cur) order.push_back(q);
        std::vector<const WinInfo*> groups[kSets];
        for (int q = 0; q < n; ++q) for (auto& w : ws)
            if ((w.desk == q || w.desk < 0) && groups[q].size() < kMaxWins) groups[q].push_back(&w);
        for (const auto& pin : pins) for (auto& w : ws) if (w.identity == pin.identity) groups[kSetPin].push_back(&w);
        std::set<HWND> allowed, considered, foreground;
        stability::CaptureBudget budget((unsigned)tune.captureBudget);
        const bool hdr = g_r.captureHdr;
        for (int q : order) for (const auto* w : groups[q]) {
            if (q == cur || q == kSetPin) foreground.insert(w->h);
            if (w->minimized || !considered.insert(w->h).second) continue;
            if (budget.Reserve(int64_t(w->r.right) - w->r.left, int64_t(w->r.bottom) - w->r.top, hdr)) allowed.insert(w->h);
        }
        auto interval = [&](HWND h) { return stability::CaptureInterval(tune.cardMs, tune.inactiveCardMs, foreground.count(h) != 0); };
        // The grid layout shows the windows themselves: they leave the desktop the moment it is known where they are. So that
        // comes first, with nothing drawn; then their pictures are asked for, those in front first; and their names come last.
        std::map<HWND, std::shared_ptr<WinCap>> early;
        if (g_r.grid) { bool first, icons; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; first = !g_r.setReady[cur]; icons = !g_r.iconTried; g_r.iconTried = hostReady; }
            if (first && !(sync(cur, groups[cur], true) && sync(kSetPin, groups[kSetPin], true))) continue;
            // The desktop itself, for what the windows leave behind: the window that holds the wallpaper and the icons.
            if (icons && hostReady) if (HWND pm = FindWindowW(L"Progman", nullptr)) { RECT pr{}, me{}; auto cap = std::make_shared<WinCap>();
                if (GetWindowRect(pm, &pr) && GetWindowRect(g_hwnd, &me) && cap->Start(host, WindowId::Read(pm), g_r.captureHdr.load(), 100)) { OffsetRect(&pr, -me.left, -me.top); std::lock_guard<std::mutex> l(g_r.setM); if (valid()) { g_r.iconCap = cap; g_r.iconAt = pr; g_r.poke = true; SetEvent(g_wake); } } }
            if (first && hostReady) for (auto& w : ws) if ((w.desk == cur || w.desk < 0) && !w.minimized && allowed.count(w.h) && early.size() < kMaxWins) {
                { std::lock_guard<std::mutex> l(g_r.setM); if (!valid() || g_quit || host->Gone()) break; }
                auto cap = std::make_shared<WinCap>(); if (!cap->Start(host, w.identity, g_r.captureHdr.load(), interval(w.h))) continue;
                early[w.h] = cap; std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) break; for (int q : {cur, (int)kSetPin}) for (auto& c : g_r.sets[q]) if (c->identity == w.identity && !c->minimized && !c->cap) c->cap = cap; } }   // each is seen as soon as it is there
        for (int q : order) if (!(ok = sync(q, groups[q]))) break;
        if (!ok) continue;
        // Live pictures: one capture a window, shared by all its cards.
        std::vector<WindowId> need; auto each = [&](auto f) { for (int q : order) for (auto& c : g_r.sets[q]) f(*c); };
        { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; std::map<HWND, std::shared_ptr<WinCap>> have = early;
          bool changed = false;
          each([&](Card& c) {
              const bool blocked = c.hwnd && !c.minimized && !allowed.count(c.hwnd);
              if (blocked != c.budgetBlocked) { c.budgetBlocked = blocked; c.capTried = blocked; c.capRetryAt = 0; changed = true; }
              if (c.minimized || blocked || (c.cap && (c.cap->host != host || c.cap->broken || c.cap->identity != c.identity || !c.identity.Matches()))) {
                  if (c.cap) { if (c.cap->broken && !blocked && !c.minimized) { c.capRetryAt = NowMs() + 1000; c.capTried = true; }
                      c.cap.reset(); c.fade = Spring{}; changed = true; }
                  if (blocked || c.minimized) c.capTried = blocked;
              } else if (c.cap) have[c.hwnd] = c.cap;
          });
          for (auto& [h, cap] : have) cap->SetInterval(interval(h));
          if (g_r.iconCap) g_r.iconCap->SetInterval(g_r.grid ? 100 : 1000);
          if (changed) { g_r.stalePictures = (1u << kMaxDesks) - 1; g_r.poke = true; SetEvent(g_wake); }
          if (hostReady && host && !host->Gone()) each([&](Card& c) {
              if (c.minimized || c.cap || !c.hwnd || c.budgetBlocked) return;
              auto i = have.find(c.hwnd); if (i != have.end() && i->second->identity == c.identity) { c.cap = i->second; c.capRetryAt = 0; }
              else if (NowMs() >= c.capRetryAt && std::find(need.begin(), need.end(), c.identity) == need.end() && c.identity.Matches()) need.push_back(c.identity);
          });
        }
        for (const WindowId& id : need) {
            { std::lock_guard<std::mutex> l(g_workM); if (g_quit || !g_r.open || g_workGen != seen || host->Gone()) break; } auto cap = std::make_shared<WinCap>(); const bool good = cap->Start(host, id, g_r.captureHdr.load(), interval(id.h));
            std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) break; each([&](Card& c) { if (c.identity == id && !c.minimized && !c.cap) { c.capTried = true; c.capRetryAt = good ? 0 : NowMs() + 5000; if (good) c.cap = cap; } });
        }
    }
}
