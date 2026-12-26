// UI thread: window, hotkeys, tray icon, full-screen check, watchdog, command line.
#pragma once
static std::wstring g_hkName IF_RECORDING(, g_recName); static bool g_escOk = false; static UINT g_taskbarMsg;

#include "keys.h"
#include "environment.h"
#include "launch.h"
#include "inifile.h"
static Key g_layKey;
static std::wstring Exe(HWND h) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return L"?"; wchar_t b[MAX_PATH] = {}; DWORD n = MAX_PATH; QueryFullProcessImageNameW(p, 0, b, &n); CloseHandle(p); std::wstring s = b; return s.substr(s.find_last_of(L'\\') + 1); }
// block_fullscreen: 1 = only a game that owns the screen, nothing can be shown over it; 2 = any full-screen window.
static bool FullscreenForeground(std::wstring& why) {
    QUERY_USER_NOTIFICATION_STATE q; if (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN) { why = L"exclusive full screen"; return true; }
    if (g_blockFullscreen < 2) return false;
    HWND h = GetForegroundWindow(); if (!h || h == GetShellWindow() || h == GetDesktopWindow() || h == g_hwnd) return false; wchar_t c[64] = {}; GetClassNameW(h, c, 64); if (!wcscmp(c, L"WorkerW") || !wcscmp(c, L"Progman")) return false;
    RECT r; MONITORINFO m{sizeof m}; if (!GetWindowRect(h, &r) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &m) || !(m.dwFlags & MONITORINFOF_PRIMARY)) return false;
    if (r.left > m.rcMonitor.left || r.top > m.rcMonitor.top || r.right < m.rcMonitor.right || r.bottom < m.rcMonitor.bottom) return false; const LONG st = GetWindowLongW(h, GWL_STYLE); if ((st & WS_MAXIMIZE) && (st & WS_CAPTION) == WS_CAPTION) return false;
    std::wstring e = Exe(h); for (const wchar_t* s : {L"explorer.exe", L"StartMenuExperienceHost.exe", L"SearchHost.exe", L"ShellExperienceHost.exe", L"ShellHost.exe", L"TextInputHost.exe"}) if (!_wcsicmp(e.c_str(), s)) return false; why = e; return true;
}
// Win+Tab belongs to Windows and cannot be registered, so it is taken on its way there. This runs for
// every key pressed: nothing slow in here, and a thread of its own. Windows does not call it while a
// window run as administrator is in front; the registered hotkey still works then.
// Win kept down after opening the view: Tab and Shift+Tab (hold_next, hold_prev) go through the cards,
// letting go of Win takes the chosen one. With a single Tab the view just stays.
static std::atomic<Key> g_holdKey[2]; static std::atomic<UINT> g_layTap{0}; static std::atomic<bool> g_takeTab{false}, g_takeAltTab{false}, g_pinDigits{false};
// Shift (or Ctrl) pressed and let go of with nothing in between, while the view is up: the layout key.
static void LayoutTap(const KBDLLHOOKSTRUCT& k, bool down) {
    static bool tap = false, held = false; static double at = 0; const UINT lay = g_layTap; if (!lay || k.vkCode == 0xE8) return; auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    const bool mine = lay == VK_SHIFT ? k.vkCode == VK_LSHIFT || k.vkCode == VK_RSHIFT || k.vkCode == VK_SHIFT : k.vkCode == VK_LCONTROL || k.vkCode == VK_RCONTROL || k.vkCode == VK_CONTROL; if (!mine) { if (down) tap = false; return; }
    if (!down) { held = false; if (tap && g_visible && !g_closing && NowMs() - at < 600) PostMessageW(g_hwnd, WM_HOTKEY, HK_LAYOUT, 0); tap = false; return; }
    if (held) return; held = true; at = NowMs(); tap = g_visible && !g_closing && !on(VK_LWIN) && !on(VK_RWIN) && !on(VK_MENU) && !on(lay == VK_SHIFT ? VK_CONTROL : VK_SHIFT);
    if (tap) { INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8; in[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, in, sizeof(INPUT)); }   // an unused key, or the input method of the window behind would switch language
}
// While the view is up, Win pressed and let go of with nothing in between takes the view away, as Esc does; with only Shift in
// between (or held before), it changes the layout. lone: 1 = Win by itself so far, 2 = with Shift. The filler goes in as Win or
// Shift is let go of: what is sent from in here arrives before the key that is being looked at, so sent as Win goes down it
// would come before Win and change nothing.
static void Filler() { INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8; in[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, in, sizeof(INPUT)); }   // an unused key: after it, letting go of Win does not open Start, nor a lone Shift change the language of the input method
// Optional native Alt+Tab replacement. Only consume keys owned by this gesture;
// leave AltGr/Ctrl+Alt+Tab, Win+Tab and fullscreen applications to Windows.
static bool AltInput(const KBDLLHOOKSTRUCT& k, bool down) {
    using namespace alt_switch;
    static Gesture gesture;
    if (!g_takeAltTab && !gesture.busy() && k.vkCode != VK_TAB && k.vkCode != VK_ESCAPE) return false;
    const auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    const bool alt = on(VK_MENU) || (k.flags & LLKHF_ALTDOWN);
    const bool shift = on(VK_SHIFT), conflict = on(VK_CONTROL) || on(VK_LWIN) || on(VK_RWIN);
    alt_switch::Key key = alt_switch::Key::Other;
    if (k.vkCode == VK_TAB) key = alt_switch::Key::Tab;
    else if (k.vkCode == VK_ESCAPE) key = alt_switch::Key::Escape;
    else if (!down && (k.vkCode == VK_MENU || (k.vkCode == VK_LMENU && !on(VK_RMENU)) || (k.vkCode == VK_RMENU && !on(VK_LMENU)))) key = alt_switch::Key::LastAltUp;
    else if (k.vkCode == VK_CONTROL || k.vkCode == VK_LCONTROL || k.vkCode == VK_RCONTROL || k.vkCode == VK_LWIN || k.vkCode == VK_RWIN) key = alt_switch::Key::ConflictingModifier;
    // If the release occurred on another input desktop, a later new Alt press starts clean.
    if (down && (k.vkCode == VK_MENU || k.vkCode == VK_LMENU || k.vkCode == VK_RMENU) &&
        !on(VK_MENU) && !g_altGesture) gesture.fresh_alt();
    if (gesture.active() && (!g_takeAltTab || NowMs() < g_altFallbackUntil)) gesture.abort();
    bool offer = false;
    if (key == alt_switch::Key::Tab && down && alt && !conflict && !gesture.busy() && g_takeAltTab && !g_quit && g_workReady &&
        NowMs() >= g_altFallbackUntil && g_uiBeat > 0 && NowMs() - g_uiBeat < 2500 &&
        ((!g_visible && !g_r.open) || g_altView)) {
        std::wstring why; offer = !g_blockFullscreen || !FullscreenForeground(why);
    }
    Result r = gesture.event(key, down, alt, shift, conflict, offer);
    if (r.action != Action::None) {
        if (!PostMessageW(g_hwnd, WM_APP_ALT, static_cast<WPARAM>(r.action), LPARAM(r.direction))) {
            if (r.action == Action::Begin) { gesture.rejected_begin(); r.swallow = false; }
            else gesture.abort();
            g_altFallbackUntil = NowMs() + 2500;
        } else if (r.action == Action::Begin) Filler();
    }
    g_altGesture = gesture.busy();
    return r.swallow;
}
static LRESULT CALLBACK KeyHook(int code, WPARAM w, LPARAM l) {
    static bool win = false, hold = false; static DWORD held = 0; static int steps = 0, lone = 0; static double at = 0, picked = -1e9; const auto* k = (const KBDLLHOOKSTRUCT*)l; if (code != HC_ACTION) return CallNextHookEx(nullptr, code, w, l);
    const bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    LayoutTap(*k, down); if (k->vkCode == 0xE8) return CallNextHookEx(nullptr, code, w, l);
    if (AltInput(*k, down)) return 1;
    if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
        if (down) { if (!win) { hold = false; lone = g_visible && !g_closing && !on(VK_CONTROL) && !on(VK_MENU) ? on(VK_SHIFT) ? 2 : 1 : 0; } win = true; }
        else { if (hold && steps) { picked = NowMs(); PostMessageW(g_hwnd, WM_APP_HOLD, 0, 0); } else if (lone) { Filler(); if (g_visible && !g_closing) PostMessageW(g_hwnd, lone == 2 ? WM_HOTKEY : WM_APP_ESC, lone == 2 ? HK_LAYOUT : 1, 0); } win = hold = false; lone = 0; }
        return CallNextHookEx(nullptr, code, w, l); }
    if (lone) { const bool shift = k->vkCode == VK_LSHIFT || k->vkCode == VK_RSHIFT || k->vkCode == VK_SHIFT; if (!shift) { if (down) lone = 0; } else if (down) lone = 2; else Filler(); }
    const Key hk[2] = {g_holdKey[0], g_holdKey[1]};
    // Win kept down and a digit: a pinned window. The taskbar, whose keys these are otherwise, does not get them while the view is
    // up. Without Win the digits are hotkeys (NavKeys).
    if (static DWORD digit = 0; k->vkCode >= '0' && k->vkCode <= '9' && k->vkCode != hk[0].vk && k->vkCode != hk[1].vk) {
        if (!down) { if (digit != k->vkCode) return CallNextHookEx(nullptr, code, w, l); digit = 0; return 1; } if (digit == k->vkCode) return 1;
        const bool up = (g_visible && !g_closing) || (hold && !g_visible && NowMs() - at < 1000);   // or on its way
        if (!g_pinDigits || !up || !(on(VK_LWIN) || on(VK_RWIN)) || on(VK_CONTROL) || on(VK_MENU) || on(VK_SHIFT)) return CallNextHookEx(nullptr, code, w, l);
        digit = k->vkCode; Filler(); PostMessageW(g_hwnd, WM_APP_HOLD, 3, digit == '0' ? 10 : digit - '0'); return 1;
    }
    if (k->vkCode != VK_TAB && k->vkCode != hk[0].vk && k->vkCode != hk[1].vk) return CallNextHookEx(nullptr, code, w, l);
    if (!down) { if (held != k->vkCode) return CallNextHookEx(nullptr, code, w, l); held = 0; return 1; } if (held == k->vkCode) return 1;
    if (!(on(VK_LWIN) || on(VK_RWIN)) || on(VK_CONTROL) || on(VK_MENU)) return CallNextHookEx(nullptr, code, w, l);
    const bool shift = on(VK_SHIFT); int go = 0; if (hold && (g_visible || NowMs() - at < 1000)) for (int i = 0; i < 2; ++i) if (k->vkCode == hk[i].vk && shift == ((hk[i].mod & MOD_SHIFT) != 0)) go = i ? -1 : 1;
    const bool more = go != 0; if (!more && (k->vkCode != VK_TAB || shift || !g_takeTab)) return CallNextHookEx(nullptr, code, w, l);
    std::wstring why; if (!more && !g_visible && g_blockFullscreen && FullscreenForeground(why)) return CallNextHookEx(nullptr, code, w, l);   // a game keeps the system's Win+Tab
    held = k->vkCode; Filler();   // or letting go of Win would open Start
    if (more) { ++steps; PostMessageW(g_hwnd, WM_APP_HOLD, go > 0 ? 1 : 2, 0); }   // after the message that opens the view
    else { hold = !g_visible || g_closing || NowMs() - picked < 700;   // on its way back counts as closed: this opens it again
        steps = 0; at = NowMs(); PostMessageW(g_hwnd, WM_HOTKEY, HK_TOGGLE, 0); } return 1;
}
// The wheel goes to the window that has the keyboard, unless Windows is set to scroll whatever the mouse is over (Settings,
// Mouse, "Scroll inactive windows when hovering over them"; on unless someone turned it off), and the view never has the
// keyboard. So while the view is up the wheel is taken on its way as well, and the window behind the view does not scroll
// either. Only then: this one is called for every move of the mouse.
static constexpr UINT kWheelHook = WM_APP + 40;   // to the hook thread: 1 take the wheel, 0 let go of it
static LRESULT CALLBACK WheelHook(int code, WPARAM w, LPARAM l) {
    if (code != HC_ACTION || w != WM_MOUSEWHEEL || !g_visible) return CallNextHookEx(nullptr, code, w, l);
    const auto* m = (const MSLLHOOKSTRUCT*)l; RECT r; if (!GetWindowRect(g_hwnd, &r) || !PtInRect(&r, m->pt)) return CallNextHookEx(nullptr, code, w, l);   // over another monitor
    PostMessageW(g_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, HIWORD(m->mouseData)), MAKELPARAM(m->pt.x, m->pt.y)); return 1;
}
static std::atomic<int> g_hookState{0}; static std::atomic<bool> g_hookStop{false};
static DWORD WINAPI HookThread(void*) {
    MSG q; PeekMessageW(&q, nullptr, 0, 0, PM_NOREMOVE); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, KeyHook, GetModuleHandleW(nullptr), 0); g_hookState = h ? 1 : -1; if (!h) return 0; if (g_hookStop) { UnhookWindowsHookEx(h); return 0; } HHOOK wheel = nullptr; MSG m;
    while (!g_hookStop && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (g_hookStop) break;
        if (m.hwnd || m.message != kWheelHook) { DispatchMessageW(&m); continue; }
        if (m.wParam && !wheel) { wheel = SetWindowsHookExW(WH_MOUSE_LL, WheelHook, GetModuleHandleW(nullptr), 0); if (!wheel) Log(L"cannot take the wheel (%lu): it scrolls only where Windows sends it to the view", GetLastError()); }
        else if (!m.wParam && wheel) { UnhookWindowsHookEx(wheel); wheel = nullptr; }
    }
    if (wheel) UnhookWindowsHookEx(wheel); UnhookWindowsHookEx(h); return 0;
}
static HANDLE g_hook; static DWORD g_hookId;
static bool Hook(bool on) {
    if (g_hook && WaitForSingleObject(g_hook, 0) == WAIT_OBJECT_0) { CloseHandle(g_hook); g_hook = nullptr; }
    if (!on) {
        g_hookStop = true;
        if (g_hook) {
            PostThreadMessageW(g_hookId, WM_QUIT, 0, 0);
            if (WaitForSingleObject(g_hook, 1000) == WAIT_OBJECT_0) { CloseHandle(g_hook); g_hook = nullptr; }
        }
        return false;
    }
    if (g_hook) return !g_hookStop && g_hookState == 1;
    g_hookState = 0; g_hookStop = false;
    g_hook = CreateThread(nullptr, 0, HookThread, nullptr, 0, &g_hookId);
    if (!g_hook) return false;
    for (int w = 0; !g_hookState && w < 200; ++w) Sleep(5);
    if (g_hookState == 1) return true;
    Hook(false); // keep the handle until the thread actually exits; do not create a second hook
    return false;
}
// Up, down, left, right, choose, choose or leave, the desktop on the left and on the right, and the layout key unless it is a lone
// Shift: plain keys, so only while the view is up and not on its way back.
static const int HK_PIN = 64;   // and the next nine
static const int kNavKeys = 8; static Key g_navKey[kNavKeys]; static bool g_navOn = false;
static void NavKeys(bool on) {   // those for the desktops first: a key that is set for two things stays theirs
    if (on == g_navOn) return; g_navOn = on; if (g_layKey.vk) { if (!on) UnregisterHotKey(g_hwnd, HK_LAYOUT); else RegisterHotKey(g_hwnd, HK_LAYOUT, g_layKey.mod | MOD_NOREPEAT, g_layKey.vk); }
    for (int i : {6, 7, 0, 1, 2, 3, 4, 5}) if (g_navKey[i].vk) { if (!on) UnregisterHotKey(g_hwnd, HK_NAV + i); else if (!RegisterHotKey(g_hwnd, HK_NAV + i, g_navKey[i].mod | (i < 4 ? 0 : MOD_NOREPEAT), g_navKey[i].vk)) Log(L"key %d is taken by another program", i); }
    static bool pins = false; if (on ? g_pinDigits.load() : pins) for (int i = 0; i < 10; ++i) { if (on) RegisterHotKey(g_hwnd, HK_PIN + i, MOD_NOREPEAT, i < 9 ? '1' + i : '0'); else UnregisterHotKey(g_hwnd, HK_PIN + i); } pins = on && g_pinDigits;   // one that is a key above already stays that
}
static void ViewKeys(bool on) {
    if (on) { if (!g_escOk) { g_escOk = RegisterHotKey(g_hwnd, HK_ESC, MOD_NOREPEAT, VK_ESCAPE) != 0; if (!g_escOk) Log(L"Esc is taken by another program; the watchdog polls it instead"); } }
    else { UnregisterHotKey(g_hwnd, HK_ESC); g_escOk = false; }
    NavKeys(on && !g_altView); if (g_hook) PostThreadMessageW(g_hookId, kWheelHook, on, 0);
}
static void Toggle() {
    if (!g_visible) { std::wstring w; if (g_blockFullscreen && FullscreenForeground(w)) { Log(L"ignored: full screen (%ls)", w.c_str()); return; } g_uiBeat = NowMs(); SetTimer(g_hwnd, 1, 200, nullptr); ViewKeys(true); } Post(CMD_TOGGLE);
}
static std::wstring WithKey(std::wstring text, const std::wstring& key) { return key.empty() ? text : text + TR(L"（", L" (") + key + TR(L"）", L")"); }
static void Tray(DWORD op, const wchar_t* balloon = nullptr, bool warn = true) {
    static const HICON icon = [] { const UINT d = GetDpiForSystem(); return (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIcon), IMAGE_ICON, GetSystemMetricsForDpi(SM_CXSMICON, d), GetSystemMetricsForDpi(SM_CYSMICON, d), 0); }();
    NOTIFYICONDATAW n{sizeof n}; n.hWnd = g_hwnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; n.uCallbackMessage = WM_APP_TRAY; n.hIcon = icon; const wchar_t* state = L""; IF_RECORDING(if (g_rec.Busy()) state = TR(L" · 正在录制", L" · Recording");) _snwprintf_s(n.szTip, _TRUNCATE, L"%ls%ls", WithKey(L"DesktopTilt", g_hkName).c_str(), state);
    if (balloon) { n.uFlags |= NIF_INFO; n.dwInfoFlags = warn ? NIIF_WARNING : NIIF_INFO; wcscpy_s(n.szInfoTitle, L"DesktopTilt"); wcsncpy_s(n.szInfo, balloon, _TRUNCATE); } Shell_NotifyIconW(op, &n);
}
static void CheckSettings();
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbarMsg && m) { Tray(NIM_ADD); return 0; }
    switch (m) {
    case WM_HOTKEY: if (w == HK_TOGGLE) Toggle(); else if (w == HK_ESC) Post(CMD_BACK); else if (w >= HK_PIN && w < HK_PIN + 10) Post(CMD_PIN, (int)w - HK_PIN + 1); else if (w == HK_LAYOUT) Post(CMD_LAYOUT); IF_RECORDING(else if (w == HK_REC) Post(CMD_REC);) else if (w == HK_NAV || w == HK_NAV + 1) Post(CMD_NAV, w == HK_NAV ? -1 : 1); else if (w == HK_NAV + 2 || w == HK_NAV + 3) Post(CMD_SIDE, w == HK_NAV + 2 ? -1 : 1); else if (w == HK_NAV + 4 || w == HK_NAV + 5) Post(CMD_PICK, w == HK_NAV + 5, 1); else if (w == HK_NAV + 6 || w == HK_NAV + 7) Post(CMD_STEP, w == HK_NAV + 6 ? -1 : 1); return 0;
    case WM_APP_STATE: { const bool shown = w != 0 || g_visible; SetTimer(h, 1, shown ? 200 : 1000, nullptr); ViewKeys(shown); POINT p; if (g_pointerSetting && GetCursorPos(&p)) SetCursorPos(p.x, p.y); return 0; }   // makes the window under the mouse choose the pointer now, not on the next move
    case WM_APP_PTR: if (g_over) SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return 0;
    case WM_APP_ESC: Post(CMD_BACK, w ? 2 : 1); return 0;   // w: Win by itself, not Esc
    case WM_APP_ALT: {
        using A = alt_switch::Action; const auto event = static_cast<A>(w); const int dir = l < 0 ? -1 : 1;
        if (event == A::Begin) {
            std::wstring why;
            if (!g_takeAltTab || g_quit || ((g_visible || g_r.open) && !g_altView) ||
                (g_blockFullscreen && FullscreenForeground(why))) { g_altFallbackUntil = NowMs() + 1000; return 0; }
            g_altView = true; g_uiBeat = NowMs(); SetTimer(g_hwnd, 1, 200, nullptr); ViewKeys(true); Post(CMD_ALT_BEGIN, dir);
        } else { // queued events are ignored by the renderer unless its Alt view owns the gesture
            if (event == A::Step) Post(CMD_ALT_STEP, dir);
            else if (event == A::Commit) Post(CMD_ALT_COMMIT);
            else if (event == A::Cancel) Post(CMD_ALT_CANCEL);
        } return 0;
    }
    case WM_APP_HOLD: if (w == 3) Post(CMD_PIN, (int)l); else if (w) Post(CMD_NAV, w == 1 ? 1 : -1, 1); else Post(CMD_PICK); return 0;
    case WM_APP_NAV: NavKeys(w != 0 && g_visible && !g_altView); return 0;
#ifdef DESKTOPTILT_RECORDING
    case WM_APP_REC: { decltype(g_recEnd.q) q; { std::lock_guard<std::mutex> k(g_recEnd.m); q.swap(g_recEnd.q); } for (auto& e : q) if (!g_quit) Tray(NIM_MODIFY, e.first ? (TR(L"录制已保存：", L"Recording saved: ") + e.second).c_str() : TR(L"录制失败，详细信息请查看 DesktopTilt.log。", L"Recording failed. See DesktopTilt.log for details."), !e.first); return 0; }
#endif
    case WM_APP_CMD: if (w != CMD_TOGGLE && w != CMD_QUIT && w != CMD_LAYOUT IF_RECORDING(&& w != CMD_REC)) return 0;   // any program with the rights of this one may send this; with fewer, Windows keeps it from arriving
        if (w == CMD_TOGGLE) Toggle(); else if (w == CMD_QUIT) { g_quit = true; SetEvent(g_watchWake); Post(CMD_QUIT); PostQuitMessage(0); } else Post((int)w, (int)l); return 0;
    case WM_APP_TRAY: if (l == WM_RBUTTONUP || l == WM_LBUTTONUP) { POINT p; GetCursorPos(&p); HMENU u = CreatePopupMenu(); IF_RECORDING(AppendMenuW(u, MF_STRING, 3, WithKey(g_rec.Busy() ? TR(L"停止录制", L"Stop recording") : TR(L"开始录制", L"Start recording"), g_recName).c_str());) AppendMenuW(u, MF_STRING, 1, TR(L"设置", L"Settings")); AppendMenuW(u, MF_STRING, 2, TR(L"退出", L"Exit")); SetForegroundWindow(h); const int r = TrackPopupMenu(u, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr); DestroyMenu(u); if (r == 1 && !Launch(ExeDir() + L"DesktopTiltSettings.exe", L"", ExeDir())) Launch(SystemFolder() + L"notepad.exe", L"\"" + g_r.cfg.path + L"\""); if (r == 2) SendMessageW(h, WM_APP_CMD, CMD_QUIT, 0); IF_RECORDING(if (r == 3) Post(CMD_REC);) } return 0;
    case WM_TIMER: g_uiBeat = NowMs(); CheckSettings();
        // A modifier-up may be lost when the input desktop or integrity level changes.
        // Cancel rather than select the wrong window; native Alt+Tab remains available.
        { static double missingAlt = 0;
          if (g_altGesture && !(GetAsyncKeyState(VK_MENU) & 0x8000)) {
              if (!missingAlt) missingAlt = NowMs();
              if (NowMs() - missingAlt > 350) { g_altGesture = false; g_altFallbackUntil = NowMs() + 2500; if (g_altView) Post(CMD_ALT_CANCEL); missingAlt = 0; }
          } else missingAlt = 0;
        }
        static double nextLayoutTry = 0;
        if (NowMs() >= nextLayoutTry) if (const int lay = g_layoutSave.exchange(-1); lay >= 0) {
            IniFile f; f.path = g_r.cfg.path; const char* v = lay ? "grid" : "tilt";
            if (!f.Load() || f.Get("layout") != v) {
                f.Set("layout", v);
                if (!f.Save()) { int empty = -1; g_layoutSave.compare_exchange_strong(empty, lay); nextLayoutTry = NowMs() + 5000; Log(L"layout save deferred"); }
            }
        }   // the layout chosen in the view: the next time opens in it
        if (g_testHangUi && g_visible) Sleep(INFINITE); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: g_over = true; SetCursor(g_ownPtr ? nullptr : LoadCursorW(nullptr, g_hand ? IDC_HAND : IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: { g_over = true; g_mx = GET_X_LPARAM(l); g_my = GET_Y_LPARAM(l); TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); SetEvent(g_wake); return 0; }
    case WM_MOUSELEAVE: g_mx = -1; g_over = false; SetEvent(g_wake); return 0;
    case WM_LBUTTONDOWN: if (g_altView) PostAltPointer(true, 1, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_LBUTTONUP: if (g_altView) PostAltPointer(false, 1, GET_X_LPARAM(l), GET_Y_LPARAM(l)); else Post(CMD_CLICK, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_MBUTTONDOWN: if (g_altView) PostAltPointer(true, 2, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_MBUTTONUP: if (g_altView) PostAltPointer(false, 2, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_RBUTTONUP: Post(CMD_BACK, 2); return 0;   // wherever it is: one step back, as Esc
    case WM_MOUSEWHEEL: Post(CMD_WHEEL, GET_WHEEL_DELTA_WPARAM(w)); return 0;
    case WM_DISPLAYCHANGE: if (g_visible || g_r.open) Post(CMD_ABORT); return 0;
    case WM_POWERBROADCAST: if (w == PBT_APMSUSPEND || w == PBT_APMRESUMEAUTOMATIC) { if (g_visible || g_r.open) Post(CMD_ABORT); } return TRUE;
    case WM_ERASEBKGND: return 1; case WM_PAINT: ValidateRect(h, nullptr); return 0; case WM_CLOSE: Post(CMD_CLOSE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
// Only kernel calls in here: it has to work when any lock in the process is stuck. Killing the
// process is what removes the window; DWM shows the real desktop again on the next frame.
static DWORD WINAPI Watchdog(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); bool down = false; double esc = 0; int ticks = 0; double last = NowMs(), resumeGrace = 0; bool wasVisible = false;
    while (!g_quit) { WaitForSingleObject(g_watchWake, g_visible ? 30 : INFINITE); if (g_quit) break; if (!g_visible) { wasVisible = false; esc = 0; last = NowMs(); down = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0; continue; }
        const double n = NowMs(); if (wasVisible && n - last > 2000 && n - g_openedAt > 2000) { PostMessageW(g_hwnd, WM_DISPLAYCHANGE, 0, 0); resumeGrace = n + 1500; esc = 0; } wasVisible = true; last = n; const bool d = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0; if (d && !down) { esc = n; PostMessageW(g_hwnd, WM_APP_ESC, 0, 0); } down = d;
        if (esc && g_escUsed > esc - 300) esc = 0;   // it closed the second level of the grid, and the view stays
        if (esc && !g_closing && n - esc > 700) { if (n - g_renderBeat < 300 && n - g_uiBeat < 700 && ++ticks > 200) esc = 0; } else ticks = 0;   // reopened on purpose
        if (n < resumeGrace) continue; int code = 0; if (n - g_renderBeat > 1000) code = 101; else if (n - g_uiBeat > 1500) code = 102; else if (esc && n - esc > 2500 + std::max(g_exitMs.load(), g_testAnimMs.load())) code = 103;
        if (code) { TerminateProcess(GetCurrentProcess(), code); } } return 0;
}
static LONG WINAPI Crash(EXCEPTION_POINTERS*) { TerminateProcess(GetCurrentProcess(), 100); return EXCEPTION_EXECUTE_HANDLER; }

// Every key is a setting of its own, empty = not used. Again when the file has changed.
static bool g_traySet = false;
static void SetupKeys(const Config& c) {
    g_blockFullscreen = (int)c.F("block_fullscreen", 1, 0, 2); UnregisterHotKey(g_hwnd, HK_TOGGLE); g_hkName.clear(); IF_RECORDING(UnregisterHotKey(g_hwnd, HK_REC); g_recName.clear();) g_hkMod = g_hkKey = 0;
    std::string bad; auto name = [](const std::string& s) { return std::wstring(s.begin(), s.end()); };
    auto get = [&](const char* k, const char* def) { Key r; const std::string s = c.S(k, def); if (!s.empty() && !ParseKey(s, r.mod, r.vk)) { r = {}; bad += std::string(k) + " "; } return r; };
    const std::string lay = kWidgets ? c.S("layout_key", "Shift") : "";
    g_layTap = LoneMod(lay); g_layKey = {}; if (!g_layTap && !lay.empty() && !ParseKey(lay, g_layKey.mod, g_layKey.vk)) { g_layKey = {}; bad += "layout_key "; }
    const char* nav[kNavKeys][2] = {{"key_up", "W"}, {"key_down", "S"}, {"key_left", "A"}, {"key_right", "D"}, {"key_choose", "Space"}, {"key_leave", "Tab"}, {"key_desk_left", "Q"}, {"key_desk_right", "E"}}; for (int i = 0; i < kNavKeys; ++i) g_navKey[i] = get(nav[i][0], nav[i][1]);
    g_holdKey[0] = get("hold_next", "Tab"); g_holdKey[1] = get("hold_prev", "Shift+Tab");
    std::wstring hook; bool ok = false; std::string tried;
    g_pinDigits = c.F("pin_digits", 1) != 0; const bool useHook = c.F("enable_global_hook", 1) != 0; g_takeTab = useHook && c.F("take_win_tab", 1) != 0; g_takeAltTab = useHook && c.F("take_alt_tab", 0) != 0; const bool hooked = Hook(useHook); if (useHook && !hooked && g_layTap) tried += lay + " ";   // always: a lone Win and Win+Shift in the view come through it, too
    if (g_takeTab) { if (hooked) hook = L"Win+Tab"; else tried += "Win+Tab "; }
    if (g_takeAltTab) { if (hooked) { if (!hook.empty()) hook += L" / "; hook += L"Alt+Tab"; } else tried += "Alt+Tab "; }
    // One key and a spare; a list, as in older settings files, works too.
    std::string list = c.S("hotkey", "Win+Shift+Q") + "," + c.S("hotkey_spare", "Ctrl+Alt+D");
    for (size_t i = 0; i < list.size() && !ok;) {
        size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); std::string k = list.substr(i, e - i); i = e + 1; k.erase(0, k.find_first_not_of(' ')); if (k.empty()) continue;
        if (!ParseKey(k, g_hkMod, g_hkKey)) { bad += "hotkey "; continue; } if ((g_hkMod == MOD_WIN || g_hkMod == MOD_ALT || g_hkMod == (MOD_ALT | MOD_SHIFT)) && g_hkKey == VK_TAB) continue;   // that is take_win_tab
        if (!(g_hkMod == (MOD_CONTROL | MOD_ALT) && g_hkKey == 'J') && RegisterHotKey(g_hwnd, HK_TOGGLE, g_hkMod | MOD_NOREPEAT, g_hkKey)) { ok = true; g_hkName = name(k); } else tried += k + " ";
    }
    if (!hook.empty()) { g_hkName = ok ? hook + L" / " + g_hkName : hook; if (!ok) { g_hkMod = MOD_WIN; g_hkKey = VK_TAB; } ok = true; }
#ifdef DESKTOPTILT_RECORDING
    { const Key r = get("record_key", ""); if (r.vk) { const std::string s = c.S("record_key", ""); if (RegisterHotKey(g_hwnd, HK_REC, r.mod | MOD_NOREPEAT, r.vk)) g_recName = name(s); else Log(L"record key %hs unavailable", s.c_str()); } }
#endif
    Log(L"hotkey %ls (unavailable: %hs)", ok ? g_hkName.c_str() : L"none", tried.empty() ? "-" : tried.c_str()); if (!bad.empty()) Log(L"keys not understood: %hs", bad.c_str());
    Tray(g_traySet ? NIM_MODIFY : NIM_ADD); g_traySet = true; if (!ok) Tray(NIM_MODIFY, TR(L"没有可用的快捷键。请右键单击此图标，在“设置”中更改。", L"No shortcut is available. Right-click this icon and choose another one in Settings.")); else if (!bad.empty()) Tray(NIM_MODIFY, (TR(L"以下快捷键设置无效，未生效：", L"These shortcut settings are not valid and are not used: ") + name(bad)).c_str()); else if (!tried.empty()) Tray(NIM_MODIFY, (TR(L"首选快捷键已被占用，已改用 ", L"The preferred shortcut is in use. Using instead: ") + g_hkName).c_str());
}
// The settings file, looked at five times a second: only its time, which costs next to nothing. Keys
// count at once; how things look is read on every opening anyway. block_injected holds for the life of a
// process, so that one starts the program again.
static HANDLE g_mutex; static Config g_uiCfg;
static bool StartAfterExit() {
    const auto exe = ModulePath(); if (exe.empty()) return false;
    HANDLE parent = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &parent, SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0)) return false;
    wchar_t arg[64]{}; swprintf_s(arg, L" --restart-wait %llx", (UINT64)(UINT_PTR)parent);
    std::wstring line = L"\"" + exe + L"\"" + arg; SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size); std::vector<BYTE> storage(size);
    const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    STARTUPINFOEXW si{}; si.StartupInfo.cb = sizeof si; PROCESS_INFORMATION pi{}; BOOL ok = FALSE;
    if (size && InitializeProcThreadAttributeList(list, 1, 0, &size)) {
        if (UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &parent, sizeof parent, nullptr, nullptr)) {
            si.lpAttributeList = list;
            ok = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
        }
        DeleteProcThreadAttributeList(list);
    }
    CloseHandle(parent);
    if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    return ok != FALSE;
}
static bool AwaitOldProcess(const std::wstring& arg) {
    const wchar_t* p = arg.c_str() + 15; wchar_t* end = nullptr; const auto value = wcstoull(p, &end, 16);
    if (!value || p == end || *end) return false;
    const HANDLE parent = (HANDLE)(UINT_PTR)value;
    const bool ok = SameProgram(parent) && GetProcessId(parent) != GetCurrentProcessId() && WaitForSingleObject(parent, 15000) == WAIT_OBJECT_0;
    CloseHandle(parent); return ok;
}
static void CheckSettings() {
    static bool again = false;
    if (g_visible || g_r.open || g_altGesture || g_altView || g_navOn || g_quit || !g_traySet) return;
    if (g_uiCfg.Changed()) {
        const auto old = g_uiCfg.kv;
        if (g_uiCfg.Reload()) {
            g_blockFullscreen = (int)g_uiCfg.F("block_fullscreen", 1, 0, 2);
            auto differs = [&](const char* k) { const auto& kv = g_uiCfg.kv; const auto a = old.find(k), b = kv.find(k); return (a == old.end() ? "" : a->second) != (b == kv.end() ? "" : b->second); };
            if (differs("language")) { g_zh = ZhFor(g_uiCfg.S("language", "auto")); Tray(NIM_MODIFY); }
            bool keys = false; for (const char* k : {"take_win_tab", "take_alt_tab", "enable_global_hook", "pin_digits", "hotkey", "hotkey_spare", IF_RECORDING("record_key",) "layout_key", "key_up", "key_down", "key_left", "key_right", "key_choose", "key_leave", "key_desk_left", "key_desk_right", "hold_next", "hold_prev"}) keys |= differs(k); if (keys) { NavKeys(false); SetupKeys(g_uiCfg); }
            if (differs("block_injected")) again = true;
        }
    }
    if (!again IF_RECORDING(|| g_rec.Busy())) return; again = false;
    Log(L"starting again, for block_injected");
    // Keep the old mutex and hooks until its orderly shutdown. The successor waits for
    // the old process to actually exit instead of competing for its keys/windows.
    if (StartAfterExit()) { g_quit = true; SetEvent(g_watchWake); Post(CMD_QUIT); PostQuitMessage(0); }
    else { Log(L"restart could not be started; existing signature policy unchanged"); Tray(NIM_MODIFY, TR(L"无法重新启动，原有签名保护未更改", L"Could not restart. Existing signature protection is unchanged.")); }
}
// The name is taken: another copy is there, or something that only took the name. A command goes to its
// window. A copy run as administrator takes commands from administrators only (its message filter lets
// none through), so a command typed without those rights asks for them first. False: nothing to give
// way to, this one starts. That is when this one runs as administrator and the other does not, or there
// is no other: any program can take the name or open a window, and neither may keep the installed copy
// from starting.
static bool Elevated(HANDLE process) { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }
static bool GiveWay(WPARAM cmd, const std::wstring& args) {
    HWND h = nullptr; HANDLE p = nullptr;
    for (int i = 0; i < 50; ++i) {
        h = FindWindowW(kOverlayClass, nullptr);
        DWORD pid = 0; if (h) GetWindowThreadProcessId(h, &pid);
        p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid) : nullptr;
        if (p && SameProgram(p)) break;
        if (p) CloseHandle(p); p = nullptr; h = nullptr; Sleep(20);
    }
    if (!h || !p) { Log(L"instance lock exists but no matching program window; not starting another hook owner"); return true; }
    const bool told = cmd != CMD_TOGGLE;
    if (!told && Elevated(GetCurrentProcess()) && !Elevated(p)) {
        // Explicitly starting the same executable elevated may replace its normal instance.
        if (PostMessageW(h, WM_APP_CMD, CMD_QUIT, 0) && WaitForSingleObject(p, 8000) == WAIT_OBJECT_0) { CloseHandle(p); return false; }
        Log(L"existing instance did not exit; not starting a duplicate"); CloseHandle(p); return true;
    }
    CloseHandle(p);
    if (!PostMessageW(h, WM_APP_CMD, cmd, 0) && GetLastError() == ERROR_ACCESS_DENIED && told) {
        const auto exe = ModulePath(); if (!exe.empty()) ShellExecuteW(nullptr, L"runas", exe.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
    }
    return true;
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    TrueEnvironment();   // before anything is looked up: environment.h
    if (ModulePath().empty()) return 1;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!wcsncmp(cmd, L"--capture ", 10)) return CaptureMain(cmd);   // the helper that takes the pictures of the windows: capture.h
    std::wstring args = cmd; if (args.rfind(L"--restart-wait ", 0) == 0) { if (!AwaitOldProcess(args)) return 2; args.clear(); } auto has = [&](const wchar_t* s) { return args.find(s) != std::wstring::npos; };
    // Production builds accept only their ordinary control commands. No screenshot, crash or
    // hang-test entry points are reachable from the shipped (potentially elevated) executable.
#ifndef DESKTOPTILT_ENABLE_TESTS
    if (!args.empty() && args != L"--quit" && args != L"--layout" IF_RECORDING(&& args != L"--record")) return 2;
#else
    for (size_t i = args.find(L"--"); i != std::wstring::npos; i = args.find(L"--", i + 2)) if (!i || args[i - 1] == L' ') { const std::wstring a = args.substr(i, args.find(L' ', i) - i); bool known = a.compare(0, 7, L"--test-") == 0; for (const wchar_t* k : {L"--quit", L"--layout", IF_RECORDING(L"--record",) L"--bench", L"--align", L"--livealign", L"--desks", L"--deskshots", L"--pointer", L"--ptrshots", L"--shots", L"--force"}) known |= a == k; if (!known) return 2; }
#endif
    HANDLE mx = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); if (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_ACCESS_DENIED) {   // denied: the installed one, run as administrator
        if (GiveWay(has(L"--quit") ? CMD_QUIT : has(L"--layout") ? CMD_LAYOUT : IF_RECORDING(has(L"--record") ? CMD_REC :) CMD_TOGGLE, args)) { if (mx) CloseHandle(mx); return 0; }
        if (!mx) { mx = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); if (mx && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mx); return 0; } }
    } if (!mx) return 1; g_mutex = mx;
    if (has(L"--quit") IF_RECORDING(|| has(L"--record"))) return 0;   // these talk to a running one
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetUnhandledExceptionFilter(Crash); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Never run throttled just because whatever started it was.
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); DWORD_PTR pm, sm; if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) SetProcessAffinityMask(GetCurrentProcess(), sm);
    // Overlays and recorders load themselves into anything that draws with Direct3D and take this for
    // a game (NVIDIA shows its notice in the corner). Only files signed by Microsoft or certified by it,
    // which display drivers are, may load. Never silently restart without this protection.
    bool sealed = false; {
        Config c; c.Reload(); g_zh = ZhFor(c.S("language", "auto"));
        if (c.F("block_injected", 1) != 0) {
            PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY sp{}; sp.MicrosoftSignedOnly = 1;
            sealed = SetProcessMitigationPolicy(ProcessSignaturePolicy, &sp, sizeof sp) != 0;
            if (!sealed) { Log(L"binary signature policy unavailable (%lu)", GetLastError()); MessageBoxW(nullptr, TR(L"无法启用签名保护。为安全起见，DesktopTilt 未启动。", L"Signature protection could not be enabled. DesktopTilt has not started."), L"DesktopTilt", MB_ICONERROR); return 1; }
        }
    }
    g_capSealed = sealed; winrt::init_apartment(winrt::apartment_type::single_threaded); MoveFileExW((ExeDir() + L"DesktopTilt.log").c_str(), (ExeDir() + L"DesktopTilt.prev.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    g_r.cfg.Reload(); g_r.LoadTune(); g_r.grid = g_r.t.gridDef; g_zh = ZhFor(g_r.cfg.S("language", "auto")); g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); g_watchWake = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (!g_wake || !g_watchWake) return 1; g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = kOverlayClass; if (!RegisterClassW(&wc)) return 1;
    // Never activated: taking the focus would grey out the title bar of the active window, which
    // would be visible in the picture at both ends. Keys come in as hotkeys while it is up.
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"DesktopTilt", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, inst, nullptr);
    if (!g_hwnd) return 1;
    ChangeWindowMessageFilterEx(g_hwnd, g_taskbarMsg, MSGFLT_ALLOW, nullptr);   // as administrator: still hear explorer coming back. WM_APP_CMD is not let through: commands then come from administrators only (GiveWay)
    BOOL off = TRUE; DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off); SetPropW(g_hwnd, L"NonRudeHWND", (HANDLE)1);
    if (g_r.t.exclude && !has(L"--align ")) { if (!SetWindowDisplayAffinity(g_hwnd, WDA_EXCLUDEFROMCAPTURE)) { Log(L"cannot hide from capture (%lu): using a still picture", GetLastError()); g_r.cfg.kv["live"] = "0"; g_r.LoadTune(); } } else { g_r.cfg.kv["live"] = "0"; g_r.LoadTune(); }
    g_testPlain = has(L"--align ");
    if (!g_r.Init() || (sealed && has(L"--test-seal-fails"))) {
        if (sealed) Log(L"Direct3D initialization failed. Signature protection stays enabled.");

        MessageBoxW(nullptr, sealed ? TR(L"无法初始化 Direct3D，签名保护未降级。请查看 DesktopTilt.log；如确认驱动兼容问题，可在设置中手动关闭第三方组件注入保护。", L"Direct3D initialization failed. Signature protection was not downgraded. See DesktopTilt.log; if you confirm a driver compatibility issue, you may explicitly disable the protection in Settings.") : TR(L"无法初始化 Direct3D，详细信息请查看 DesktopTilt.log。", L"Direct3D could not be initialized. See DesktopTilt.log for details."), L"DesktopTilt", MB_ICONERROR); return 1; }
    g_uiCfg.Reload(); SetupKeys(g_uiCfg);
    IF_RECORDING(g_rec.done = RecordingEnded;)
    g_r.askWindows = [] { g_desks.Ask(); }; g_r.dropWindows = WakeWorker;   // the desks thread wakes the worker once it knows the desktops
    g_testNoDesks = has(L"--test-no-desks"); g_testHangDesks = has(L"--test-hang-desks");
    HANDLE watchdog = CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr); if (!watchdog) { Tray(NIM_DELETE); Hook(false); return 1; } std::thread worker(WorkerMain), desks(DeskMain), render([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); g_r.Loop(); if (g_visible) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; SetEvent(g_watchWake); } }), test;
