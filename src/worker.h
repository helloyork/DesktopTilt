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

// Which cards lie on one another, and the keys of the pinned ones, in the order they were pinned in. None while a window is looked for:
// each that was found is to be seen.
static void Stack(CardSet& v, bool on) {
    std::map<std::wstring, std::vector<Card*>> m; int num = 0;
    for (auto& c : v) { c->si = 0; c->gn = 1; if (c->pin) c->num = ++num <= 10 ? num : 0; else if (c->hit >= 0) c->gs = 0; else if (on && !c->pinned && !c->loose && !c->app.empty()) m[c->app].push_back(c.get()); }
    for (auto& g : m) for (size_t i = 0; i < g.second.size(); ++i) { g.second[i]->si = (int)i; g.second[i]->gn = (int)g.second.size(); }
}
// Puts the cards one below the other, centred; a stack has one place. The ones already on show glide to their new place.
// A window that a search has left out (hit 0) takes no room; it keeps its place until it is back.
static void LayoutSet(CardSet& v, float S, float colH, float gap) {   // cards carry their height already
    float total = -gap; for (auto& c : v) if (!c->pinned && !c->si && !c->loose && c->hit != 0) total += c->h / S + gap; float y = total > colH ? -colH / 2 : -total / 2; std::map<std::wstring, float> at;
    for (auto& c : v) if (!c->pinned && !c->si && !c->loose && c->hit != 0) { const float h = c->h / S; at[c->app] = c->y = (y + h / 2) * S; y += h + gap; }
    for (auto& c : v) { if (c->pinned || c->hit == 0) continue; if (c->si || c->loose) c->y = at[c->app]; if (!c->placed || c->in.x < .02f) { c->pos = Spring{}; c->pos.x = c->y; c->placed = true; } c->pos.target = c->y; }
}
static RECT MonitorOf(HWND h) { MONITORINFO m{sizeof m}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m); return m.rcMonitor; }   // of a minimized window: where it will be again
struct CardPainter {
    Painter& p; float S, W; bool narrow = false; float ss() const { return S * 1.5f; }
    using C = Painter::Canvas;
    template <class F> std::shared_ptr<Card> Make(float h, F draw) {
        auto c = std::make_shared<Card>(); C k; if (!p.Begin(k, W, h, ss())) return c; k.rt->Clear(D2D1::ColorF(0x1f2126)); draw(k); c->base = p.End(k); c->w = W * S; c->h = h * S; return c;
    }
    // The title is a picture of its own: it is cut short where another card or the buttons need the room.
    void Title(Card& c, const std::wstring& s, float x, float w, float h, float size) { C k; if (!p.Begin(k, w, h, ss())) return; k.Text(s, 0, 0, w, h, size, 0xffffff); c.tlab = p.End(k); c.tlx = x * S; c.tlw = w * S; c.tlh = h * S; }
    // bare: only what it is and where, nothing drawn. That takes no time, and is all the grid needs to let the windows go.
    std::shared_ptr<Card> Blank(const WinInfo& w, float h) { auto c = std::make_shared<Card>(); c->w = W * S; c->h = h * S; c->bare = true; Shape(*c, w); return c; }
    // A card has the shape of its window, so all of the window is to be seen and nothing is cut off. On a narrow screen, where the column
    // is short, one that is taller than 16:9 is shown smaller in a card of that shape, or a single tall window would fill the column.
    float High(const WinInfo& w) const { return 56 + std::round((W - 20) / std::max(Aspect(w), narrow ? 16 / 9.f : 0)); }
    float Seen(const WinInfo& w, float high) const { const float a = Aspect(w); return std::min(W - 20, (high - 56) * a); }   // how wide the window is in it
    std::shared_ptr<Card> Window(const WinInfo& w, float h, bool bare = false) {
        ComPtr<IWICBitmap> icon; if (!bare) icon = WindowIcon(p, w.h); IWICBitmap* ic = icon.Get();
        auto c = bare ? Blank(w, h) : Make(h, [&](C& k) { if (ic) k.Icon(ic, 14, 11, 22); else k.Box(14, 11, 22, 22, 6, 0x5b6170); k.Box(10, 46, W - 20, h - 56, 9, 0x16171b); k.Icon(ic, W / 2 - 24, 46 + (h - 56) / 2 - (w.minimized ? 36 : 24), 48); if (w.minimized) k.Text(TR(L"已最小化", L"Minimized"), 10, 46 + (h - 56) / 2 + 18, W - 20, 26, 13, 0xffffff, .5f, 1); });
        if (!bare) { Title(*c, w.title, 46, W - 62, 44, 15.5f); Grid(*c, w, ic); } Take(*c, w); c->tx = 0; c->ty = (46 + (h - 56) / 2 - h / 2) * S; c->tw = (W - 20) * S; c->th = (h - 56) * S; return c;
    }
    // The shape of the window: its width over its height.
    static float Aspect(const WinInfo& w) {
        RECT r = w.r; if (w.minimized) { WINDOWPLACEMENT wp{sizeof wp}; r = RECT{}; if (GetWindowPlacement(w.h, &wp)) r = (wp.flags & WPF_RESTORETOMAXIMIZED) ? MonitorOf(w.h) : wp.rcNormalPosition; }
        return r.right - r.left > 40 && r.bottom - r.top > 40 ? std::clamp(float(r.right - r.left) / float(r.bottom - r.top), .45f, 2.8f) : 1.6f;
    }
    static void Shape(Card& c, const WinInfo& w) { c.ga = Aspect(w); }
    // For the grid layout, where the window itself is the card: its title, and a ground with its icon for as long as there is no
    // picture of it, in the shape of the window. A minimized window has the shape it will have when it is back.
    void Grid(Card& c, const WinInfo& w, IWICBitmap* ic) {
        { C k; if (p.Begin(k, kLabW, kLabH, ss())) { if (ic) k.Icon(ic, 0, 5, 20); else k.Box(0, 5, 20, 20, 5, 0x5b6170); k.Text(w.title, kLabText, 0, kLabW - kLabText, kLabH, 14.5f, 0xffffff); c.glab = p.End(k); } }
        Shape(c, w);
        const float bw = 360, bh = std::round(bw / c.ga); C k; if (!p.Begin(k, bw, bh, ss())) return; k.rt->Clear(D2D1::ColorF(0x16171b)); k.Icon(ic, bw / 2 - 24, bh / 2 - (w.minimized ? 36 : 24), 48);
        if (w.minimized) k.Text(TR(L"已最小化", L"Minimized"), 0, bh / 2 + 18, bw, 26, 13, 0xffffff, .5f, 1); c.gbody = p.End(k);
    }
    static void Take(Card& c, const WinInfo& w) { c.hwnd = w.h; c.title = w.title; c.rect = w.r; c.minimized = w.minimized; c.maximized = w.maximized; c.desk = w.desk; c.app = w.app; }
    std::shared_ptr<Card> Small(const WinInfo& w, bool bare = false) {   // for the pinned column
        ComPtr<IWICBitmap> icon; if (!bare) icon = WindowIcon(p, w.h); IWICBitmap* ic = icon.Get(); const float ph = std::round((W - 14) * 9 / 16), h = 34 + ph + 7;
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
// Wallpapers at the size of the monitor the view is on, as Windows would place them there. Kept until the file changes, and also when
// the file has gone or cannot be read: programs that change the wallpaper delete the picture before, and the desktops that are not on
// screen go on naming it. One that no desktop has any more is let go of (Prune).
struct Wallpapers {
    Painter& p; RECT mon; int W, H; ComPtr<IDesktopWallpaper> dw; struct Entry { FILETIME t{}; DWORD size = 0; Tex tex; RECT mon{}; bool used = false; }; std::map<std::wstring, Entry> all; bool asked = false; std::set<std::wstring> told;
    Wallpapers(Painter& p, RECT m) : p(p) { On(m); CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw)); }
    void On(RECT m) { mon = m; W = m.right - m.left; H = m.bottom - m.top; }
    // Each monitor can have a picture of its own. Empty: they all have the same one, or this one is not known.
    std::wstring Own(bool& other) {   // other: there are more monitors, with pictures of theirs
        LPWSTR s = nullptr; UINT n = 0; if (!dw || (SUCCEEDED(dw->GetWallpaper(nullptr, &s)) && s && *s)) { CoTaskMemFree(s); return L""; } CoTaskMemFree(s); if (FAILED(dw->GetMonitorDevicePathCount(&n))) return L"";
        std::wstring path; for (UINT i = 0; i < n; ++i) { LPWSTR id = nullptr; RECT r{}; s = nullptr; if (SUCCEEDED(dw->GetMonitorDevicePathAt(i, &id)) && id && dw->GetMonitorRECT(id, &r) == S_OK) { if (!EqualRect(&r, &mon)) other = true; else if (SUCCEEDED(dw->GetWallpaper(id, &s)) && s) path = s; } CoTaskMemFree(id); CoTaskMemFree(s); }
        return path;
    }
    std::wstring Common(bool& own) {   // empty: a plain colour. own: of this monitor only
        bool other = false; std::wstring path = Own(other); own = !path.empty() && other; LPWSTR s = nullptr;   // Windows has no common path where each monitor has a picture of its own, nor with a slideshow
        if (path.empty() && dw && SUCCEEDED(dw->GetWallpaper(nullptr, &s)) && s) { path = s; CoTaskMemFree(s); }
        if (path.empty()) { wchar_t b[MAX_PATH] = {}; SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, b, 0); path = b; } return path;
    }
    // What Windows itself shows: it copies the picture when it is chosen, so it does not need the file any more.
    static std::wstring Copy() { PWSTR r = nullptr; std::wstring s; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DONT_VERIFY, nullptr, &r)) && r) s = std::wstring(r) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper"; CoTaskMemFree(r); return s; }
    Tex Get(const std::wstring& path) {   // empty: the common one
        COLORREF bg = GetSysColor(COLOR_DESKTOP); DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL; if (dw) { dw->GetBackgroundColor(&bg); dw->GetPosition(&pos); } asked = true;
        Tex t; if (!path.empty() && Find(path, bg, pos, t)) return t;
        bool own = false; const std::wstring c = Common(own); const wchar_t* got = L"the common one";
        if (!c.empty()) {
            bool ok = c != path && Find(c, bg, pos, t); if (ok && path.empty()) return t;
            if (!ok && !own) { ok = Find(Copy(), bg, pos, t); got = L"the copy Windows has"; }
            if (told.size() > 64) told.clear(); if (told.insert(path).second) Log(L"a wallpaper is gone or cannot be read: %ls is shown", ok ? got : L"the background colour"); if (ok) return t;
        }
        Find(L"", bg, pos, t); return t;
    }
    // Path empty: the plain colour. False: there is no picture to be had, neither from the file nor from before.
    bool Find(const std::wstring& path, COLORREF bg, DESKTOP_WALLPAPER_POSITION pos, Tex& out) {
        WIN32_FILE_ATTRIBUTE_DATA d{}; const bool there = path.empty() || GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d);
        const std::wstring key = path + L'|' + std::to_wstring(bg) + L'|' + std::to_wstring(pos) + L'|' + std::to_wstring(W) + L'x' + std::to_wstring(H) + (pos == DWPOS_SPAN ? L'@' + std::to_wstring(mon.left) + L',' + std::to_wstring(mon.top) : std::wstring()); auto i = all.find(key);
        if (there && (i == all.end() || CompareFileTime(&i->second.t, &d.ftLastWriteTime) || i->second.size != d.nFileSizeLow)) { Entry e; e.t = d.ftLastWriteTime; e.size = d.nFileSizeLow; if ((path.empty() || Whole(path, d)) && Load(path, bg, pos, e.tex)) i = all.insert_or_assign(key, e).first; }
        if (i == all.end()) return false; i->second.used = true; i->second.mon = mon; out = i->second.tex; return true;
    }
    // A picture that is still being written is read without an error, and is of one colour from where it ends. So one that is only
    // seconds old has to have its end. (JPEG and PNG; the others are refused by their decoders.)
    static bool Whole(const std::wstring& path, const WIN32_FILE_ATTRIBUTE_DATA& d) {
        FILETIME n; GetSystemTimeAsFileTime(&n); auto at = [](const FILETIME& f) { return (LONGLONG)(((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime); }; if (std::llabs(at(n) - at(d.ftLastWriteTime)) > 100000000) return true;   // ten seconds
        const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
        BYTE a[4] = {}; char b[4096]; DWORD m = 0, k = 0; LARGE_INTEGER z{}; ReadFile(f, a, 4, &m, nullptr); GetFileSizeEx(f, &z); z.QuadPart = std::max(0LL, z.QuadPart - (LONGLONG)sizeof b); SetFilePointerEx(f, z, nullptr, FILE_BEGIN); ReadFile(f, b, sizeof b, &k, nullptr); CloseHandle(f);
        const std::string end(b, k); return a[0] == 0xFF && a[1] == 0xD8 ? end.find("\xFF\xD9") != end.npos : a[0] == 0x89 && a[1] == 'P' ? end.find("IEND") != end.npos : m > 0;
    }
    // When every desktop has asked for its own: those that none has any more go. Of another monitor that is still there they stay, for when the view opens on that one.
    void Prune() {
        if (!asked) return; asked = false; auto there = [](const RECT& r) { MONITORINFO m{sizeof m}; const HMONITOR h = MonitorFromRect(&r, MONITOR_DEFAULTTONULL); return h && GetMonitorInfoW(h, &m) && EqualRect(&m.rcMonitor, &r); };
        for (auto i = all.begin(); i != all.end();) { Entry& e = i->second; if (!e.used && (EqualRect(&e.mon, &mon) || all.size() > 16 || !there(e.mon))) i = all.erase(i); else { e.used = false; ++i; } }
    }
    bool Load(const std::wstring& path, COLORREF bg, DESKTOP_WALLPAPER_POSITION pos, Tex& out) {   // false: it cannot be read
        Painter::Canvas k; if (!p.Begin(k, (float)W, (float)H, 1)) return false; k.rt->Clear(D2D1::ColorF(GetRValue(bg) / 255.f, GetGValue(bg) / 255.f, GetBValue(bg) / 255.f));
        ComPtr<IWICBitmapDecoder> de; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICBitmapScaler> sc; ComPtr<IWICFormatConverter> cv; ComPtr<ID2D1Bitmap> bm; UINT w = 0, h = 0; bool ok = path.empty();
        if (!path.empty() && SUCCEEDED(p.wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &de)) && SUCCEEDED(de->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&w, &h)) && w && h) {
            // One picture across all monitors: this one shows its part of it.
            const bool span = pos == DWPOS_SPAN; const int aw = span ? GetSystemMetrics(SM_CXVIRTUALSCREEN) : W, ah = span ? GetSystemMetrics(SM_CYVIRTUALSCREEN) : H, ax = span ? GetSystemMetrics(SM_XVIRTUALSCREEN) - mon.left : 0, ay = span ? GetSystemMetrics(SM_YVIRTUALSCREEN) - mon.top : 0;
            const float fx = (float)aw / w, fy = (float)ah / h; float sx = std::max(fx, fy), sy = sx; if (pos == DWPOS_FIT) sx = sy = std::min(fx, fy); else if (pos == DWPOS_STRETCH) { sx = fx; sy = fy; } else if (pos == DWPOS_CENTER) sx = sy = 1;   // tile: like fill
            const UINT dw2 = std::max(1u, (UINT)std::lround(w * sx)), dh = std::max(1u, (UINT)std::lround(h * sy)); p.wic->CreateBitmapScaler(&sc); p.wic->CreateFormatConverter(&cv);
            if (SUCCEEDED(sc->Initialize(fr.Get(), dw2, dh, WICBitmapInterpolationModeFant)) && SUCCEEDED(cv->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(k.rt->CreateBitmapFromWicBitmap(cv.Get(), nullptr, &bm))) {
                const float x = ax + std::floor((aw - (float)dw2) / 2), y = ay + std::floor((ah - (float)dh) / 2); k.rt->DrawBitmap(bm.Get(), D2D1::RectF(x, y, x + dw2, y + dh), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); ok = true; }
        }
        if (ok) out = p.End(k); return ok && out.srv;
    }
};
static void WorkerMain() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Painter p; if (!p.Init(nullptr)) { Log(L"painter init failed"); return; } RECT mon; { std::lock_guard<std::mutex> k(g_r.setM); mon = g_r.mon; } float S = (mon.bottom - mon.top) / 1440.f; auto wideOf = [&] { return (mon.right - mon.left) / S; }; CardPainter cp{p, S, g_r.t.At(wideOf()).colW}; float gap = g_r.t.colGap, colH = g_r.t.colH;
    Wallpapers wp(p, mon); ComPtr<IVirtualDesktopManager> vdm; CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&vdm));
    auto layoutB = [&] { if (!kWidgets) return; CardSet b = {cp.Clock(), cp.Playing(), cp.Volume()}; LayoutSet(b, S, colH, gap); std::lock_guard<std::mutex> k(g_r.setM); if (g_r.dev.Get() != p.dev) return; g_r.sets[kSetB] = b; g_r.setReady[kSetB] = true; };
    CardPainter sp{p, S, g_r.t.At(wideOf()).pinW};
    // The renderer's device, held here for as long as this thread draws with it. The renderer makes a new one when the
    // monitor it opens on is on another graphics adapter (NewDevice); what was drawn for the old one is then of no use and is
    // drawn again. False: there is none, or it changed again meanwhile.
    ComPtr<ID3D11Device> dev;
    // The helper that takes the pictures of the windows (capture.h), on the same graphics adapter as the device. A new one
    // takes the place of one that has been used, or has gone.
    std::shared_ptr<CapHost> host;
    auto helper = [&] {
        LUID on{}; { ComPtr<IDXGIDevice> x; ComPtr<IDXGIAdapter> a; DXGI_ADAPTER_DESC d{}; if (dev && SUCCEEDED(dev.As(&x)) && SUCCEEDED(x->GetAdapter(&a)) && SUCCEEDED(a->GetDesc(&d))) on = d.AdapterLuid; }
        if (host) host->End(); host = dev ? CapHost::Launch(on) : nullptr; std::lock_guard<std::mutex> l(g_capM); if (g_quit) host = nullptr; g_capHost = host;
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
    auto name = [&](std::vector<WinInfo>& ws, bool hurry) { std::map<HWND, App> now; for (auto& w : ws) { DWORD pid = 0; GetWindowThreadProcessId(w.h, &pid); auto i = apps.find(w.h); App a = i != apps.end() && i->second.pid == pid && (hurry || NowMs() - i->second.at < 3000) ? i->second : App{pid, AppOf(w.h, pid), NowMs()}; w.app = a.name; now[w.h] = std::move(a); } apps = std::move(now); };
    // One pass over all windows. The first after opening makes the cards; the later ones, four times a
    // second, only touch what has changed, so a view at rest draws nothing.
    for (;;) {
        {
            std::unique_lock<std::mutex> l(g_workM); auto due = [&] { return g_quit || g_workGen != seen || g_workSoon; };
            if (g_visible || g_r.open) g_workCv.wait_for(l, std::chrono::milliseconds(NowMs() < g_workHurry ? 40 : 250), due); else g_workCv.wait(l, due);
            if (g_quit) return; seen = g_workGen; g_workSoon = false;
        }
        if (!device()) continue;   // the device first, also with the view down: the old one is let go of now
        {   // the menu of a window has been asked for: before all else, someone waits for it
            std::shared_ptr<Menu> m; { std::lock_guard<std::mutex> l(g_r.setM); m = g_r.menu; } if (m && !m->ready) { FillMenu(p, *m); std::lock_guard<std::mutex> l(g_r.setM); if (g_r.menu == m && g_r.dev.Get() == dev.Get()) { m->ready = true; g_r.poke = true; SetEvent(g_wake); } } }
        if (!g_visible && !g_r.open) { if (host && (host->used || host->Gone())) helper(); continue; }   // the view has closed: its captures end with their process, and the next one waits
        if (!host || host->Gone()) helper();
        { RECT m; { std::lock_guard<std::mutex> l(g_r.setM); m = g_r.mon; } if (!EqualRect(&m, &mon)) { mon = m; wp.On(m); if (const float s = (m.bottom - m.top) / 1440.f; s != S) { S = cp.S = sp.S = s; layoutB(); } } }   // on another monitor than the last time, or it has changed
        { const Places at = g_r.t.At(wideOf()); sp.W = at.pinW; cp.narrow = wideOf() < Places::kWide; if (cp.W != at.colW || gap != g_r.t.colGap || colH != g_r.t.colH) { cp.W = at.colW; gap = g_r.t.colGap; colH = g_r.t.colH; layoutB(); } }   // settings changed since the last opening, or the monitor is of another shape
        DeskList dl; int gen; { std::lock_guard<std::mutex> l(g_desks.m); dl = g_desks.list; gen = g_desks.listGen; } const int n = (int)dl.d.size(); if (!n) continue;
        auto valid = [&] { if (!g_r.open || gen <= g_r.openGen || g_r.dev.Get() != dev.Get() || !EqualRect(&g_r.mon, &mon)) return false; if (const int ig = g_r.instGen; ig && ig != gen) return false; std::lock_guard<std::mutex> l(g_desks.m); return gen == g_desks.listGen; };   // setM held: still the same opening, the same device, the same monitor and the same desktops, and after the first list only one the scene has been laid out for (it wakes this thread then)
        // Start off the render thread. Use the existing desktop texture, including its mip chain.
        if (g_r.wantScreen.exchange(false) && !CapStage::Needed()) {
            auto cap = std::make_shared<WinCap>();
            if (cap->Start(host, nullptr, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, 20, 0, MonitorFromRect(&mon, MONITOR_DEFAULTTONEAREST))) {
                std::lock_guard<std::mutex> l(g_r.setM);
                if (!valid()) continue;
                cap->tex = g_r.desk; cap->srv = g_r.deskSrv; cap->tw = g_r.W; cap->th = g_r.H;
                g_r.screen = std::move(cap);
            }
        }
        std::vector<Renderer::Pin> pins; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; auto& v = g_r.pins; v.erase(std::remove_if(v.begin(), v.end(), [](const Renderer::Pin& k) { DWORD pid = 0; return !IsWindow(k.h) || !GetWindowThreadProcessId(k.h, &pid) || pid != k.pid; }), v.end()); pins = v; }
        auto isPin = [&](HWND h) { return std::any_of(pins.begin(), pins.end(), [&](const Renderer::Pin& k) { return k.h == h; }); };
        const bool alt = g_altView; if (alt) pins.clear();
        auto ws = ListWindows(dl.current, [&](HWND h) { if (alt) return dl.current; GUID id{}; if (vdm && SUCCEEDED(vdm->GetWindowDesktopId(h, &id))) for (int i = 0; i < n; ++i) if (dl.d[i].id == id) return i; return -1; }); const bool stacks = g_r.t.group && !alt;
        if (alt) g_recent.Sort(ws);
        // As in Task View, the windows of this monitor; the pinned ones wherever they are. Places are counted from its corner.
        { const HMONITOR here = MonitorFromRect(&mon, MONITOR_DEFAULTTONEAREST); for (auto& w : ws) { w.here = alt || MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST) == here; OffsetRect(&w.r, -mon.left, -mon.top); } }
        // How often the picture of a window can be halved and still be as sharp as its card can show it. In the grid, and in Alt+Tab, a
        // window leaves its place on the desktop as it is there: not at all. A window on another desktop is also seen in the picture of
        // that desktop, which comes in large when one goes there: once.
        // The cards of a stack are all as high as that of the window in front, so that they lie even and the stack has its shape.
        auto high = [&](const WinInfo& w, int q) {
            if (stacks && !w.app.empty() && !isPin(w.h)) for (auto& o : ws) if (o.here && (o.desk == q || o.desk < 0) && o.app == w.app && !isPin(o.h)) return cp.High(o);
            return cp.High(w);
        };
        auto halves = [&](const WinInfo& w) {
            if (g_r.grid || alt) return 0; const float wide = (float)(w.r.right - w.r.left); int k = 0; if (wide > 0) for (const float need = cp.Seen(w, high(w, w.desk < 0 ? dl.current : w.desk)) * S * 1.08f; k < 3 && wide / float(2 << k) >= need; ) ++k;   // a card under the mouse is a little larger, and so is the side of the column that comes closer
            return w.desk == dl.current || w.desk < 0 || isPin(w.h) ? k : std::min(k, 1);
        };
        auto halvesOf = [&](HWND h) { for (auto& w : ws) if (w.h == h) return halves(w); return 0; };
        if (stacks) { bool hurry; { std::lock_guard<std::mutex> l(g_r.setM); hurry = !g_r.setReady[std::clamp(dl.current, 0, n - 1)]; } name(ws, hurry); }
        auto known = [&](HWND h) { return std::any_of(ws.begin(), ws.end(), [&](const WinInfo& w) { return w.h == h; }); };
        // Brings one set of cards in line with the windows it should show. False: the view has closed.
        auto sync = [&](int q, const std::vector<const WinInfo*>& mine, bool bare = false) {
            CardSet old; bool fresh; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) return false; fresh = !g_r.setReady[q] || g_r.setGen[q] != gen; old = g_r.sets[q]; }   // fresh with cards: the desktops changed while the view is up, and these stayed
            Tex lab, wall; if (fresh && q != kSetPin) { const float nw = g_r.t.NameW(n, wideOf()); lab = cp.Label(dl.d[q].name.empty() ? (nw < 76 && wideOf() < Places::kWide ? L"" : TR(L"桌面 ", L"Desktop ")) + std::to_wstring(q + 1) : dl.d[q].name, nw);   // only its number, where there is no room for more
                wall = wp.Get(dl.d[q].wallpaper); }
            std::vector<std::shared_ptr<Card>> now(mine.size()); for (size_t i = 0; i < mine.size(); ++i) { const WinInfo& w = *mine[i]; for (auto& o : old) if (o->hwnd == w.h) now[i] = o; if (!now[i] || (now[i]->bare && !bare) || now[i]->title != w.title || now[i]->minimized != w.minimized || std::fabs(now[i]->ga - cp.Aspect(w)) > .01f || now[i]->w != (q == kSetPin ? sp : cp).W * S || (q != kSetPin && now[i]->h != high(w, q) * S)) now[i] = q == kSetPin ? sp.Small(w, bare) : cp.Window(w, high(w, q), bare); }   // also when its window has another shape now
            std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) return false; CardSet v; std::vector<bool> used(mine.size()); bool change = fresh;
            for (auto& o : old) {
                size_t i = 0; while (i < mine.size() && mine[i]->h != o->hwnd) ++i;
                if (i < mine.size()) { auto& c = now[i]; used[i] = true; c->missing = 0; if (c != o) { change = true; c->in = o->in; c->hover = o->hover; c->hot[0] = o->hot[0]; c->hot[1] = o->hot[1]; c->pos = o->pos; c->placed = o->placed; c->delay = o->delay; c->want = o->want; c->dim = o->dim; c->closeAt = o->closeAt; c->stuck = o->stuck; c->pinned = o->pinned; c->gx = o->gx; c->gy = o->gy; c->gw = o->gw; c->gplaced = o->gplaced; c->gi = o->gi; c->rdy = o->rdy; c->Follow(*o); if (c->minimized == o->minimized) { c->cap = o->cap; c->next = o->next; c->capT = o->capT; c->capTried = o->capTried; c->fade = o->fade; } } v.push_back(c); continue; }
                // Gone from the list. A window may drop out for a moment while desktops are being switched.
                if (!known(o->hwnd) && IsWindow(o->hwnd) && IsWindowVisible(o->hwnd)) { if (!o->missing) o->missing = NowMs(); if (NowMs() - o->missing < 600) { v.push_back(o); continue; } }
                change = true; if (o->want && o->in.x > .05f) { o->want = false; o->pos.x -= g_r.scroll[q].x; o->pos.v = 0; o->pos.target = o->pos.x; g_r.sets[kSetGone].push_back(o); }
            }
            CardSet add; for (size_t i = 0; i < mine.size(); ++i) if (!used[i]) { add.push_back(now[i]); change = true; } v.insert(q == kSetPin ? v.end() : v.begin(), add.begin(), add.end());   // new windows are on top
            for (size_t i = 0; i < mine.size(); ++i) { Card& c = *now[i]; const WinInfo& w = *mine[i]; const bool pd = q != kSetPin && isPin(w.h); if (pd != c.pinned) { c.pinned = pd; change = true; } if (!EqualRect(&c.rect, &w.r) || c.maximized != w.maximized || c.z != (int)i) { c.rect = w.r; c.maximized = w.maximized; c.z = (int)i; if (q < kMaxDesks) g_r.pic[q].stale = true; } c.desk = w.desk; if (c.app != w.app) { c.app = w.app; change = true; } }
            for (auto& c : v) if (c->closeAt && !c->stuck && NowMs() - c->closeAt > 2500) { c->stuck = true; c->closeAt = 0; change = true; }
            if (alt) { CardSet ordered = now; for (auto& c : v) if (c->missing) ordered.push_back(c); if (ordered != v) change = true; v = std::move(ordered); }
            for (auto& c : v) g_r.Rate(*c); Stack(v, stacks); LayoutSet(v, S, g_r.ColH(), q == kSetPin ? kPinGap : gap); g_r.sets[q] = v; auto& sc = g_r.scroll[q]; sc.target = std::clamp(sc.target, 0.f, g_r.MaxScroll(q));
            if (fresh) { g_r.setReady[q] = true; g_r.setGen[q] = gen; if (q != kSetPin) { g_r.label[q] = lab; g_r.wall[q] = wall; } }
            if (change) { if (q < kMaxDesks) g_r.pic[q].stale = true; g_r.poke = true; SetEvent(g_wake); } return true;
        };
        bool ok = true; const int cur = std::clamp(dl.current, 0, n - 1);
        auto of = [&](int q) { std::vector<const WinInfo*> mine; for (auto& w : ws) if (w.here && (w.desk == q || w.desk < 0) && mine.size() < kMaxWins) mine.push_back(&w); return mine; };
        auto pinned = [&] { std::vector<const WinInfo*> ps; for (auto& a : pins) for (auto& w : ws) if (w.h == a.h) ps.push_back(&w); return ps; };
        // The grid layout and Alt+Tab show the windows themselves: they leave the desktop the moment it is known where they are. So that
        // comes first, with nothing drawn; then their pictures are asked for, those in front first; and their names come last.
        // When Alt is let go of, the choice waits for that first list only. Alt+Tab has the names before the pictures: one looks for a window by them, and starting 20 captures took up to 0.8 s in a virtual machine.
        std::map<HWND, std::shared_ptr<WinCap>> early;
        if (g_r.grid) { bool first, icons; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; first = !g_r.setReady[cur]; icons = !alt && !g_r.iconTried; if (icons) g_r.iconTried = true; }
            if (first && !(sync(cur, of(cur), true) && sync(kSetPin, pinned(), true))) continue;
            // The desktop itself, for what the windows leave behind: the window that holds the wallpaper and the icons. Alt+Tab leaves the picture behind as it is.
            if (icons) if (HWND pm = FindWindowW(L"Progman", nullptr)) { RECT pr{}; auto cap = std::make_shared<WinCap>();
                if (GetWindowRect(pm, &pr) && cap->Start(host, pm, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, 100)) { OffsetRect(&pr, -mon.left, -mon.top); std::lock_guard<std::mutex> l(g_r.setM); if (valid()) { g_r.iconCap = cap; g_r.iconAt = pr; g_r.poke = true; SetEvent(g_wake); } } }
            if (first && !alt) for (auto& w : ws) if ((w.here || isPin(w.h)) && (w.desk == cur || w.desk < 0) && !w.minimized && early.size() < kMaxWins) { auto cap = std::make_shared<WinCap>(); if (!cap->Start(host, w.h, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, g_r.t.cardMs, halves(w))) continue;
                early[w.h] = cap; std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) break; for (int q : {cur, (int)kSetPin}) for (auto& c : g_r.sets[q]) if (c->hwnd == w.h && !c->minimized && !c->cap) c->cap = cap; } }   // each is seen as soon as it is there
        for (int k = 0; k < n && ok; ++k) {   // the current desktop first, its cards are on show
            const int q = k == 0 ? cur : k <= cur ? k - 1 : k; ok = sync(q, of(q));
            if (k == 0 && ok) ok = sync(kSetPin, pinned());
        }
        if (!ok) continue; wp.Prune();
        if (g_closing) continue;   // no new window captures on the way out
        // Live pictures: one capture a window, shared by all its cards.
        std::vector<HWND> need; bool got = false; auto each = [&](auto f) { for (int k = 0; k <= n; ++k) for (auto& c : g_r.sets[k == 0 ? cur : k == 1 ? (int)kSetPin : k - 1 <= cur ? k - 2 : k - 1]) f(*c); };
        { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; std::map<HWND, std::shared_ptr<WinCap>> have = early; for (auto& c : g_r.sets[kSetGone]) if (c->cap && !c->minimized) have[c->hwnd] = c->cap;   // also of a window that has just been moved to another desktop
          each([&](Card& c) { if (c.minimized) c.cap = c.next = nullptr; else if (c.cap) have[c.hwnd] = c.cap; });
          each([&](Card& c) { if (c.minimized || c.cap || !c.hwnd) return; auto i = have.find(c.hwnd); if (i != have.end()) { c.cap = i->second; got |= c.cap->srv != nullptr; } else if (!c.capTried && std::find(need.begin(), need.end(), c.hwnd) == need.end()) need.push_back(c.hwnd); }); if (got) for (int q = 0; q < n; ++q) g_r.pic[q].stale = true; }   // no new picture may come of a window that stands still
        for (HWND h : need) {
            { std::lock_guard<std::mutex> l(g_workM); if (g_quit || g_workGen != seen) break; } auto cap = std::make_shared<WinCap>(); const bool good = cap->Start(host, h, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, g_r.t.cardMs, halvesOf(h));
            std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) break; each([&](Card& c) { if (c.hwnd == h && !c.minimized && !c.cap) { c.capTried = true; if (good) c.cap = cap; } });
        }
        // One that is too small by now, as after a change to the grid, is asked for again, and so is one as large as its window that need not
        // be. The picture there is stays until the new one is there. One that is a little too large stays: it does no harm.
        std::map<HWND, int> other; { std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) continue; each([&](Card& c) { if (!c.cap || !c.cap->srv || c.minimized || c.next || !known(c.hwnd)) return; const int is = c.cap->Half(), be = halvesOf(c.hwnd); if (be < is || (!is && be)) other[c.hwnd] = be; }); }
        for (auto& [h, half] : other) {
            { std::lock_guard<std::mutex> l(g_workM); if (g_quit || g_workGen != seen) break; } auto cap = std::make_shared<WinCap>(); if (!cap->Start(host, h, g_r.fmt == DXGI_FORMAT_R16G16B16A16_FLOAT, g_r.t.cardMs, half)) continue;
            std::lock_guard<std::mutex> l(g_r.setM); if (!valid()) break; each([&](Card& c) { if (c.hwnd == h && c.cap && !c.minimized) c.next = cap; });
        }
    }
}
