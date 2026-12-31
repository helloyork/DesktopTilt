// Self-measurement. --bench: latency, frame pacing, load. --shots: key frames as PNG.
// --desks: virtual desktop switching, needs two desktops or more.
// --pointer: is the mouse pointer missing from the preview, as it should be.
// --align: is the first / last frame identical to the screen, seen from outside.
#pragma once
static std::wstring ArgAfter(const std::wstring& a, const wchar_t* k) { size_t i = a.find(k); if (i == std::wstring::npos) return L""; i = a.find_first_not_of(L' ', i + wcslen(k)); if (i == std::wstring::npos) return L""; return a.substr(i, a.find(L' ', i) - i); }
static double IdleSec() { LASTINPUTINFO l{sizeof l}; GetLastInputInfo(&l); return (GetTickCount() - l.dwTime) / 1000.0; }
static DWORD g_lastPress = 0;
static bool UserActive() { LASTINPUTINFO l{sizeof l}; GetLastInputInfo(&l); return g_lastPress && (int)(l.dwTime - g_lastPress) > 60; }   // input that is not ours
static void Press(UINT mod, UINT key) {
    if (UserActive()) { Log(L"someone is using the computer, test stopped"); g_quit = true; Post(CMD_ABORT); Sleep(200); TerminateProcess(GetCurrentProcess(), 3); }
    INPUT in[10]{}; int n = 0; auto k = [&](WORD v, bool up) { in[n].type = INPUT_KEYBOARD; in[n].ki.wVk = v; in[n].ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; ++n; };
    if (mod & MOD_WIN) k(VK_LWIN, false); if (mod & MOD_CONTROL) k(VK_CONTROL, false); if (mod & MOD_ALT) k(VK_MENU, false); if (mod & MOD_SHIFT) k(VK_SHIFT, false); const int c = n; k((WORD)key, false); k((WORD)key, true); if (mod & MOD_SHIFT) k(VK_SHIFT, true); if (mod & MOD_ALT) k(VK_MENU, true); if (mod & MOD_CONTROL) k(VK_CONTROL, true); if (mod & MOD_WIN) k(VK_LWIN, true);
    SendInput(c, in, sizeof(INPUT)); g_injectAt = NowMs(); SendInput(n - c, in + c, sizeof(INPUT)); g_lastPress = GetTickCount();
}
static bool WaitVis(bool v, int ms) { for (int i = 0; i < ms / 5; ++i) { if (g_visible == v) return true; Sleep(5); } return g_visible == v; }
static double Pct(std::vector<double> v, double q) { if (v.empty()) return -1; std::sort(v.begin(), v.end()); return v[std::min(v.size() - 1, (size_t)(q * v.size()))]; }
struct Pdh { PDH_HQUERY q{}; PDH_HCOUNTER c{}; Pdh() { PdhOpenQueryW(nullptr, 0, &q); PdhAddEnglishCounterW(q, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &c); PdhCollectQueryData(q); }
    void Read(double& mine, double& dwm, double& all) { mine = dwm = all = 0; PdhCollectQueryData(q); DWORD sz = 0, n = 0; PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &n, nullptr); std::vector<char> b(sz + 16); auto* it = (PDH_FMT_COUNTERVALUE_ITEM_W*)b.data(); if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &n, it)) return; HWND d = FindWindowW(L"Dwm", nullptr); DWORD dp = 0; if (d) GetWindowThreadProcessId(d, &dp); wchar_t me[32], dw[32]; swprintf_s(me, L"pid_%lu_", GetCurrentProcessId()); swprintf_s(dw, L"pid_%lu_", dp); for (DWORD i = 0; i < n; ++i) { const double v = it[i].FmtValue.doubleValue; all += v; if (wcsstr(it[i].szName, me)) mine += v; if (dp && wcsstr(it[i].szName, dw)) dwm += v; } } };
static double CpuMs() { FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u); return ((double(k.dwHighDateTime) * 4294967296.0 + k.dwLowDateTime) + (double(u.dwHighDateTime) * 4294967296.0 + u.dwLowDateTime)) / 1e4; }

