// UI thread: window, hotkeys, tray icon, full-screen check, watchdog, command line.
#pragma once
static std::wstring g_hkName IF_RECORDING(, g_recName); static bool g_escOk = false; static UINT g_taskbarMsg, g_shellMsg;

#include "keys.h"
#include "environment.h"
#include "launch.h"
#include "inifile.h"
#include "tray_menu.h"
static Key g_layKey;
static std::wstring Exe(HWND h) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return L"?"; wchar_t b[MAX_PATH] = {}; DWORD n = MAX_PATH; QueryFullProcessImageNameW(p, 0, b, &n); CloseHandle(p); std::wstring s = b; return s.substr(s.find_last_of(L'\\') + 1); }
// block_fullscreen: 1 = only a game that owns the screen, nothing can be shown over it; 2 = any full-screen window. The first is one state for
// the whole session, whichever monitor the game is on; the second is asked of the monitor the view would open on.
static bool FullscreenForeground(std::wstring& why) {
    QUERY_USER_NOTIFICATION_STATE q; if (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN) { why = L"exclusive full screen"; return true; }
    if (g_r.t.blockFs < 2) return false;
    HWND h = GetForegroundWindow(); if (!h || h == GetShellWindow() || h == GetDesktopWindow() || h == g_hwnd) return false; wchar_t c[64] = {}; GetClassNameW(h, c, 64); if (!wcscmp(c, L"WorkerW") || !wcscmp(c, L"Progman")) return false;
    RECT r; MONITORINFO m{sizeof m}; if (!GetWindowRect(h, &r) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &m) || !PtInRect(&m.rcMonitor, OpenAt())) return false;
    if (r.left > m.rcMonitor.left || r.top > m.rcMonitor.top || r.right < m.rcMonitor.right || r.bottom < m.rcMonitor.bottom) return false; const LONG st = GetWindowLongW(h, GWL_STYLE); if ((st & WS_MAXIMIZE) && (st & WS_CAPTION) == WS_CAPTION) return false;
    std::wstring e = Exe(h); for (const wchar_t* s : {L"explorer.exe", L"StartMenuExperienceHost.exe", L"SearchHost.exe", L"ShellExperienceHost.exe", L"ShellHost.exe", L"TextInputHost.exe"}) if (!_wcsicmp(e.c_str(), s)) return false; why = e; return true;
}
// Win+Tab belongs to Windows and cannot be registered, so it is taken on its way there. This runs for
// every key pressed: nothing slow in here, and a thread of its own. Windows does not call it while a
// window run as administrator is in front; the registered hotkey still works then.
// Win kept down after opening the view: Tab and Shift+Tab (hold_next, hold_prev) go through the cards,
// letting go of Win takes the chosen one. With a single Tab the view just stays.
static std::atomic<Key> g_holdKey[2]; static std::atomic<UINT> g_layTap{0}; static std::atomic<bool> g_takeTab{false}, g_takeAlt{false}, g_pinDigits{false};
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
// Shift was held for the right mouse button, which opens the menu of a window: then neither letting go of Shift nor of Win means anything.
static std::atomic<bool> g_shiftUsed{false};
static void Filler() { INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8; in[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, in, sizeof(INPUT)); }   // an unused key: after it, letting go of Win does not open Start, nor a lone Shift change the language of the input method
// ---- The keyboard is used in one of two ways, "keyboard" in the settings file. navigate: keys of their own work the view (key_up and so
// on), and nothing is typed. search: what the keys type goes into the search, and the keys that are left for the view are always the same:
// the arrows, Enter, Tab, and [ and ] for the desktops. It is a setting of its own, so the keys somebody has chosen stay as they are.
static const int kNavKeys = 8; static Key g_navKey[kNavKeys]; static std::atomic<bool> g_search{false};
// What a key types with the keyboard layout of the window in front, which is the one in use. 0: nothing. -1: nothing yet, an accent for
// the next letter. It is asked in a way that leaves the keyboard as it is (4; Windows 10 1607).
static int TypedChar(UINT vk, UINT scan, bool shift, bool altGr) {
    BYTE s[256] = {}; if (shift) s[VK_SHIFT] = s[VK_LSHIFT] = 0x80; if (altGr) s[VK_CONTROL] = s[VK_LCONTROL] = s[VK_MENU] = s[VK_RMENU] = 0x80; if (GetKeyState(VK_CAPITAL) & 1) s[VK_CAPITAL] = 1;
    wchar_t c[8] = {}; const int n = ToUnicodeEx(vk, scan, s, c, 8, 4, GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr))); return n < 0 ? -1 : n > 0 && c[0] >= L' ' && c[0] != 0x7F ? c[0] : 0;
}
// True: a key of the search, not to be passed on. again: it is still down from before.
static bool SearchKey(UINT vk, UINT scan, bool shift, bool altGr, bool again) {
    if (vk == VK_BACK) { Post(CMD_FIND, -1); return true; } const int c = TypedChar(vk, scan, shift, altGr); if (!c) return false;
    if (c == L'[' || c == L']') { if (!again) Post(CMD_STEP, c == L'[' ? -1 : 1); } else if (c > 0) Post(CMD_FIND, c); return true;   // the characters, not two places on the keyboard: where they take AltGr, AltGr it is
}
// Taken on the way to the window behind, as the view does not have the keyboard. A key that was taken as it went down is taken until it
// is up again, also when the view has gone meanwhile: Enter kept down would go on in the window that was chosen. If its way up was
// missed, that ends by itself (a key repeats after a second at the latest). Modified keys pass through except for Ctrl+Win+arrows in the desktop row.
static bool Typed(const KBDLLHOOKSTRUCT& k, bool down) {
    static double mine[256] = {}; const UINT v = k.vkCode & 255; const double now = NowMs(); const bool again = mine[v] > 0 && now - mine[v] < 1100, up = g_visible && !g_closing && !g_altView;
    const bool arrow = v == VK_LEFT || v == VK_RIGHT;
    if (!down) { mine[v] = 0; return again; } if (again && (!up || arrow || v == VK_RETURN)) { mine[v] = now; return true; } mine[v] = 0; if (!up || (!arrow && !g_search)) return false;
    auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; }; const bool altGr = on(VK_RMENU) && on(VK_LCONTROL) && !on(VK_LMENU) && !on(VK_RCONTROL);
    const bool win = on(VK_LWIN) || on(VK_RWIN);
    if (arrow) {
        if (!win || !g_slideKeys || !on(VK_CONTROL) || on(VK_MENU) || on(VK_SHIFT)) return false;
        mine[v] = now; Filler(); Post(CMD_STEP, v == VK_LEFT ? -1 : 1); return true;
    }
    if (win || (!altGr && (on(VK_CONTROL) || on(VK_MENU)))) return false;
    if (v == VK_RETURN) Post(CMD_PICK, 0, 1); else if (v != VK_DELETE && v != VK_HOME && v != VK_END && !SearchKey(v, k.scanCode, on(VK_SHIFT), altGr, again)) return false;   // Delete, Home and End do nothing here, and nothing to the window behind either
    mine[v] = now; return true;
}
// The same keys as hotkeys, for the moment before the view is up, when the hook leaves them alone. (While a window run as administrator
// is in front of a DesktopTilt that is not, neither gets a single key. That is so with the keys of navigate as well.)
static const int HK_TYPE = 1024;   // and the next 511: the key, and 256 more with Shift
static void TypeKeys(bool on) {
    static std::vector<int> have; if (!on) { for (int i : have) UnregisterHotKey(g_hwnd, i); have.clear(); return; } if (!have.empty()) return;
    auto take = [&](UINT v) { for (UINT s : {0u, 256u}) if (RegisterHotKey(g_hwnd, HK_TYPE + v + s, s ? MOD_SHIFT : 0, v)) have.push_back(HK_TYPE + v + s); };
    for (UINT v = 'A'; v <= 'Z'; ++v) take(v); for (UINT v = '0'; v <= '9'; ++v) take(v); for (UINT v = VK_NUMPAD0; v <= VK_DIVIDE; ++v) take(v); for (UINT v = VK_OEM_1; v <= VK_OEM_3; ++v) take(v); for (UINT v = VK_OEM_4; v <= VK_OEM_8; ++v) take(v); for (UINT v : {VK_SPACE, VK_BACK, VK_OEM_102}) take(v);
}
// Alt+Tab only while enabled; Ctrl+Alt+Tab and exclusive fullscreen stay native.
static bool AltInput(const KBDLLHOOKSTRUCT& k, bool down) {
    using namespace alt_switch;
    static Gesture gesture;
    auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    alt_switch::Key key = alt_switch::Key::Other;
    if (k.vkCode == VK_TAB) key = alt_switch::Key::Tab;
    else if (k.vkCode == VK_ESCAPE) key = alt_switch::Key::Escape;
    else if (k.vkCode == VK_LEFT) key = alt_switch::Key::Left;
    else if (k.vkCode == VK_RIGHT) key = alt_switch::Key::Right;
    else if (k.vkCode == VK_UP) key = alt_switch::Key::Up;
    else if (k.vkCode == VK_DOWN) key = alt_switch::Key::Down;
    else if (k.vkCode == VK_RETURN) key = alt_switch::Key::Enter;
    else if (k.vkCode == VK_SPACE) key = alt_switch::Key::Space;
    else if (!down && (k.vkCode == VK_MENU || (k.vkCode == VK_LMENU && !on(VK_RMENU)) || (k.vkCode == VK_RMENU && !on(VK_LMENU)))) key = alt_switch::Key::LastAltUp;
    else if (k.vkCode == VK_CONTROL || k.vkCode == VK_LCONTROL || k.vkCode == VK_RCONTROL || k.vkCode == VK_LWIN || k.vkCode == VK_RWIN) key = alt_switch::Key::ConflictingModifier;
    // Alt was let go of where this is not called, as at a UAC prompt or on the lock screen: the view goes, and the keys are the windows' again.
    if (gesture.busy() && key != alt_switch::Key::LastAltUp && !on(VK_MENU) && !(k.flags & LLKHF_ALTDOWN) && gesture.event(alt_switch::Key::LastAltUp, false, false, false, false, false).action == Action::Commit) PostMessageW(g_hwnd, WM_APP_ALT, static_cast<WPARAM>(Action::Cancel), 1);
    if (down && (k.vkCode == VK_MENU || k.vkCode == VK_LMENU || k.vkCode == VK_RMENU) && !on(VK_MENU)) gesture.fresh_alt();
    // Windows does not see the Tab that is taken here, only Alt and Shift: by themselves those change the language of the input
    // method, when one of them is let go of. So another key comes in between, every time.
    if (!down && gesture.busy() && (key == alt_switch::Key::LastAltUp || k.vkCode == VK_SHIFT || k.vkCode == VK_LSHIFT || k.vkCode == VK_RSHIFT)) Filler();
    if (key == alt_switch::Key::Other) return false;
    const bool tabDown = key == alt_switch::Key::Tab && down;
    const bool alt = tabDown && (on(VK_MENU) || (k.flags & LLKHF_ALTDOWN)), shift = tabDown && on(VK_SHIFT), conflict = tabDown && (on(VK_CONTROL) || on(VK_LWIN) || on(VK_RWIN));
    bool offer = false;
    if (alt && !conflict && !gesture.busy() && g_takeAlt && g_workReady && (!g_visible || g_altView)) {
        std::wstring why; offer = !g_r.t.blockFs || !FullscreenForeground(why);
    }
    Result r = gesture.event(key, down, alt, shift, conflict, offer);
    if (r.action != Action::None) {
        if (!PostMessageW(g_hwnd, WM_APP_ALT, static_cast<WPARAM>(r.action), r.direction)) {
            if (r.action == Action::Begin) { gesture.rejected_begin(); return false; }
            gesture.abort();
        } else if (r.action == Action::Begin || r.action == Action::Step) Filler();
    }
    return r.swallow;
}
static LRESULT CALLBACK KeyHook(int code, WPARAM w, LPARAM l) {
    static bool win = false, hold = false, used = false; static DWORD held = 0; static int steps = 0, lone = 0; static double at = 0, picked = -1e9; const auto* k = (const KBDLLHOOKSTRUCT*)l; if (code != HC_ACTION) return CallNextHookEx(nullptr, code, w, l);
    const bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    LayoutTap(*k, down); if (k->vkCode == 0xE8) return CallNextHookEx(nullptr, code, w, l);
    if (AltInput(*k, down)) return 1;
    // lone 3: Win is still down after such a click, and only the filler is due. used: Shift is, and letting go of it alone would change the
    // language of the input method. This looks at the keys as they were before the one that comes now.
    if (g_shiftUsed.exchange(false)) { used = on(VK_SHIFT); hold = false; steps = 0; if (lone) lone = 3; }
    if (used && !down && (k->vkCode == VK_LSHIFT || k->vkCode == VK_RSHIFT || k->vkCode == VK_SHIFT)) { used = false; Filler(); return CallNextHookEx(nullptr, code, w, l); }
    if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
        if (down) { if (!win) { hold = false; lone = g_visible && !g_closing && !on(VK_CONTROL) && !on(VK_MENU) ? used ? 3 : on(VK_SHIFT) ? 2 : 1 : 0; } win = true; }
        else { if (hold && steps) { picked = NowMs(); PostMessageW(g_hwnd, WM_APP_HOLD, 0, 0); } else if (lone) { Filler(); if (g_visible && !g_closing && lone < 3) PostMessageW(g_hwnd, lone == 2 ? WM_HOTKEY : WM_APP_ESC, lone == 2 ? HK_LAYOUT : 1, 0); } win = hold = false; lone = 0; }
        return CallNextHookEx(nullptr, code, w, l); }
    if (lone) { const bool shift = k->vkCode == VK_LSHIFT || k->vkCode == VK_RSHIFT || k->vkCode == VK_SHIFT; if (!shift) { if (down) lone = 0; } else if (!down) Filler(); else if (lone < 3) lone = 2; }
    const Key hk[2] = {g_holdKey[0], g_holdKey[1]};
    if (Typed(*k, down)) return 1;
    // Win kept down and a digit: a pinned window. The taskbar, whose keys these are otherwise, does not get them while the view is
    // up. Without Win the digits are hotkeys (NavKeys), or typed.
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
    std::wstring why; if (!more && !g_visible && g_r.t.blockFs && FullscreenForeground(why)) return CallNextHookEx(nullptr, code, w, l);   // a game keeps the system's Win+Tab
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
static DWORD WINAPI HookThread(void* ok) {
    MSG q; PeekMessageW(&q, nullptr, 0, 0, PM_NOREMOVE); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, KeyHook, GetModuleHandleW(nullptr), 0); *(int*)ok = h ? 1 : -1; if (!h) return 0; HHOOK wheel = nullptr; MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.hwnd || m.message != kWheelHook) { DispatchMessageW(&m); continue; }
        if (m.wParam && !wheel) { wheel = SetWindowsHookExW(WH_MOUSE_LL, WheelHook, GetModuleHandleW(nullptr), 0); if (!wheel) Log(L"cannot take the wheel (%lu): it scrolls only where Windows sends it to the view", GetLastError()); }
        else if (!m.wParam && wheel) { UnhookWindowsHookEx(wheel); wheel = nullptr; }
    }
    if (wheel) UnhookWindowsHookEx(wheel); UnhookWindowsHookEx(h); return 0;
}
static HANDLE g_hook; static DWORD g_hookId;
static bool Hook(bool on) {   // true: it is there
    if (on == (g_hook != nullptr)) return on;
    if (!on) { PostThreadMessageW(g_hookId, WM_QUIT, 0, 0); WaitForSingleObject(g_hook, 1000); CloseHandle(g_hook); g_hook = nullptr; return false; }
    static int hooked; hooked = 0; g_hook = CreateThread(nullptr, 0, HookThread, &hooked, 0, &g_hookId); for (int w = 0; !*(volatile int*)&hooked && w < 200; ++w) Sleep(5); if (hooked > 0) return true; CloseHandle(g_hook); g_hook = nullptr; return false;
}
// Up, down, left, right, choose, choose or leave, the desktop on the left and on the right, and the layout key unless it is a lone
// Shift: plain keys, so only while the view is up and not on its way back.
static const int HK_PIN = 64;   // and the next nine
static bool g_navOn = false;
static void NavKeys(bool on) {   // those for the desktops first: a key that is set for two things stays theirs
    on = on && !g_altView; if (on == g_navOn) return; g_navOn = on; if (g_layKey.vk) { if (!on) UnregisterHotKey(g_hwnd, HK_LAYOUT); else RegisterHotKey(g_hwnd, HK_LAYOUT, g_layKey.mod | MOD_NOREPEAT, g_layKey.vk); }
    for (int i : {6, 7, 0, 1, 2, 3, 4, 5}) if (g_navKey[i].vk) { if (!on) UnregisterHotKey(g_hwnd, HK_NAV + i); else if (!RegisterHotKey(g_hwnd, HK_NAV + i, g_navKey[i].mod | (i < 4 ? 0 : MOD_NOREPEAT), g_navKey[i].vk)) Log(L"key %d is taken by another program", i); }
    static bool pins = false; const bool digits = g_pinDigits && !g_search; if (on ? digits : pins) for (int i = 0; i < 10; ++i) { if (on) RegisterHotKey(g_hwnd, HK_PIN + i, MOD_NOREPEAT, i < 9 ? '1' + i : '0'); else UnregisterHotKey(g_hwnd, HK_PIN + i); } pins = on && digits; TypeKeys(on && g_search);   // one that is a key above already stays that
}
// Up, down and Enter, only while there is a menu. A key that is set for up, down or Space works in it, too, and this one is then taken already.
static const int HK_MENU = 80;   // and the next two
static void MenuKeys(bool on) { static bool now = false; if (on == now) return; now = on; const UINT k[3] = {VK_UP, VK_DOWN, VK_RETURN}; for (int i = 0; i < 3; ++i) if (on) RegisterHotKey(g_hwnd, HK_MENU + i, i < 2 ? 0 : MOD_NOREPEAT, k[i]); else UnregisterHotKey(g_hwnd, HK_MENU + i); }
// The view goes in front of everything when it opens, but the taskbar can come back in front of it later: explorer keeps it behind a
// full-screen window and brings it to the front again when that one is no longer on screen, as after a switch to another desktop (#6). Windows
// tells at once when the order of the windows changes, and the view goes back in front. Only the taskbar: two programs that both insist would never stop.
static void StayInFront() {
    if (!g_visible) return; RECT me, r; if (!GetWindowRect(g_hwnd, &me)) return; int n = 0;
    for (HWND h = GetTopWindow(nullptr); h && h != g_hwnd && n < 1000; h = GetWindow(h, GW_HWNDNEXT), ++n) {
        wchar_t c[32] = {}; GetClassNameW(h, c, 32); if ((wcscmp(c, L"Shell_TrayWnd") && wcscmp(c, L"Shell_SecondaryTrayWnd")) || !GetWindowRect(h, &r) || !IntersectRect(&r, &r, &me)) continue;
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER); Log(L"the taskbar came in front of the view: back behind it"); return;
    }
}
static void WatchOrder(bool on) {
    static HWINEVENTHOOK hook = nullptr; if (on == (hook != nullptr)) return; if (!on) { UnhookWinEvent(hook); hook = nullptr; return; }
    hook = SetWinEventHook(EVENT_OBJECT_REORDER, EVENT_OBJECT_REORDER, nullptr, [](HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) { if (h == GetDesktopWindow()) StayInFront(); }, 0, 0, WINEVENT_OUTOFCONTEXT);
}
static void ViewKeys(bool on) {
    if (on) { if (!g_escOk) { g_escOk = RegisterHotKey(g_hwnd, HK_ESC, MOD_NOREPEAT, VK_ESCAPE) != 0; if (!g_escOk) Log(L"Esc is taken by another program; the watchdog polls it instead"); } }
    else { UnregisterHotKey(g_hwnd, HK_ESC); g_escOk = false; }
    NavKeys(on); if (!on) MenuKeys(false); if (g_hook) PostThreadMessageW(g_hookId, kWheelHook, on, 0); WatchOrder(on);
}
static void Toggle() {
    traymenu::Close(true);
    if (!g_visible) { std::wstring w; if (g_r.t.blockFs && FullscreenForeground(w)) { Log(L"ignored: full screen (%ls)", w.c_str()); return; } g_uiBeat = NowMs(); ViewKeys(true); } Post(CMD_TOGGLE);
}
static std::wstring WithKey(std::wstring text, const std::wstring& key) { return key.empty() ? text : text + TR(L"（", L" (") + key + TR(L"）", L")"); }
static void Tray(DWORD op, const wchar_t* balloon = nullptr, bool warn = true) {
    static const HICON icon = [] { const UINT d = GetDpiForSystem(); return (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIcon), IMAGE_ICON, GetSystemMetricsForDpi(SM_CXSMICON, d), GetSystemMetricsForDpi(SM_CYSMICON, d), 0); }();
    NOTIFYICONDATAW n{sizeof n}; n.hWnd = g_hwnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; n.uCallbackMessage = WM_APP_TRAY; n.hIcon = icon; const wchar_t* state = L""; IF_RECORDING(if (g_rec.Busy()) state = TR(L" · 正在录制", L" · Recording");) _snwprintf_s(n.szTip, _TRUNCATE, L"%ls%ls", WithKey(L"DesktopTilt", g_hkName).c_str(), state);
    if (balloon) { n.uFlags |= NIF_INFO; n.dwInfoFlags = warn ? NIIF_WARNING : NIIF_INFO; wcscpy_s(n.szInfoTitle, L"DesktopTilt"); wcsncpy_s(n.szInfo, balloon, _TRUNCATE); } Shell_NotifyIconW(op, &n);
}
static void CheckSettings(); static int g_menuFrom = -1;   // where the right button went down with Shift held, or -1
static bool Inside(HWND h, LPARAM l) { RECT r; const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; return GetClientRect(h, &r) && PtInRect(&r, p); }   // with a button down the mouse is followed onto other monitors, too
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbarMsg && m) { Tray(NIM_ADD); return 0; }
    if (m == g_shellMsg && m) { if ((w & 0x7FFF) == HSHELL_WINDOWACTIVATED) g_recent.Look(); return 0; }
    switch (m) {
    case WM_HOTKEY: if (w >= HK_TYPE) { const UINT v = ((UINT)w - HK_TYPE) & 255; if (g_search) SearchKey(v, MapVirtualKeyW(v, MAPVK_VK_TO_VSC), w >= HK_TYPE + 256, false, false); } else if (w == HK_TOGGLE) Toggle(); else if (w == HK_ESC) Post(CMD_BACK); else if (w >= HK_PIN && w < HK_PIN + 10) Post(CMD_PIN, (int)w - HK_PIN + 1); else if (w >= HK_MENU && w < HK_MENU + 3) Post(CMD_MENUKEY, w == HK_MENU ? -1 : w == HK_MENU + 1 ? 1 : 0); else if (w == HK_LAYOUT) Post(CMD_LAYOUT); IF_RECORDING(else if (w == HK_REC) Post(CMD_REC);) else if (w == HK_NAV || w == HK_NAV + 1) Post(CMD_NAV, w == HK_NAV ? -1 : 1); else if (w == HK_NAV + 2 || w == HK_NAV + 3) Post(CMD_SIDE, w == HK_NAV + 2 ? -1 : 1); else if (w == HK_NAV + 4 || w == HK_NAV + 5) Post(CMD_PICK, w == HK_NAV + 5, 1); else if (w == HK_NAV + 6 || w == HK_NAV + 7) Post(CMD_STEP, w == HK_NAV + 6 ? -1 : 1); return 0;
    case WM_APP_STATE: { ViewKeys(w != 0 || g_visible); POINT p; if (g_r.t.ownPtr && GetCursorPos(&p)) SetCursorPos(p.x, p.y); return 0; }   // makes the window under the mouse choose the pointer now, not on the next move
    case WM_APP_PTR: if (g_over) SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return 0;
    case WM_APP_ESC: Post(CMD_BACK, w ? 2 : 1); return 0;   // w: Win by itself, not Esc
    case WM_APP_HOLD: if (w == 3) Post(CMD_PIN, (int)l); else if (w) Post(CMD_NAV, w == 1 ? 1 : -1, 1); else Post(CMD_PICK); return 0;
    case WM_APP_ALT: if (w == static_cast<WPARAM>(alt_switch::Action::Begin)) g_uiBeat = NowMs(); Post(CMD_ALT, (int)w, (int)l); return 0;
    case WM_APP_NAV: NavKeys(w != 0 && g_visible); return 0;
    case WM_APP_MENU: MenuKeys(w != 0 && g_visible); return 0;
#ifdef DESKTOPTILT_RECORDING
    case WM_APP_REC: { decltype(g_recEnd.q) q; { std::lock_guard<std::mutex> k(g_recEnd.m); q.swap(g_recEnd.q); } for (auto& e : q) if (!g_quit) Tray(NIM_MODIFY, e.first ? (TR(L"录制已保存：", L"Recording saved: ") + e.second).c_str() : TR(L"录制失败，详细信息请查看 DesktopTilt.log。", L"Recording failed. See DesktopTilt.log for details."), !e.first); return 0; }
#endif
    case WM_APP_CMD: if (w != CMD_TOGGLE && w != CMD_QUIT && w != CMD_LAYOUT IF_RECORDING(&& w != CMD_REC)) return 0;   // any program with the rights of this one may send this; with fewer, Windows keeps it from arriving
        if (w == CMD_TOGGLE) Toggle(); else if (w == CMD_QUIT) { g_quit = true; Post(CMD_QUIT); PostQuitMessage(0); } else Post((int)w, (int)l); return 0;
    case traymenu::kPickMessage: {
        const int r = static_cast<int>(w);
        if (r == 1 && !Launch(ExeDir() + L"DesktopTiltSettings.exe", L"", ExeDir())) Launch(SystemFolder() + L"notepad.exe", L"\"" + g_r.cfg.path + L"\"");
        if (r == 2) SendMessageW(h, WM_APP_CMD, CMD_QUIT, 0);
        IF_RECORDING(if (r == 3) Post(CMD_REC);)
        return 0;
    }
    case WM_APP_TRAY:
        if (l == WM_RBUTTONUP || l == WM_LBUTTONUP) {
            POINT p; GetCursorPos(&p);
            if (traymenu::IsOpen()) { traymenu::Close(true); return 0; }
            std::vector<traymenu::Item> items;
            IF_RECORDING(items.push_back({3, g_rec.Busy() ? TR(L"停止录制", L"Stop recording") : TR(L"开始录制", L"Start recording"), g_recName, false}); items.push_back({0, L"", L"", true});)
            items.push_back({1, TR(L"设置", L"Settings"), L"", false});
            items.push_back({0, L"", L"", true});
            items.push_back({2, TR(L"退出", L"Exit"), L"", false});
            traymenu::Open(h, items, p);
        }
        return 0;
    case WM_TIMER: g_uiBeat = NowMs(); CheckSettings();
        if (const int lay = g_layoutSave.exchange(-1); lay >= 0) { IniFile f; f.path = g_r.cfg.path; const char* v = lay ? "grid" : "tilt"; if (f.Load() && f.Get("layout") != v) { f.Set("layout", v); if (!f.Save()) Log(L"the layout could not be kept in the settings file"); } }   // the layout chosen in the view: the next time opens in it
        if (g_testHangUi && g_visible) Sleep(INFINITE); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: g_over = g_ours = true; SetCursor(g_ownPtr ? nullptr : LoadCursorW(nullptr, g_hand ? IDC_HAND : IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: { const bool in = Inside(h, l); g_over = in; g_ours = true; g_mx = in ? GET_X_LPARAM(l) : -1; g_my = GET_Y_LPARAM(l); if (GetCapture() == h) { SetCursor(in && g_ownPtr ? nullptr : LoadCursorW(nullptr, IDC_ARROW)); if (!(w & MK_LBUTTON)) ReleaseCapture(); } TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); SetEvent(g_wake); return 0; }
    case WM_MOUSELEAVE: g_mx = -1; g_over = false; SetEvent(g_wake); return 0;
    case WM_LBUTTONDOWN: if (g_visible) { Post(CMD_DOWN, GET_X_LPARAM(l), GET_Y_LPARAM(l)); SetCapture(h); g_held = true; } return 0;   // a card can be dragged from here on; everything else acts when the button is let go of
    case WM_LBUTTONUP: if (Inside(h, l)) Post(CMD_CLICK, GET_X_LPARAM(l), GET_Y_LPARAM(l)); ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: g_held = false; Post(CMD_DRAGEND); return 0;   // also after every click, which has been dealt with by then; and when Windows takes the mouse away in the middle of a drag
    // The right button, wherever it is: one step back, as Esc. With Shift held as it goes down: the menu of the window there, also if Shift is let go of first.
    case WM_RBUTTONDOWN: g_menuFrom = -1; if (!g_held && !g_altView && ((w & MK_SHIFT) || (GetAsyncKeyState(VK_SHIFT) & 0x8000))) { g_menuFrom = (int)l; g_shiftUsed = true; } return 0;
    case WM_RBUTTONUP: if (g_menuFrom == -1) Post(CMD_BACK, 2); else if (Inside(h, l)) Post(CMD_MENU, g_menuFrom, (int)l); g_menuFrom = -1; return 0;
    case WM_MOUSEWHEEL: Post(CMD_WHEEL, GET_WHEEL_DELTA_WPARAM(w)); return 0;
    case WM_DISPLAYCHANGE: traymenu::Close(true); if (g_visible) Post(CMD_ABORT); else Post(CMD_PARK); return 0;
    case WM_ERASEBKGND: return 1; case WM_PAINT: ValidateRect(h, nullptr); return 0; case WM_CLOSE: Post(CMD_CLOSE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
// Only kernel calls in here: it has to work when any lock in the process is stuck. Killing the
// process is what removes the window; DWM shows the real desktop again on the next frame.
static DWORD WINAPI Watchdog(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); bool down = false; double esc = 0; int ticks = 0;
    for (;;) { Sleep(30); if (!g_visible) { esc = 0; down = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0; continue; }
        const double n = NowMs(); const bool d = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0; if (d && !down) { esc = n; PostMessageW(g_hwnd, WM_APP_ESC, 0, 0); } down = d;
        if (esc && g_escUsed > esc - 300) esc = 0;   // it closed the second level of the grid, and the view stays
        if (esc && !g_closing && n - esc > 700) { if (n - g_renderBeat < 300 && n - g_uiBeat < 700 && ++ticks > 200) esc = 0; } else ticks = 0;   // reopened on purpose
        int code = 0; if (n - g_renderBeat > 1000) code = 101; else if (n - g_uiBeat > 1500) code = 102; else if (esc && n - esc > 2500 + g_r.t.exit) code = 103;
        if (code) { TerminateProcess(GetCurrentProcess(), code); } }
}
static LONG WINAPI Crash(EXCEPTION_POINTERS*) { TerminateProcess(GetCurrentProcess(), 100); return EXCEPTION_EXECUTE_HANDLER; }

// Every key is a setting of its own, empty = not used. Again when the file has changed.
static bool g_traySet = false;
static void SetupKeys(const Config& c) {
    UnregisterHotKey(g_hwnd, HK_TOGGLE); g_hkName.clear(); IF_RECORDING(UnregisterHotKey(g_hwnd, HK_REC); g_recName.clear();) g_hkMod = g_hkKey = 0;
    std::string bad; auto name = [](const std::string& s) { return std::wstring(s.begin(), s.end()); };
    auto get = [&](const char* k, const char* def) { Key r; const std::string s = c.S(k, def); if (!s.empty() && !ParseKey(s, r.mod, r.vk)) { r = {}; bad += std::string(k) + " "; } return r; };
    const std::string lay = kWidgets ? c.S("layout_key", "Shift") : "";
    g_layTap = LoneMod(lay); g_layKey = {}; if (!g_layTap && !lay.empty() && !ParseKey(lay, g_layKey.mod, g_layKey.vk)) { g_layKey = {}; bad += "layout_key "; }
    const char* nav[kNavKeys][2] = {{"key_up", "W"}, {"key_down", "S"}, {"key_left", "A"}, {"key_right", "D"}, {"key_choose", "Space"}, {"key_leave", "Tab"}, {"key_desk_left", "Q"}, {"key_desk_right", "E"}}; for (int i = 0; i < kNavKeys; ++i) g_navKey[i] = get(nav[i][0], nav[i][1]);
    g_search = c.S("keyboard", "navigate") == "search"; if (g_search) { const UINT fixed[kNavKeys] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_TAB}; for (int i = 0; i < kNavKeys; ++i) g_navKey[i] = {0, fixed[i]}; }
    g_holdKey[0] = get("hold_next", "Tab"); g_holdKey[1] = get("hold_prev", "Shift+Tab");
    std::wstring hook; bool ok = false; std::string tried;
    g_pinDigits = c.F("pin_digits", 1) != 0; g_takeTab = c.F("take_win_tab", 1) != 0; g_takeAlt = c.F("take_alt_tab", 0) != 0; const bool hooked = Hook(true); if (!hooked && g_layTap) tried += lay + " ";   // always: a lone Win and Win+Shift in the view come through it, too
    if (g_takeTab) { if (hooked) hook = L"Win+Tab"; else tried += "Win+Tab "; }
    // One key and a spare; a list, as in older settings files, works too.
    std::string list = c.S("hotkey", "Win+Shift+Q") + "," + c.S("hotkey_spare", "Ctrl+Alt+D");
    for (size_t i = 0; i < list.size() && !ok;) {
        size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); std::string k = list.substr(i, e - i); i = e + 1; k.erase(0, k.find_first_not_of(' ')); if (k.empty()) continue;
        if (!ParseKey(k, g_hkMod, g_hkKey)) { bad += "hotkey "; continue; } if (g_hkMod == MOD_WIN && g_hkKey == VK_TAB) continue;   // that is take_win_tab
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
static HANDLE g_mutex; static std::wstring g_args; static Config g_uiCfg;
static void CheckSettings() {
    static FILETIME last{}; if (g_visible || g_quit || !g_traySet) return; WIN32_FILE_ATTRIBUTE_DATA d{}; if (!GetFileAttributesExW(g_uiCfg.path.c_str(), GetFileExInfoStandard, &d)) return;
    const bool still = !CompareFileTime(&d.ftLastWriteTime, &last); last = d.ftLastWriteTime; if (!still) return;   // being written: the next time
    static bool again = false; const std::map<std::string, std::string> old = g_uiCfg.kv;
    if (g_uiCfg.Reload()) {
        auto differs = [&](const char* k) { const auto& kv = g_uiCfg.kv; const auto a = old.find(k), b = kv.find(k); return (a == old.end() ? "" : a->second) != (b == kv.end() ? "" : b->second); };
        if (differs("language")) { g_zh = ZhFor(g_uiCfg.S("language", "auto")); Tray(NIM_MODIFY); }
        bool keys = false; for (const char* k : {"keyboard", "take_win_tab", "take_alt_tab", "pin_digits", "hotkey", "hotkey_spare", IF_RECORDING("record_key",) "layout_key", "key_up", "key_down", "key_left", "key_right", "key_choose", "key_leave", "key_desk_left", "key_desk_right", "hold_next", "hold_prev"}) keys |= differs(k); if (keys) { NavKeys(false); SetupKeys(g_uiCfg); }
        if (differs("block_injected")) again = true;
    }
    if (!again IF_RECORDING(|| g_rec.Busy())) return; again = false;
    Log(L"starting again, for block_injected"); Hook(false); UnregisterHotKey(g_hwnd, HK_TOGGLE); IF_RECORDING(UnregisterHotKey(g_hwnd, HK_REC);) CloseHandle(g_mutex); g_mutex = nullptr;
    std::wstring args = g_args; if (const size_t u = args.find(L"--unsealed"); u != std::wstring::npos) args.erase(u, 10); wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring line = L"\"" + std::wstring(exe) + L"\" " + args; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { g_quit = true; Post(CMD_QUIT); PostQuitMessage(0); } else { g_mutex = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); SetupKeys(g_uiCfg); }
}
// The name is taken: another copy is there, or something that only took the name. A command goes to its
// window. A copy run as administrator takes commands from administrators only (its message filter lets
// none through), so a command typed without those rights asks for them first. False: nothing to give
// way to, this one starts. That is when this one runs as administrator and the other does not, or there
// is no other: any program can take the name or open a window, and neither may keep the installed copy
// from starting.
static bool Elevated(HANDLE process) { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }
static bool GiveWay(WPARAM cmd, const std::wstring& args) {
    HWND h = FindWindowW(kOverlayClass, nullptr); const bool told = cmd != CMD_TOGGLE;
    if (!told && Elevated(GetCurrentProcess())) {
        for (int i = 0; !h && i < 25; ++i) { Sleep(20); h = FindWindowW(kOverlayClass, nullptr); }   // one that is only just starting
        DWORD pid = 0; if (h) GetWindowThreadProcessId(h, &pid); const HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid) : nullptr; const bool peer = p && Elevated(p);
        if (!peer && h) { PostMessageW(h, WM_APP_CMD, CMD_QUIT, 0); if (p) WaitForSingleObject(p, 8000); }   // it lets go of the keys when it is gone
        if (p) CloseHandle(p); if (!peer) return false;
    }
    if (h && !PostMessageW(h, WM_APP_CMD, cmd, 0) && GetLastError() == ERROR_ACCESS_DENIED && told) { wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); ShellExecuteW(nullptr, L"runas", exe, args.c_str(), nullptr, SW_SHOWNORMAL); }   // the prompt; "runas" is the one thing only ShellExecute does
    return true;
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    TrueEnvironment();   // before anything is looked up: environment.h
    if (!wcsncmp(cmd, L"--capture ", 10)) return CaptureMain(cmd);   // the helper that takes the pictures of the windows: capture.h
    const std::wstring args = cmd; auto has = [&](const wchar_t* s) { return args.find(s) != std::wstring::npos; };
    // A switch that this build does not have does nothing: it neither opens the view of a running one nor starts one.
    for (size_t i = args.find(L"--"); i != std::wstring::npos; i = args.find(L"--", i + 2)) if (!i || args[i - 1] == L' ') { const std::wstring a = args.substr(i, args.find(L' ', i) - i); bool known = a.compare(0, 7, L"--test-") == 0; for (const wchar_t* k : {L"--quit", L"--layout", IF_RECORDING(L"--record",) L"--bench", L"--align", L"--livealign", L"--desks", L"--deskshots", L"--find", L"--findshots", L"--fit", L"--fitshots", L"--pointer", L"--ptrshots", L"--shots", L"--force", L"--unsealed"}) known |= a == k; if (!known) return 2; }
    HANDLE mx = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); if (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_ACCESS_DENIED) {   // denied: the installed one, run as administrator
        if (GiveWay(has(L"--quit") ? CMD_QUIT : has(L"--layout") ? CMD_LAYOUT : IF_RECORDING(has(L"--record") ? CMD_REC :) CMD_TOGGLE, args)) return 0; } g_mutex = mx; g_args = args;
    if (has(L"--quit") IF_RECORDING(|| has(L"--record"))) return 0;   // these talk to a running one
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetUnhandledExceptionFilter(Crash); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Never run throttled just because whatever started it was.
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); DWORD_PTR pm, sm; if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) SetProcessAffinityMask(GetCurrentProcess(), sm);
    FullSpeed();
    // Overlays and recorders load themselves into anything that draws with Direct3D and take this for
    // a game (NVIDIA shows its notice in the corner). Only files signed by Microsoft or certified by it,
    // which display drivers are, may load. If a driver is not, start again without this.
    bool sealed = false; { Config c; c.Reload(); if (c.F("block_injected", 1) != 0 && !has(L"--unsealed")) { PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY sp{}; sp.MicrosoftSignedOnly = 1; sealed = SetProcessMitigationPolicy(ProcessSignaturePolicy, &sp, sizeof sp) != 0; } }
    g_capSealed = sealed; winrt::init_apartment(winrt::apartment_type::single_threaded); MoveFileExW((ExeDir() + L"DesktopTilt.log").c_str(), (ExeDir() + L"DesktopTilt.prev.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    g_r.cfg.Reload(); g_r.t.Load(g_r.cfg); g_r.grid = g_r.t.gridDef; g_r.place = g_r.t.placeDef; g_zh = ZhFor(g_r.cfg.S("language", "auto")); g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    if (g_r.t.standby) Log(g_r.t.standby == 2 ? L"a desktop duplication is kept on standby" : L"virtual machine: a desktop duplication is kept on standby if new ones are lost");
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = kOverlayClass; RegisterClassW(&wc);
    // Not activated: taking the focus would grey out the title bar of the active window, which
    // would be visible in the picture at both ends. Keys come in as hotkeys while it is up. The one
    // exception is Renderer::Late.
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"DesktopTilt", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, inst, nullptr);
    ChangeWindowMessageFilterEx(g_hwnd, g_taskbarMsg, MSGFLT_ALLOW, nullptr);   // as administrator: still hear explorer coming back. WM_APP_CMD is not let through: commands then come from administrators only (GiveWay)
    BOOL off = TRUE; DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off); SetPropW(g_hwnd, L"NonRudeHWND", (HANDLE)1);
    if (g_r.t.exclude && !has(L"--align ")) { if (!SetWindowDisplayAffinity(g_hwnd, WDA_EXCLUDEFROMCAPTURE)) { Log(L"cannot hide from capture (%lu): using a still picture", GetLastError()); g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); } } else { g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); }
    g_testPlain = has(L"--align "); g_bench = has(L"--bench"); g_keepSessions = g_bench || has(L"--desks");
    bool ready = g_r.Init();
    if (!ready && !sealed && InVM()) for (const double from = NowMs(); !ready && NowMs() - from < 20000; ready = g_r.Init()) Sleep(500);   // at sign-in the display driver of a virtual machine may still be on its way. Sealed, the start without that comes first
    if (!ready || (sealed && has(L"--test-seal-fails"))) {
        if (sealed) { CloseHandle(mx); wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring line = L"\"" + std::wstring(exe) + L"\" " + args + L" --unsealed"; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 0; }
        MessageBoxW(nullptr, TR(L"无法初始化 Direct3D，详细信息请查看 DesktopTilt.log。", L"Direct3D could not be initialized. See DesktopTilt.log for details."), L"DesktopTilt", MB_ICONERROR); return 1; }
    g_uiCfg.Reload(); if (has(L"--find")) { g_uiCfg.kv["keyboard"] = "search"; g_r.t.search = true; } SetupKeys(g_uiCfg);
    IF_RECORDING(g_rec.done = RecordingEnded;)
    g_r.askWindows = [] { g_desks.Ask(); }; g_r.dropWindows = WakeWorker;   // the desks thread wakes the worker once it knows the desktops
    if (has(L"--test-hold ")) g_testHold = _wtoi(ArgAfter(args, L"--test-hold ").c_str()); if (has(L"--test-lose ")) g_testLose = _wtoi(ArgAfter(args, L"--test-lose ").c_str()); g_testNoDesks = has(L"--test-no-desks"); g_testHangDesks = has(L"--test-hang-desks"); g_testNoMoves = has(L"--test-no-moves"); g_testRefuseMoves = has(L"--test-refuse-moves");
    CloseHandle(CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr)); std::thread worker(WorkerMain), desks(DeskMain), render([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); g_r.Loop(); if (g_visible) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; } }), test;
    if (has(L"--bench") || has(L"--align ") || has(L"--shots") || has(L"--livealign") || has(L"--desks") || has(L"--pointer") || has(L"--find") || has(L"--fit")) test = std::thread(TestMain, args); if (has(L"--test-hang-render")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangRender = 1; Post(CMD_LAYOUT); }).detach(); if (has(L"--test-hang-ui")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangUi = 1; }).detach(); if (has(L"--test-crash")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); *(volatile int*)8 = 1; }).detach();
    // Which windows were used last. The event alone is not enough: for a window that opens behind the others, because the user is busy in
    // another one, it comes at once, though the window is not in front, and not when that window does come to the front. What the shell is
    // told comes then. So both only say that it is time to look.
    g_recent.Look(); if (RegisterShellHookWindow(g_hwnd)) g_shellMsg = RegisterWindowMessageW(L"SHELLHOOK"); else Log(L"no word from the shell about windows (%lu)", GetLastError());
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { g_recent.Look(); }, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    SetTimer(g_hwnd, 1, 200, nullptr); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    ShowWindow(g_hwnd, SW_HIDE); g_visible = false; IF_RECORDING(g_rec.Finish(6000);)   // a file that is not finished cannot be played
    g_quit = true; Post(CMD_QUIT); { std::lock_guard<std::mutex> l(g_workM); } g_workCv.notify_all(); { std::lock_guard<std::mutex> l(g_desks.m); } g_desks.cv.notify_all(); desks.detach(); Tray(NIM_DELETE); ViewKeys(false); render.detach(); worker.detach(); if (test.joinable()) test.detach(); EndCaptureHelper(); Sleep(150); TerminateProcess(GetCurrentProcess(), 0); return 0;
}