#ifdef DESKTOPTILT_ENABLE_TESTS
    if (has(L"--bench") || has(L"--align ") || has(L"--shots") || has(L"--livealign") || has(L"--desks") || has(L"--pointer")) test = std::thread(TestMain, args); if (has(L"--test-hang-render")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangRender = 1; Post(CMD_LAYOUT); }).detach(); if (has(L"--test-hang-ui")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangUi = 1; }).detach(); if (has(L"--test-crash")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); *(volatile int*)8 = 1; }).detach();
#endif
    g_recent.Used(GetForegroundWindow()); const HWINEVENTHOOK recentHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, [](HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) { g_recent.Used(h); }, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    SetTimer(g_hwnd, 1, 1000, nullptr); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    ShowWindow(g_hwnd, SW_HIDE); g_visible = false; SetEvent(g_watchWake); IF_RECORDING(g_rec.Finish(6000);)   // a file that is not finished cannot be played
    g_quit = true; SetEvent(g_watchWake); Post(CMD_QUIT); { std::lock_guard<std::mutex> l(g_workM); } g_workCv.notify_all(); { std::lock_guard<std::mutex> l(g_desks.m); } g_desks.cv.notify_all();
    KillTimer(g_hwnd, 1); if (recentHook) UnhookWinEvent(recentHook); Tray(NIM_DELETE); ViewKeys(false); Hook(false); EndCaptureHelper();
    // Normally all owned threads finish and resources are released. A hung Explorer COM RPC
    // must not keep the program alive forever: hide the window first, then use the existing hard-exit fallback.
    const double deadline = NowMs() + 2500;
    auto join = [&](std::thread& thread) {
        if (!thread.joinable()) return true;
        const DWORD remain = (DWORD)std::max(0.0, deadline - NowMs());
        if (WaitForSingleObject(thread.native_handle(), remain) == WAIT_OBJECT_0) { thread.join(); return true; }
        thread.detach(); return false;
    };
    bool all = join(render); all = join(worker) && all; all = join(desks) && all; all = join(test) && all;
    all = WaitForSingleObject(watchdog, 200) == WAIT_OBJECT_0 && all; CloseHandle(watchdog);
    if (g_hook) { Hook(false); all = !g_hook && all; }
    if (!all) { TerminateProcess(GetCurrentProcess(), 0); return 0; }
    { std::lock_guard<std::mutex> l(g_r.setM); g_r.DropDevice(); }
    DestroyWindow(g_hwnd); CloseHandle(g_wake); CloseHandle(g_watchWake); if (g_mutex) CloseHandle(g_mutex);
    return 0;
}