static void Bench(FILE* o) {
    auto cycle = [&](int openMs, int backMs) { Press(g_hkMod, g_hkKey); if (!WaitVis(true, 2000)) { fprintf(o, "did not open\n"); return; } Sleep(openMs); if (backMs) { Press(g_hkMod, g_hkKey); Sleep(backMs); Press(g_hkMod, g_hkKey); Sleep(900); } Press(g_hkMod, g_hkKey); WaitVis(false, 4000); Sleep(350); };
    for (int i = 0; i < 6; ++i) cycle(1000, 0); const size_t plain = g_sessions.size(); for (int i = 0; i < 4; ++i) cycle(120 + 50 * i, 90 + 40 * i); Press(g_hkMod, g_hkKey); WaitVis(true, 2000); Sleep(700); for (int i = 0; i < 6; ++i) { Post(CMD_DESK, (i + 1) % g_r.deskN); Sleep(i < 3 ? 600 : 170); } if (kWidgets) { Post(CMD_LAYOUT); Sleep(700); Post(CMD_LAYOUT); Sleep(200); Post(CMD_LAYOUT); Sleep(700); Post(CMD_LAYOUT); Sleep(500); } Press(g_hkMod, g_hkKey); WaitVis(false, 4000); Sleep(300);
    std::vector<double> lat, disp, iv, cpu, gpu; long shown = 0, missed = 0, frames = 0; { std::lock_guard<std::mutex> l(g_sessM); size_t si = 0;
        for (auto& s : g_sessions) { ++si; if (s.inject > 0) { lat.push_back(s.firstPresent - s.inject); for (auto& r : s.s) if (r.id >= s.firstId) { disp.push_back(r.sync - s.inject); break; } }
            for (size_t i = 1; i < s.f.size(); ++i) if (s.f[i].anim && !s.f[i].gap && s.f[i - 1].anim) iv.push_back(s.f[i].start - s.f[i - 1].start), ++frames; for (auto& f : s.f) cpu.push_back(f.cpu); for (float g : s.gpu) gpu.push_back(g);
            UINT a0 = 0, a1 = 0; for (auto& f : s.f) if (f.anim) { if (!a0) a0 = f.id; a1 = f.id; } for (size_t i = 1; i < s.s.size(); ++i) { auto &x = s.s[i - 1], &y = s.s[i]; if (y.id != x.id + 1 || x.id < a0 || y.id > a1) continue; bool an = false; for (auto& f : s.f) if (f.id == y.id) an = f.anim && !f.gap; if (!an) continue; ++shown; if (y.refresh > x.refresh + 1) missed += y.refresh - x.refresh - 1; }
            fprintf(o, "  cycle %zu%s: inject->present %.1f  hotkey->dup %.1f ->captured %.1f ->present %.1f ->shown %.1f ms, %zu frames\n", si, si <= plain ? "" : " (interrupted / switching)", s.inject ? s.firstPresent - s.inject : -1, s.dupReady - s.hotkey, s.captured - s.hotkey, s.firstPresent - s.hotkey, s.shown - s.hotkey, s.f.size()); } }
    { FILE* c = nullptr; if (!_wfopen_s(&c, (ExeDir() + L"bench-frames.csv").c_str(), L"w") && c) { fprintf(c, "cycle,start,cpu,p,anim\n"); int n = 0; for (auto& s : g_sessions) { ++n; for (auto& f : s.f) fprintf(c, "%d,%.3f,%.3f,%.6f,%d\n", n, f.start - s.hotkey, f.cpu, f.p, f.anim); } fclose(c); } }
    fprintf(o, "output %dx%d %.2f Hz, desktop format %d, hdr %d, sdr white %.2f\n", g_r.W, g_r.H, 1000 / g_r.period, (int)g_r.fmt, g_r.hdr, g_r.white);
    fprintf(o, "key injected -> first Present returned: median %.1f max %.1f ms (n=%zu)\nkey injected -> first frame scanned out (DXGI statistics): median %.1f max %.1f ms (n=%zu)\n", Pct(lat, .5), Pct(lat, 1), lat.size(), Pct(disp, .5), Pct(disp, 1), disp.size());
    fprintf(o, "animated frames %ld: interval median %.3f p99 %.3f max %.3f ms (refresh %.3f), later than 1.5 refreshes %d\nDXGI: %ld consecutive presents with statistics, missed refreshes %ld\n", frames, Pct(iv, .5), Pct(iv, .99), Pct(iv, 1), g_r.period, (int)std::count_if(iv.begin(), iv.end(), [](double d) { return d > 1.5 * g_r.period; }), shown, missed);
    fprintf(o, "render thread work per frame: median %.2f p99 %.2f ms; GPU per frame: median %.3f p99 %.3f ms\n", Pct(cpu, .5), Pct(cpu, .99), Pct(gpu, .5), Pct(gpu, .99)); fflush(o);
    auto load = [&](const char* n, int sec) { Pdh p; Sleep(200); double a, b, c; p.Read(a, b, c); const double c0 = CpuMs(), t0 = NowMs(); double sa = 0, sb = 0, sc = 0; for (int i = 0; i < sec; ++i) { Sleep(1000); p.Read(a, b, c); sa += a; sb += b; sc += c; } SYSTEM_INFO si; GetSystemInfo(&si); const double one = (CpuMs() - c0) / (NowMs() - t0) * 100; fprintf(o, "%s: CPU %.2f%% of one core (%.3f%% of the machine), GPU 3D: this process %.2f%%, dwm %.2f%%, everything %.2f%%\n", n, one, one / si.dwNumberOfProcessors, sa / sec, sb / sec, sc / sec); fflush(o); };
    load("hidden", 4); Press(g_hkMod, g_hkKey); WaitVis(true, 2000); Sleep(1800); size_t f0 = g_r.sess.f.size(); load("stepped back, layout A", 5); fprintf(o, "  frames drawn while settled: %zu in ~5.2 s\n", g_r.sess.f.size() - f0); if (kWidgets) { Post(CMD_LAYOUT); Sleep(1500); f0 = g_r.sess.f.size(); load("stepped back, layout B", 5); fprintf(o, "  frames drawn while settled: %zu in ~5.2 s\n", g_r.sess.f.size() - f0); Post(CMD_LAYOUT); Sleep(600); } Press(0, VK_ESCAPE); fprintf(o, "Esc closes: %s\n", WaitVis(false, 4000) ? "yes" : "NO");
}
static void Shots(const std::wstring& dir) {   // the render thread saves the frame it is about to present
    CreateDirectoryW(dir.c_str(), nullptr); auto dump = [&](const std::wstring& n) { { std::lock_guard<std::mutex> l(g_r.setM); g_r.dumpNext = dir + L"\\" + n + L".png"; } g_r.dirty = true; SetEvent(g_wake); for (int i = 0; i < 400 && !g_r.dumpNext.empty(); ++i) Sleep(5); Sleep(30); };
    auto at = [&](float p, bool up) { for (int i = 0; i < 4000; ++i) { const float x = g_r.main.x; if (up ? x >= p : x <= p) return; Sleep(1); } }; const float ke = g_r.t.enter, kx = g_r.t.exit; g_r.t.enter = 2500; g_r.t.exit = 2500;
    Press(g_hkMod, g_hkKey); WaitVis(true, 3000); at(.12f, true); dump(L"A1-enter-12"); at(.45f, true); dump(L"A2-enter-45"); at(.8f, true); dump(L"A3-enter-80"); at(.9999f, true); Sleep(1500); dump(L"A4-settled"); g_mx = (int)(g_r.W * .87f); g_my = (int)(g_r.H * .42f); SetEvent(g_wake); Sleep(400); dump(L"A5-hover"); g_mx = -1; Post(CMD_DESK, 1); Sleep(110); dump(L"A6-switching"); Sleep(1300); dump(L"A7-desktop2"); Post(CMD_DESK, 0); Sleep(1200);
    Post(CMD_CLOSE); at(.5f, false); dump(L"A8-exit-50"); WaitVis(false, 6000); Sleep(300); if (kWidgets) { Post(CMD_TOGGLE); WaitVis(true, 3000); Post(CMD_LAYOUT); at(.45f, true); dump(L"B1-enter-45"); at(.9999f, true); Sleep(1500); dump(L"B2-settled"); Post(CMD_LAYOUT); Sleep(130); dump(L"B3-to-A"); Sleep(900); } Post(CMD_CLOSE); WaitVis(false, 4000); Sleep(300);
    // The grid layout: opened in it, a window chosen with the keys, to the tilt layout and back while up, another desktop, and home.
    const bool g0 = g_r.grid; g_r.grid = true; Post(CMD_TOGGLE); WaitVis(true, 3000); at(.004f, true); dump(L"G0-enter-0"); at(.1f, true); dump(L"G1-enter-10"); at(.3f, true); dump(L"G2-enter-30"); at(.6f, true); dump(L"G3-enter-60"); at(.9999f, true); Sleep(1500); dump(L"G4-settled");
    if (g_r.gMax > 0) { Post(CMD_WHEEL, -360); Sleep(800); dump(L"G4b-scrolled"); for (int i = 0; i < 3; ++i) { Post(CMD_NAV, 1); Sleep(150); } Sleep(600); dump(L"G4c-chosen-below"); Post(CMD_WHEEL, 2400); Post(CMD_NAV, -3); Sleep(800); }   // more rows than there is room for
    Post(CMD_NAV, 1); Sleep(200); Post(CMD_SIDE, 1); Sleep(500); dump(L"G5-chosen"); Post(CMD_LAYOUT); Sleep(600); dump(L"G6-to-tilt"); Sleep(2600); dump(L"G7-tilt"); Post(CMD_LAYOUT); Sleep(600); dump(L"G8-to-grid"); Sleep(2600);
    // Arranged by place: on the way there, at rest, one chosen with the keys, and the flight home and out again.
    { const bool p0 = g_r.place; auto arrange = [](bool by) { { std::lock_guard<std::mutex> l(g_r.setM); g_r.place = by; g_r.spotDesk = -1; g_r.spotKey.clear(); g_r.spots.clear(); } g_r.poke = true; SetEvent(g_wake); }; arrange(false); Sleep(900); arrange(true); Sleep(130); dump(L"P1-to-place"); Sleep(1500); dump(L"P2-place"); Post(CMD_NAV, 1); Sleep(150); Post(CMD_SIDE, 1); Sleep(600); dump(L"P3-chosen");
      Post(CMD_CLOSE); at(.5f, false); dump(L"P4-exit-50"); at(.006f, false); dump(L"P5-exit-0"); WaitVis(false, 6000); Sleep(300); Post(CMD_TOGGLE); WaitVis(true, 3000); at(.004f, true); dump(L"P6-enter-0"); at(.3f, true); dump(L"P7-enter-30"); at(.9999f, true); Sleep(1500); dump(L"P8-settled"); arrange(p0); Sleep(1200); }
    if (g_r.deskN > 1) { Post(CMD_STEP, 1); Sleep(160); dump(L"G9-switching"); Sleep(1500); dump(L"G10-desktop2"); Post(CMD_STEP, -1); Sleep(1500); }
    Post(CMD_CLOSE); at(.5f, false); dump(L"G11-exit-50"); at(.1f, false); dump(L"G12-exit-10"); at(.006f, false); dump(L"G13-exit-0"); WaitVis(false, 6000); g_r.t.enter = ke; g_r.t.exit = kx;
    g_r.grid = g0; g_layoutSave = g0 ? 1 : 0; for (int i = 0; i < 40 && g_layoutSave >= 0; ++i) Sleep(50); Sleep(300);   // the settings file is as it was before this leaves
}
struct Grab { Renderer r; std::vector<uint8_t> px; int w = 0, h = 0; DXGI_FORMAT f{}; 
    bool Take() { if (!r.dev && !r.Init()) return false; if (!r.out || FAILED(r.out->DuplicateOutput1(r.dev.Get(), 0, 2, std::array<DXGI_FORMAT, 2>{DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM}.data(), &r.dup))) return false; bool ok = false; for (int i = 0; i < 20 && !ok; ++i) { DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> s; if (FAILED(r.dup->AcquireNextFrame(100, &fi, &s))) continue; if (fi.LastPresentTime.QuadPart) { ComPtr<ID3D11Texture2D> t; s.As(&t); px = r.Read(t.Get(), w, h, f); ok = !px.empty(); } r.dup->ReleaseFrame(); } r.dup.Reset(); return ok; } };
static void Diff(FILE* o, const char* n, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int w, int h, DXGI_FORMAT f) {
    if (a.size() != b.size() || a.empty()) { fprintf(o, "%s: size mismatch %zu %zu\n", n, a.size(), b.size()); return; } const int bpp = f == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4; size_t c = 0; int x0 = w, y0 = h, x1 = -1, y1 = -1, mx = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const uint8_t *p = &a[(size_t(y) * w + x) * bpp], *q = &b[(size_t(y) * w + x) * bpp]; int d = 0; if (bpp == 4) for (int k = 0; k < 3; ++k) d = std::max(d, std::abs(p[k] - q[k])); else for (int k = 0; k < 3; ++k) d = std::max(d, std::abs(((int16_t*)p)[k] - ((int16_t*)q)[k])); if (d) { ++c; mx = std::max(mx, d); x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } }
    fprintf(o, "%s: %zu of %d pixels differ, max %d", n, c, w * h, mx); if (c) fprintf(o, ", inside (%d,%d)-(%d,%d)", x0, y0, x1, y1); fprintf(o, "\n"); fflush(o);
}
static void Align(FILE* o) {
    // The overlay is visible to capture in this mode and shows a still, so another duplication sees
    // exactly what the monitor gets.
    Grab g; if (!g.Take()) { fprintf(o, "grab failed\n"); return; } auto a0 = g.px; Sleep(120); g.Take(); Diff(o, "control: screen vs itself 120 ms later", a0, g.px, g.w, g.h, g.f); a0 = g.px;
    g_hold = 1; Post(CMD_TOGGLE); WaitVis(true, 3000); Sleep(200); g.Take(); Diff(o, "first frame vs screen before", a0, g.px, g.w, g.h, g.f); g_hold = 0; Sleep(1300); g.Take(); Diff(o, "(sanity) stepped back vs screen", a0, g.px, g.w, g.h, g.f);
    g_hold = 2; Post(CMD_CLOSE); Sleep(1500); g.Take(); auto e = g.px; Diff(o, "last frame vs screen before", a0, e, g.w, g.h, g.f); g_hold = 0; SetEvent(g_wake); WaitVis(false, 3000); Sleep(200); g.Take(); Diff(o, "after hiding vs last frame", e, g.px, g.w, g.h, g.f);
}
static void AlignLive(FILE* o) {   // normal mode: is the live picture that lands still what the screen was
    struct {   // through GDI: a process can have only one duplication of a display, and that is the view's
        std::vector<uint8_t> px; int w = 0, h = 0; const DXGI_FORMAT f = DXGI_FORMAT_B8G8R8A8_UNORM;
        bool Take() { MONITORINFO m{sizeof m}; std::vector<uint32_t> b; px.clear(); if (!GetMonitorInfoW(MonitorFromPoint(OpenAt(), MONITOR_DEFAULTTOPRIMARY), &m) || !ScreenBits(m.rcMonitor, b)) return false; w = m.rcMonitor.right - m.rcMonitor.left; h = m.rcMonitor.bottom - m.rcMonitor.top; px.assign((uint8_t*)b.data(), (uint8_t*)(b.data() + b.size())); return true; }
    } g; if (!g.Take()) { fprintf(o, "grab failed\n"); return; } auto a0 = g.px; g_hold = 1; Post(CMD_TOGGLE); WaitVis(true, 3000); Sleep(300); g.Take(); Diff(o, "live: capture with overlay up vs before", a0, g.px, g.w, g.h, g.f); g_hold = 0; Sleep(900); g_hold = 2; Post(CMD_CLOSE); Sleep(1300); g.Take(); Diff(o, "live: capture under the last frame vs before", a0, g.px, g.w, g.h, g.f); auto e = g.px; g_hold = 0; SetEvent(g_wake); WaitVis(false, 3000); Sleep(200); g.Take(); Diff(o, "live: after hiding vs under the last frame", e, g.px, g.w, g.h, g.f);
}
// Is the mouse pointer painted into the captured desktop? Moves it between two places and compares
// the picture around each with and without it there.
static void PointerTest(FILE* o, const std::wstring& dir) {
    POINT old; GetCursorPos(&old); Post(CMD_TOGGLE); if (!WaitVis(true, 3000)) { fprintf(o, "FAIL: did not open\n"); return; } Sleep(1500); const int W = g_r.W, H = g_r.H; const POINT a{W * 3 / 10, H * 4 / 10}, b{W * 5 / 10, H * 6 / 10};
    auto grab = [&](POINT p) { for (int k = 8; k >= 0; --k) { INPUT in{INPUT_MOUSE}; in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE; in.mi.dx = (p.x + k * 6) * 65536 / W + 1; in.mi.dy = (p.y + k * 3) * 65536 / H + 1; SendInput(1, &in, sizeof in); Sleep(12); } Sleep(300); int w, h; DXGI_FORMAT f; return g_r.Read(g_r.desk.Get(), w, h, f); };
    auto differ = [&](const std::vector<uint8_t>& x, const std::vector<uint8_t>& y, POINT p) { int n = 0; const size_t bpp = x.size() / (size_t(W) * H); for (int j = p.y - 40; j < p.y + 40; ++j) for (int i = p.x - 40; i < p.x + 40; ++i) n += memcmp(&x[(size_t(j) * W + i) * bpp], &y[(size_t(j) * W + i) * bpp], bpp) != 0; return n; };
    g_r.ptrApart = g_r.ptrBaked = 0; const auto x = grab(a), y = grab(b), z = grab(a); if (x.empty() || y.empty() || z.empty()) { fprintf(o, "FAIL: no picture\n"); return; }
    const int still = differ(x, z, a) + differ(x, z, b), moved = differ(x, y, a) + differ(x, y, b); CURSORINFO ci{sizeof ci}; GetCursorInfo(&ci);
    fprintf(o, "%s: pointer in the preview: %d pixels follow it (%d change by themselves); updates apart %d, not %d; system pointer %s\n", moved > still + 20 || (g_ownPtr && ci.hCursor) ? "FAIL" : "ok  ", moved, still, g_r.ptrApart, g_r.ptrBaked, ci.hCursor ? "shown" : "none");
    fprintf(o, "our pointer: %dx%d, hot spot %d,%d, at %u dpi\n", g_r.ptr[0].w, g_r.ptr[0].h, g_r.ptr[0].hx, g_r.ptr[0].hy, g_r.ptrDpi);
    { std::vector<double> iv; const size_t f0 = g_r.sess.f.size(); const double t0 = NowMs(); for (int k = 0; k < 200; ++k) { INPUT in{INPUT_MOUSE}; in.mi.dwFlags = MOUSEEVENTF_MOVE; in.mi.dx = k % 100 < 50 ? 3 : -3; SendInput(1, &in, sizeof in); Sleep(4); } const size_t n = g_r.sess.f.size() - f0; fprintf(o, "while the mouse moves: %.0f frames a second (refresh %.0f)\n", n * 1000 / (NowMs() - t0), 1000 / g_r.period); }
    if (!dir.empty()) { CreateDirectoryW(dir.c_str(), nullptr); { std::lock_guard<std::mutex> l(g_r.setM); g_r.dumpNext = dir + L"\\pointer.png"; } g_r.dirty = true; SetEvent(g_wake); Sleep(1500); }
    Post(CMD_CLOSE); WaitVis(false, 4000); Sleep(300); ci = {sizeof ci}; GetCursorInfo(&ci); fprintf(o, "%s: the system pointer is back afterwards (flags %lu, %d)\n", ci.hCursor ? "ok  " : "FAIL", ci.flags, ci.hCursor != nullptr); SetCursorPos(old.x, old.y);
}
static int RealDesk() { VDesk v; DeskList l; return v.List(l) ? l.current : -1; }   // asks the shell, not the renderer
static void DeskTest(FILE* o, const std::wstring& dir, bool slidesOnly) {
    int bad = 0; auto check = [&](const char* n, bool ok) { fprintf(o, "%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; fflush(o); };
    auto until = [&](auto f, int ms) { const double s = NowMs(); while (NowMs() - s < ms) { if (f()) return true; Sleep(1); } return (bool)f(); };
    auto shot = [&](const wchar_t* n) { if (dir.empty()) return; CreateDirectoryW(dir.c_str(), nullptr); { std::lock_guard<std::mutex> l(g_r.setM); g_r.dumpNext = dir + L"\\" + n + L".png"; } g_r.dirty = true; SetEvent(g_wake); until([] { return g_r.dumpNext.empty(); }, 3000); };
    const int home = RealDesk(); Post(CMD_TOGGLE); check("opens", WaitVis(true, 3000)); Sleep(1500); const int n = g_r.deskN; fprintf(o, "%d desktops, on %d\n", n, home + 1); check("starts on the real desktop", g_r.live == home); shot(L"1-open");
    if (n < 2) { Post(CMD_CLOSE); check("closes", WaitVis(false, 4000)); return; }
    if (g_testHangDesks) { Post(CMD_DESK, (home + 1) % n); Sleep(50); check("a hung shell: gives up and stays", g_r.live < 0 && until([&] { return g_r.live == home; }, 2500)); Post(CMD_CLOSE); check("closes", WaitVis(false, 4000)); return; }
    if (slidesOnly) {   // exercise the two existing desktops without changing their contents
        if (home < 0 || home >= n) { Post(CMD_CLOSE); return; }
        const int other = (home + 1) % n;
        for (int to : {other, home, other, home}) {
            Post(CMD_DESK, to);
            check("live on requested desktop", until([&] { return g_r.live == to; }, 2500) && RealDesk() == to);
            Sleep(1450);
        }
        Post(CMD_DESK, other); Sleep(90); Post(CMD_DESK, home); Sleep(30); Post(CMD_CLOSE);
        check("reversal and early close", WaitVis(false, 4000) && RealDesk() == home);
        if (!until([] { std::lock_guard<std::mutex> l(g_sessM); return !g_sessions.empty(); }, 3000)) { check("session saved", false); return; }
        std::lock_guard<std::mutex> l(g_sessM);
        const auto& session = g_sessions.front(); const auto& f = session.f;
        check("all switches recorded", session.switches.size() >= 4);
        int nsw = 0;
        for (const auto& s : session.switches) {
            if (s.frame >= f.size()) { check("live frame presented", false); continue; }
            const double at = f[s.frame].present; double active = 0, all = 0; std::vector<double> recovery;
            for (size_t i = 1; i < f.size() && f[i - 1].present < at + 1300; ++i) {
                const auto& a = f[i - 1]; const auto& b = f[i]; if (b.present <= s.start) continue;
                const double dt = b.present - a.present;
                if (i >= s.frame) all = std::max(all, dt);   // includes intentional rests
                if (!a.anim || !b.anim || b.gap) continue;
                active = std::max(active, dt);
                if (i >= s.frame && a.present < at + 500) recovery.push_back(dt);
            }
            const auto grabs = std::count_if(session.grabs.begin(), session.grabs.end(), [&](double t) { return t > s.ready && t <= at + 500; });
            fprintf(o, "recovery %d: live %.2f ms, first 500 ms p95 %.2f max %.2f ms, %zu further captures, active max %.2f ms, including idle %.2f ms\n",
                ++nsw, at - s.start, Pct(recovery, .95), Pct(recovery, 1), (size_t)grabs, active, all);
        }
        return;
    }
    std::vector<double> ms; for (int k = 1; k <= 2 * n; ++k) { const int to = (home + k) % n; const double t = NowMs(); Post(CMD_DESK, to); Sleep(3); const bool ok = until([&] { return g_r.live == to; }, 2000); ms.push_back(NowMs() - t); char b[64]; sprintf_s(b, "switch to %d", to + 1); check(b, ok && RealDesk() == to); if (k == 1) { Sleep(60); shot(L"2-sliding"); } Sleep(500); if (k == 1) { Sleep(500); shot(L"3-second"); } }
    fprintf(o, "click -> captured picture is the new desktop: median %.0f max %.0f ms\n", Pct(ms, .5), Pct(ms, 1));
    { bool all = true; for (int round = 0; round < 8; ++round) { const int end = round % n; for (int k = 0; k < 9; ++k) { Post(CMD_DESK, (end + k) % n); Sleep(10 + 7 * round); } Post(CMD_DESK, end); Sleep(30); const bool seen = until([&] { return g_r.live == end; }, 2500); const int r0 = RealDesk(); Sleep(400); const int r1 = RealDesk(), l1 = g_r.live; if (!seen || r0 != end || r1 != end || l1 != end) { all = all && seen && r1 == end && l1 == end; fprintf(o, "      round %d, wanted %d: seen %d, really on %d, 0.4 s later on %d, view says %d\n", round, end + 1, seen, r0 + 1, r1 + 1, l1 + 1); } }
      check("rapid clicks end on the last one, 8 rounds", all); Post(CMD_DESK, n - 1); until([&] { return g_r.live == n - 1; }, 2500); }
    { Sleep(400); INPUT in[6]{}; const WORD kv[6] = {VK_CONTROL, VK_LWIN, VK_LEFT, VK_LEFT, VK_LWIN, VK_CONTROL}; for (int i = 0; i < 6; ++i) { in[i].type = INPUT_KEYBOARD; in[i].ki.wVk = kv[i]; in[i].ki.dwFlags = i > 2 ? KEYEVENTF_KEYUP : 0; } SendInput(6, in, sizeof(INPUT)); check("follows the system shortcut", until([&] { return g_r.live == n - 2; }, 2500) && RealDesk() == n - 2 && g_visible); }
    Sleep(800); Post(CMD_DESK, 0); Sleep(500); Post(CMD_DESK, n - 1); Sleep(30); Post(CMD_CLOSE); check("closes in mid-switch", WaitVis(false, 4000)); Sleep(300); check("and stays on the chosen desktop", RealDesk() == n - 1);
    Post(CMD_TOGGLE); WaitVis(true, 3000); Sleep(900); check("reopens there", g_r.live == n - 1); shot(L"4-last"); if (kWidgets) { Post(CMD_LAYOUT); Sleep(700); shot(L"5-layout-b"); Post(CMD_LAYOUT); Sleep(300); } Post(CMD_DESK, home); Sleep(700); Post(CMD_CLOSE); check("closes", WaitVis(false, 4000)); check("back where it started", RealDesk() == home);
    {   // adding and removing, as the tile with the plus and the cross on a tile do
        auto count = [] { VDesk v; DeskList l; return v.List(l) ? (int)l.d.size() : -1; }; Sleep(300); Post(CMD_TOGGLE); WaitVis(true, 3000); Sleep(1200);
        Post(CMD_DESKADD); check("adds a desktop and stays where it is", until([&] { return g_r.deskN == n + 1; }, 3000) && count() == n + 1 && RealDesk() == home && g_r.live == home && g_visible); Sleep(700); shot(L"6-added");
        Post(CMD_DESKDEL, n); check("removes it again", until([&] { return g_r.deskN == n; }, 3000) && count() == n && RealDesk() == home && g_visible); Sleep(500);
        Post(CMD_DESKADD); until([&] { return g_r.deskN == n + 1; }, 3000); Sleep(300); Post(CMD_DESK, n); until([&] { return g_r.live == n; }, 2500); Sleep(700); Post(CMD_DESKDEL, n); Sleep(150); shot(L"7-leaving");
        check("removing the desktop on show: to its neighbour first", until([&] { return g_r.deskN == n && g_r.live == n - 1; }, 4000) && count() == n && RealDesk() == n - 1 && g_visible); Sleep(600); shot(L"8-removed");
        Post(CMD_DESKADD); Post(CMD_DESKADD); Sleep(40); Post(CMD_CLOSE); check("closes with desktops still to add", WaitVis(false, 4000)); check("and they are added all the same", until([&] { return count() == n + 2; }, 3000));
        Post(CMD_TOGGLE); WaitVis(true, 3000); Sleep(1200); Post(CMD_DESKDEL, n + 1); Post(CMD_DESKDEL, n); check("two removed at once", until([&] { return g_r.deskN == n; }, 4000) && count() == n);
        Sleep(400); Post(CMD_DESK, home); Sleep(800); Post(CMD_CLOSE); check("closes", WaitVis(false, 4000)); check("back where it started", RealDesk() == home);
    }
    std::vector<double> iv; { std::lock_guard<std::mutex> l(g_sessM); for (auto& s : g_sessions) for (size_t i = 1; i < s.f.size(); ++i) if (s.f[i].anim && !s.f[i].gap && s.f[i - 1].anim) iv.push_back(s.f[i].start - s.f[i - 1].start); }
    fprintf(o, "frame interval: median %.2f p99 %.2f max %.2f ms (refresh %.2f, %zu frames)\n%d failed\n", Pct(iv, .5), Pct(iv, .99), Pct(iv, 1), g_r.period, iv.size(), bad);
}
// --find: what is typed keeps the windows whose name has it, the column closes up around them, and Enter
// opens the best one. Needs two windows or more on this desktop.
static void FindTest(FILE* o, const std::wstring& dir) {
    int bad = 0; auto check = [&](const char* n, bool ok) { fprintf(o, "%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; fflush(o); };
    auto until = [&](auto f, int ms) { const double s = NowMs(); while (NowMs() - s < ms) { if (f()) return true; Sleep(1); } return (bool)f(); };
    auto shot = [&](const wchar_t* n) { if (dir.empty()) return; CreateDirectoryW(dir.c_str(), nullptr); { std::lock_guard<std::mutex> l(g_r.setM); g_r.dumpNext = dir + L"\\" + n + L".png"; } g_r.dirty = true; SetEvent(g_wake); until([] { return g_r.dumpNext.empty(); }, 3000); };
    // hits: windows that answer what is typed; shown: windows the column holds now; all: windows the desktop has
    auto state = [&](int& hits, int& shown, int& all, std::wstring& q) {
        std::lock_guard<std::mutex> l(g_r.setM); hits = shown = all = 0; q = g_r.query; shown = (int)g_r.NavList().size();
        for (auto& c : g_r.NavList()) if (c->hit > 0) ++hits;
        for (auto& c : g_r.sets[g_r.curDesk]) if (c->hwnd && c->desk < 0 || c->hwnd && c->desk == g_r.curDesk) ++all;
    };
    auto type = [&](const std::wstring& s) { for (const wchar_t c : s) Post(CMD_FIND, (int)c); };
    Post(CMD_TOGGLE); check("opens", WaitVis(true, 3000)); Sleep(1800);
    int hits = 0, shown = 0, all = 0; std::wstring q; for (int i = 0; i < 80; ++i) { state(hits, shown, all, q); if (all >= 2) break; Sleep(150); } fprintf(o, "%d windows to choose from\n", all);
    if (all < 2) { fprintf(o, "not enough windows on this desktop: %d desks, %d in the column, %d known\n", g_r.deskN, shown, (int)g_r.sets[g_r.curDesk].size()); Post(CMD_CLOSE); WaitVis(false, 4000); return; }
    if (shown != all) { fprintf(o, "the column is not holding them all: %d of %d\n", shown, all); Post(CMD_CLOSE); WaitVis(false, 4000); return; }
    shot(L"F0-empty");
    std::wstring want, name; { std::lock_guard<std::mutex> l(g_r.setM); for (auto& c : g_r.NavList()) { std::wstring lo, ini; FindKeys(c->title, lo, ini); if (lo.size() > 3) { want = lo.substr(0, 3); name = c->title; break; } } }
    if (want.empty()) { fprintf(o, "no window with a name to look for\n"); Post(CMD_CLOSE); WaitVis(false, 4000); return; }
    fprintf(o, "typing %d letters, a window is named with %d\n", (int)want.size(), (int)name.size());
    type(want); Sleep(400); state(hits, shown, all, q);
    check("what was typed is in the field", q == want); check("something is left", hits >= 1); check("the column holds just what answers", shown == hits);
    { std::lock_guard<std::mutex> l(g_r.setM); check("the count says how many it had to choose from", g_r.barHits == hits && g_r.barAll == all); }
    { std::lock_guard<std::mutex> l(g_r.setM); check("one of them is the one Enter would open", g_r.navWin != nullptr && g_r.findS.target > .5f); }
    shot(L"F1-typed");
    {   // the column closes up: what is left lies end to end, where the ones taken away used to be
        std::vector<std::pair<float, float>> v; { std::lock_guard<std::mutex> l(g_r.setM); for (auto& c : g_r.NavList()) v.push_back({c->pos.target, c->h}); }
        std::sort(v.begin(), v.end()); float sum = 0; for (auto& k : v) sum += k.second;
        const float gap = g_r.t.colGap * g_r.S * (float)(v.size() - 1), span = v.back().first + v.back().second * .5f - (v.front().first - v.front().second * .5f);
        check("the ones left are packed together", std::fabs(span - (sum + gap)) < 8 * g_r.S);
    }
    Post(CMD_FIND, -2); Sleep(300); state(hits, shown, all, q);   // Esc: the search is taken back, the view stays
    check("taking the search back keeps the view", q.empty() && g_visible && shown == all && all > 0);
    type(L"zzqq"); Sleep(400); state(hits, shown, all, q);
    check("a name that is nowhere leaves nothing", hits == 0 && shown == 0 && all > 0); shot(L"F2-none");
    for (int i = 0; i < 4; ++i) Post(CMD_FIND, -1); Sleep(400); state(hits, shown, all, q);
    check("rubbing the letters out brings them all back", q.empty() && shown == all);
    {   // a Chinese name can be reached with the letters a keyboard has: its pinyin initials
        std::wstring ini3; { std::lock_guard<std::mutex> l(g_r.setM); for (auto& c : g_r.NavList()) { std::wstring lo, ini; FindKeys(c->title, lo, ini); if (ini.size() >= 3 && PinyinInitial(c->title[0])) { ini3 = ini.substr(0, 3); break; } } }
        if (ini3.empty()) fprintf(o, "no Chinese name to look for\n");
        else { type(ini3); Sleep(400); state(hits, shown, all, q); check("a Chinese name answers to its initials", q == ini3 && hits >= 1);
               for (size_t i = 0; i < ini3.size(); ++i) Post(CMD_FIND, -1); Sleep(400); state(hits, shown, all, q); check("and the letters come back out", q.empty() && shown == all); }
    }
    // the keys really come from the keyboard, through the hook shell.h keeps for the field
    auto key = [](WORD k) { INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = k; in[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, in, sizeof(INPUT)); };
    for (const WORD k : {(WORD)'Z', (WORD)'Z', (WORD)'Q', (WORD)'Q'}) { key(k); Sleep(90); }
    until([&] { state(hits, shown, all, q); return q.size() >= 4 || shown == 0; }, 1500); state(hits, shown, all, q);
    check("the keys themselves land in the field", q == L"zzqq" && shown == 0);
    for (int i = 0; i < 8 && !q.empty(); ++i) { key(VK_BACK); Sleep(90); state(hits, shown, all, q); }
    check("the backspace goes back through the same way", q.empty() && shown == all);
    type(want); Sleep(400); key(VK_RETURN); check("Enter opens the one it kept", WaitVis(false, 5000));
    fprintf(o, "%d failed\n", bad); fflush(o);
}
// --fit: a card has the shape of its window up to 16:9 and shows all of it, its picture is no smaller than what is drawn and no larger than it
// has to be (a pinned window has one for an ordinary card), it gets another one with the layout, and none is made again while nothing changes. Wants a few windows of different shapes.
static void FitTest(FILE* o, const std::wstring& dir) {
    int bad = 0; auto check = [&](const char* n, bool ok) { fprintf(o, "%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; fflush(o); };
    auto until = [&](auto f, int ms) { const double s = NowMs(); while (NowMs() - s < ms) { if (f()) return true; Sleep(5); } return (bool)f(); };
    auto shot = [&](const wchar_t* n) { if (dir.empty()) return; CreateDirectoryW(dir.c_str(), nullptr); { std::lock_guard<std::mutex> l(g_r.setM); g_r.dumpNext = dir + L"\\" + n + L".png"; } g_r.dirty = true; SetEvent(g_wake); until([] { std::lock_guard<std::mutex> l(g_r.setM); return g_r.dumpNext.empty(); }, 3000); };
    auto cards = [] { std::lock_guard<std::mutex> l(g_r.setM); return g_r.NavList(); };
    auto pictures = [&](auto want) { return until([&] { std::lock_guard<std::mutex> l(g_r.setM); for (auto& c : g_r.NavList()) if (!c->minimized && !(c->cap && c->cap->srv && !c->next && want(*c))) return false; return true; }, 4000); };
    auto fitting = [](const Card& c) { const float wide = (float)(c.rect.right - c.rect.left), got = (float)c.cap->tw, ar = got / c.cap->th, k = g_r.S, drawn = c.pin ? std::min(420 * k, 236 * k * ar) : std::min(c.tw, c.th * ar); return got >= drawn && (got < drawn * 2.4f || c.cap->Half() == 3 || wide < drawn * 2.4f); };
    auto whole = [](const Card& c) { return std::abs((int)(c.rect.right - c.rect.left) - c.cap->tw) < 24 && !c.cap->Half(); };
    const bool g0 = g_r.t.gridDef; if (g0) { fprintf(o, "FAIL: set layout = tilt first\n1 failed\n"); return; }
    Post(CMD_TOGGLE); WaitVis(true, 4000); Sleep(2200); auto v = cards(); const float S = g_r.S; bool shape = true, same = true; int seen = 0; const bool narrow = g_r.W / S < Places::kWide;
    for (auto& c : v) { std::lock_guard<std::mutex> l(g_r.setM);
        const float box = c->tw / c->th, ar = c->cap && c->cap->th ? (float)c->cap->tw / c->cap->th : 0; const bool on = c->gn < 2 || !c->si, here = on && !c->pin && !c->pinned && c->y + c->h * .5f <= 630 * S; seen += here;
        if (!c->pin) shape &= (c->gn > 1 && c->si) || std::fabs(box / (narrow ? std::max(c->ga, 16 / 9.f) : c->ga) - 1) < .02f; if (ar > 0 && c->ga > .46f && c->ga < 2.79f) same &= std::fabs(ar / c->ga - 1) < .03f;
        fprintf(o, "      %-30.30ls window %ldx%ld, card %.0fx%.0f, picture %dx%d (halved %d)%s\n", c->title.c_str(), c->rect.right - c->rect.left, c->rect.bottom - c->rect.top, c->w / S, c->h / S, c->cap ? c->cap->tw : 0, c->cap ? c->cap->th : 0, c->cap ? c->cap->Half() : 0, here ? "" : ", not all on the screen"); }
    fprintf(o, "      %d cards, %d of them whole on the screen\n", (int)v.size(), seen);
    check("the cards have the shape of their windows", shape && !v.empty()); check("and the pictures have it", same); check("the pictures are as large as the cards need", pictures(fitting)); shot(L"FIT-tilt");
    HWND pin = nullptr; for (auto& c : v) if (!c->minimized && !c->pin) pin = c->hwnd; { std::lock_guard<std::mutex> l(g_r.setM); DWORD pid = 0; if (pin && GetWindowThreadProcessId(pin, &pid)) g_r.pins.push_back({pin, pid}); } WakeWorker(); Sleep(1500);
    v = cards(); Sleep(1500); check("none is made again while nothing changes, with one pinned", v == cards() && std::any_of(v.begin(), v.end(), [](auto& c) { return c->pin; }));
    Post(CMD_LAYOUT); check("in the grid the pictures are as large as the windows", pictures(whole)); Sleep(600); shot(L"FIT-grid"); Post(CMD_LAYOUT); check("and small again after it", pictures(fitting)); Sleep(600); shot(L"FIT-tilt-again");
    { std::lock_guard<std::mutex> l(g_r.setM); g_r.pins.erase(std::remove_if(g_r.pins.begin(), g_r.pins.end(), [&](auto& k) { return k.h == pin; }), g_r.pins.end()); } Post(CMD_CLOSE); WaitVis(false, 4000); fprintf(o, "%d failed\n", bad);
}
static void TestMain(std::wstring args) {
    winrt::init_apartment(winrt::apartment_type::multi_threaded); while (!g_workReady) Sleep(50); Sleep(600); const bool force = args.find(L"--force") != std::wstring::npos; if (!force) for (int i = 0; IdleSec() < 30; ++i) { if (i > 1200) { Log(L"never idle, test skipped"); PostMessageW(g_hwnd, WM_APP_CMD, CMD_QUIT, 0); return; } Sleep(500); }
    std::wstring f; if (!(f = ArgAfter(args, L"--shots")).empty()) Shots(f); FILE* o = nullptr;
    if (!(f = ArgAfter(args, L"--bench")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { Bench(o); fclose(o); } if (!(f = ArgAfter(args, L"--align")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { Align(o); fclose(o); } if (!(f = ArgAfter(args, L"--livealign")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { AlignLive(o); fclose(o); }
    if (!(f = ArgAfter(args, L"--pointer")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { PointerTest(o, ArgAfter(args, L"--ptrshots")); fclose(o); }
    if (!(f = ArgAfter(args, L"--desks")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { DeskTest(o, ArgAfter(args, L"--deskshots"), args.find(L"--test-slides") != std::wstring::npos); fclose(o); }
    if (!(f = ArgAfter(args, L"--find")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { FindTest(o, ArgAfter(args, L"--findshots")); fclose(o); }
    if (!(f = ArgAfter(args, L"--fit")).empty() && !_wfopen_s(&o, f.c_str(), L"w")) { FitTest(o, ArgAfter(args, L"--fitshots")); fclose(o); }
    PostMessageW(g_hwnd, WM_APP_CMD, CMD_QUIT, 0);
}
