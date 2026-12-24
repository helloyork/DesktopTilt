// UI thread: window, hotkeys, tray icon, full-screen check, watchdog, command line.
#pragma once
static std::wstring g_hkName, g_recName; static bool g_escOk = false; static UINT g_taskbarMsg;

static const std::pair<const char*, UINT> kNames[] = {{"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"ENTER", VK_RETURN}, {"ESC", VK_ESCAPE}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"BACKSPACE", VK_BACK}};
struct Key { UINT mod = 0, vk = 0; }; static Key g_layKey;
static bool ParseKey(std::string s, UINT& mod, UINT& key) {
    mod = 0; key = 0; for (auto& c : s) c = (char)toupper((unsigned char)c); size_t i = 0;
    while (i <= s.size()) { size_t e = s.find('+', i); if (e == std::string::npos) e = s.size(); std::string t = s.substr(i, e - i); t.erase(0, t.find_first_not_of(' ')); while (!t.empty() && t.back() == ' ') t.pop_back(); i = e + 1;
        if (t == "CTRL") mod |= MOD_CONTROL; else if (t == "ALT") mod |= MOD_ALT; else if (t == "SHIFT") mod |= MOD_SHIFT; else if (t == "WIN") mod |= MOD_WIN; else if (t == "TAB") key = VK_TAB; else if (t == "SPACE") key = VK_SPACE; else if (t == "`") key = VK_OEM_3; else if (auto n = std::find_if(std::begin(kNames), std::end(kNames), [&](auto& p) { return t == p.first; }); n != std::end(kNames)) key = n->second;
        else if (t.size() == 1 && isalnum((unsigned char)t[0])) key = t[0]; else if (t[0] == 'F' && atoi(t.c_str() + 1) >= 1 && atoi(t.c_str() + 1) <= 24) key = VK_F1 + atoi(t.c_str() + 1) - 1; else return false; }
    return key != 0;
}
static std::wstring Exe(HWND h) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return L"?"; wchar_t b[MAX_PATH] = {}; DWORD n = MAX_PATH; QueryFullProcessImageNameW(p, 0, b, &n); CloseHandle(p); std::wstring s = b; return s.substr(s.find_last_of(L'\\') + 1); }
// block_fullscreen: 1 = only a game that owns the screen, nothing can be shown over it; 2 = any full-screen window.
static bool FullscreenForeground(std::wstring& why) {
    QUERY_USER_NOTIFICATION_STATE q; if (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN) { why = L"exclusive full screen"; return true; }
    if (g_r.t.blockFs < 2) return false;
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
static Key g_holdKey[2];
static LRESULT CALLBACK KeyHook(int code, WPARAM w, LPARAM l) {
    static bool win = false, hold = false; static DWORD held = 0; static int steps = 0; static double at = 0, picked = -1e9; const auto* k = (const KBDLLHOOKSTRUCT*)l; if (code != HC_ACTION) return CallNextHookEx(nullptr, code, w, l);
    if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) { if (w == WM_KEYDOWN || w == WM_SYSKEYDOWN) { if (!win) hold = false; win = true; } else { if (hold && steps) { picked = NowMs(); PostMessageW(g_hwnd, WM_APP_HOLD, 0, 0); } win = hold = false; } return CallNextHookEx(nullptr, code, w, l); }
    if (k->vkCode != VK_TAB && k->vkCode != g_holdKey[0].vk && k->vkCode != g_holdKey[1].vk) return CallNextHookEx(nullptr, code, w, l);
    const bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; auto on = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    if (!down) { if (held != k->vkCode) return CallNextHookEx(nullptr, code, w, l); held = 0; return 1; } if (held == k->vkCode) return 1;
    if (!(on(VK_LWIN) || on(VK_RWIN)) || on(VK_CONTROL) || on(VK_MENU)) return CallNextHookEx(nullptr, code, w, l);
    const bool shift = on(VK_SHIFT); int go = 0; if (hold && (g_visible || NowMs() - at < 1000)) for (int i = 0; i < 2; ++i) if (k->vkCode == g_holdKey[i].vk && shift == ((g_holdKey[i].mod & MOD_SHIFT) != 0)) go = i ? -1 : 1;
    const bool more = go != 0; if (!more && (k->vkCode != VK_TAB || shift)) return CallNextHookEx(nullptr, code, w, l);
    std::wstring why; if (!more && !g_visible && g_r.t.blockFs && FullscreenForeground(why)) return CallNextHookEx(nullptr, code, w, l);   // a game keeps the system's Win+Tab
    held = k->vkCode; INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8; in[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, in, sizeof(INPUT));   // an unused key, or letting go of Win would open Start
    if (more) { ++steps; PostMessageW(g_hwnd, WM_APP_HOLD, go > 0 ? 1 : 2, 0); }   // after the message that opens the view
    else { hold = !g_visible || g_closing || NowMs() - picked < 700;   // on its way back counts as closed: this opens it again
        steps = 0; at = NowMs(); PostMessageW(g_hwnd, WM_HOTKEY, HK_TOGGLE, 0); } return 1;
}
static DWORD WINAPI HookThread(void* ok) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, KeyHook, GetModuleHandleW(nullptr), 0); *(int*)ok = h ? 1 : -1; if (!h) return 0; MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); return 0;
}
// Up, down, left, right, choose, and the layout key: plain keys, so only while the view is up and not
// on its way back.
static Key g_navKey[5]; static bool g_navOn = false;
static void NavKeys(bool on) {
    if (on == g_navOn) return; g_navOn = on; if (g_layKey.vk) { if (!on) UnregisterHotKey(g_hwnd, HK_LAYOUT); else RegisterHotKey(g_hwnd, HK_LAYOUT, g_layKey.mod | MOD_NOREPEAT, g_layKey.vk); }
    for (int i = 0; i < 5; ++i) if (g_navKey[i].vk) { if (!on) UnregisterHotKey(g_hwnd, HK_NAV + i); else if (!RegisterHotKey(g_hwnd, HK_NAV + i, g_navKey[i].mod | (i < 2 ? 0 : MOD_NOREPEAT), g_navKey[i].vk)) Log(L"key %d is taken by another program", i); }
}
static void ViewKeys(bool on) {
    if (on) { if (!g_escOk) { g_escOk = RegisterHotKey(g_hwnd, HK_ESC, MOD_NOREPEAT, VK_ESCAPE) != 0; if (!g_escOk) Log(L"Esc is taken by another program; the watchdog polls it instead"); } }
    else { UnregisterHotKey(g_hwnd, HK_ESC); g_escOk = false; }
    NavKeys(on);
}
static void Toggle() {
    if (!g_visible) { std::wstring w; if (g_r.t.blockFs && FullscreenForeground(w)) { Log(L"ignored: full screen (%ls)", w.c_str()); return; } g_uiBeat = NowMs(); ViewKeys(true); } Post(CMD_TOGGLE);
}
static void Tray(DWORD op, const wchar_t* balloon = nullptr, bool warn = true) {
    NOTIFYICONDATAW n{sizeof n}; n.hWnd = g_hwnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; n.uCallbackMessage = WM_APP_TRAY; n.hIcon = LoadIconW(nullptr, IDI_APPLICATION); swprintf_s(n.szTip, L"DesktopTilt（%ls）%ls", g_hkName.c_str(), g_rec.Busy() ? L" · 正在录制" : L"");
    if (balloon) { n.uFlags |= NIF_INFO; n.dwInfoFlags = warn ? NIIF_WARNING : NIIF_INFO; wcscpy_s(n.szInfoTitle, L"DesktopTilt"); wcsncpy_s(n.szInfo, balloon, _TRUNCATE); } Shell_NotifyIconW(op, &n);
}
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbarMsg && m) { Tray(NIM_ADD); return 0; }
    switch (m) {
    case WM_HOTKEY: if (w == HK_TOGGLE) Toggle(); else if (w == HK_ESC) Post(CMD_CLOSE); else if (w == HK_LAYOUT) Post(CMD_LAYOUT); else if (w == HK_REC) Post(CMD_REC); else if (w == HK_NAV || w == HK_NAV + 1) Post(CMD_NAV, w == HK_NAV ? -1 : 1); else if (w == HK_NAV + 2 || w == HK_NAV + 3) Post(CMD_STEP, w == HK_NAV + 2 ? -1 : 1); else if (w == HK_NAV + 4) Post(CMD_PICK); return 0;
    case WM_APP_STATE: { ViewKeys(w != 0 || g_visible); POINT p; if (g_r.t.ownPtr && GetCursorPos(&p)) SetCursorPos(p.x, p.y); return 0; }   // makes the window under the mouse choose the pointer now, not on the next move
    case WM_APP_PTR: if (g_over) SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return 0;
    case WM_APP_ESC: Post(CMD_CLOSE); return 0;
    case WM_APP_HOLD: if (w) Post(CMD_NAV, w == 1 ? 1 : -1, 1); else Post(CMD_PICK); return 0;
    case WM_APP_NAV: NavKeys(w != 0 && g_visible); return 0;
    case WM_APP_REC: { std::unique_ptr<std::wstring> f((std::wstring*)l); if (!g_quit) Tray(NIM_MODIFY, w ? (L"录制已保存：" + *f).c_str() : L"录制失败，见 DesktopTilt.log。", !w); return 0; }
    case WM_APP_CMD: if (w != CMD_TOGGLE && w != CMD_QUIT && w != CMD_LAYOUT && w != CMD_REC) return 0;   // any program may send this
        if (w == CMD_TOGGLE) Toggle(); else if (w == CMD_QUIT) { g_quit = true; Post(CMD_QUIT); PostQuitMessage(0); } else Post((int)w, (int)l); return 0;
    case WM_APP_TRAY: if (l == WM_RBUTTONUP || l == WM_LBUTTONUP) { POINT p; GetCursorPos(&p); HMENU u = CreatePopupMenu(); AppendMenuW(u, MF_STRING, 3, ((g_rec.Busy() ? L"停止录制" : L"开始录制演示") + g_recName).c_str()); AppendMenuW(u, MF_STRING, 1, L"打开参数文件"); AppendMenuW(u, MF_STRING, 2, L"退出"); SetForegroundWindow(h); const int r = TrackPopupMenu(u, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr); DestroyMenu(u); if (r == 1) ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + g_r.cfg.path + L"\"").c_str(), nullptr, SW_SHOWNORMAL); if (r == 2) SendMessageW(h, WM_APP_CMD, CMD_QUIT, 0); if (r == 3) Post(CMD_REC); } return 0;
    case WM_TIMER: g_uiBeat = NowMs(); if (g_testHangUi && g_visible) Sleep(INFINITE); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: g_over = true; SetCursor(g_ownPtr ? nullptr : LoadCursorW(nullptr, g_hand ? IDC_HAND : IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: { g_over = true; g_mx = GET_X_LPARAM(l); g_my = GET_Y_LPARAM(l); TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); SetEvent(g_wake); return 0; }
    case WM_MOUSELEAVE: g_mx = -1; g_over = false; SetEvent(g_wake); return 0;
    case WM_LBUTTONUP: Post(CMD_CLICK, GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_MOUSEWHEEL: Post(CMD_WHEEL, GET_WHEEL_DELTA_WPARAM(w)); return 0;
    case WM_DISPLAYCHANGE: if (g_visible) Post(CMD_ABORT); return 0;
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
        if (esc && !g_closing && n - esc > 700) { if (n - g_renderBeat < 300 && n - g_uiBeat < 700 && ++ticks > 200) esc = 0; } else ticks = 0;   // reopened on purpose
        int code = 0; if (n - g_renderBeat > 1000) code = 101; else if (n - g_uiBeat > 1500) code = 102; else if (esc && n - esc > 2500 + g_r.t.exit) code = 103;
        if (code) { TerminateProcess(GetCurrentProcess(), code); } }
}
static LONG WINAPI Crash(EXCEPTION_POINTERS*) { TerminateProcess(GetCurrentProcess(), 100); return EXCEPTION_EXECUTE_HANDLER; }

// Every key is a setting of its own, empty = not used. Read once, at the start.
static void SetupKeys() {
    const Config& c = g_r.cfg; std::string bad; auto name = [](const std::string& s) { return std::wstring(s.begin(), s.end()); };
    auto get = [&](const char* k, const char* def) { Key r; const std::string s = c.S(k, def); if (!s.empty() && !ParseKey(s, r.mod, r.vk)) { r = {}; bad += std::string(k) + " "; } return r; };
    g_layKey = get("layout_key", "Tab"); const char* nav[5][2] = {{"key_up", "W"}, {"key_down", "S"}, {"key_left", "A"}, {"key_right", "D"}, {"key_choose", "Space"}}; for (int i = 0; i < 5; ++i) g_navKey[i] = get(nav[i][0], nav[i][1]);
    g_holdKey[0] = get("hold_next", "Tab"); g_holdKey[1] = get("hold_prev", "Shift+Tab");
    std::wstring hook; bool ok = false; std::string tried;
    if (c.F("take_win_tab", 1) != 0) { static int hooked = 0; CloseHandle(CreateThread(nullptr, 0, HookThread, &hooked, 0, nullptr)); for (int w = 0; !*(volatile int*)&hooked && w < 200; ++w) Sleep(5); if (hooked > 0) hook = L"Win+Tab"; else tried += "Win+Tab "; }
    // One key and a spare; a list, as in older settings files, works too.
    std::string list = c.S("hotkey", "Win+Shift+Q") + "," + c.S("hotkey_spare", "Ctrl+Alt+D");
    for (size_t i = 0; i < list.size() && !ok;) {
        size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); std::string k = list.substr(i, e - i); i = e + 1; k.erase(0, k.find_first_not_of(' ')); if (k.empty()) continue;
        if (!ParseKey(k, g_hkMod, g_hkKey)) { bad += "hotkey "; continue; } if (g_hkMod == MOD_WIN && g_hkKey == VK_TAB) continue;   // that is take_win_tab
        if (!(g_hkMod == (MOD_CONTROL | MOD_ALT) && g_hkKey == 'J') && RegisterHotKey(g_hwnd, HK_TOGGLE, g_hkMod | MOD_NOREPEAT, g_hkKey)) { ok = true; g_hkName = name(k); } else tried += k + " ";
    }
    if (!hook.empty()) { g_hkName = ok ? hook + L" / " + g_hkName : hook; if (!ok) { g_hkMod = MOD_WIN; g_hkKey = VK_TAB; } ok = true; }
    { const Key r = get("record_key", "Ctrl+Alt+F9"); if (r.vk) { const std::string s = c.S("record_key", "Ctrl+Alt+F9"); if (RegisterHotKey(g_hwnd, HK_REC, r.mod | MOD_NOREPEAT, r.vk)) g_recName = L"（" + name(s) + L"）"; else Log(L"record key %hs unavailable", s.c_str()); } }
    Log(L"hotkey %ls (unavailable: %hs)", ok ? g_hkName.c_str() : L"none", tried.empty() ? "-" : tried.c_str()); if (!bad.empty()) Log(L"keys not understood: %hs", bad.c_str());
    Tray(NIM_ADD); if (!ok) Tray(NIM_MODIFY, L"没有可用的快捷键。在 DesktopTilt.ini 里改 hotkey，然后重新启动。"); else if (!bad.empty()) Tray(NIM_MODIFY, (L"这些键位看不懂，没有生效：" + name(bad)).c_str()); else if (!tried.empty()) Tray(NIM_MODIFY, (L"首选快捷键被占用，改用 " + g_hkName).c_str());
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    const std::wstring args = cmd; auto has = [&](const wchar_t* s) { return args.find(s) != std::wstring::npos; };
    HANDLE mx = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); if (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_ACCESS_DENIED) {   // denied: the installed one, run as administrator
        if (HWND h = FindWindowW(L"DesktopTilt.overlay", nullptr)) PostMessageW(h, WM_APP_CMD, has(L"--quit") ? CMD_QUIT : has(L"--layout") ? CMD_LAYOUT : has(L"--record") ? CMD_REC : CMD_TOGGLE, 0); return 0; } (void)mx;
    if (has(L"--quit") || has(L"--record")) return 0;   // these talk to a running one
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetUnhandledExceptionFilter(Crash); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Never run throttled just because whatever started it was.
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); DWORD_PTR pm, sm; if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) SetProcessAffinityMask(GetCurrentProcess(), sm);
    PROCESS_POWER_THROTTLING_STATE pt{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0}; SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt);
    // Overlays and recorders load themselves into anything that draws with Direct3D and take this for
    // a game (NVIDIA shows its notice in the corner). Only files signed by Microsoft or certified by it,
    // which display drivers are, may load. If a driver is not, start again without this.
    bool sealed = false; { Config c; c.Reload(); if (c.F("block_injected", 1) != 0 && !has(L"--unsealed")) { PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY sp{}; sp.MicrosoftSignedOnly = 1; sealed = SetProcessMitigationPolicy(ProcessSignaturePolicy, &sp, sizeof sp) != 0; } }
    winrt::init_apartment(winrt::apartment_type::single_threaded); MoveFileExW((ExeDir() + L"DesktopTilt.log").c_str(), (ExeDir() + L"DesktopTilt.prev.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    g_r.cfg.Reload(); g_r.t.Load(g_r.cfg); g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = L"DesktopTilt.overlay"; RegisterClassW(&wc);
    // Never activated: taking the focus would grey out the title bar of the active window, which
    // would be visible in the picture at both ends. Keys come in as hotkeys while it is up.
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"DesktopTilt", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, inst, nullptr);
    ChangeWindowMessageFilterEx(g_hwnd, WM_APP_CMD, MSGFLT_ALLOW, nullptr); ChangeWindowMessageFilterEx(g_hwnd, g_taskbarMsg, MSGFLT_ALLOW, nullptr);   // as administrator: still hear --quit, and explorer coming back
    BOOL off = TRUE; DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off); SetPropW(g_hwnd, L"NonRudeHWND", (HANDLE)1);
    if (g_r.t.exclude && !has(L"--align ")) { if (!SetWindowDisplayAffinity(g_hwnd, WDA_EXCLUDEFROMCAPTURE)) { Log(L"cannot hide from capture (%lu): using a still picture", GetLastError()); g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); } } else { g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); }
    g_testPlain = has(L"--align ");
    if (!g_r.Init() || (sealed && has(L"--test-seal-fails"))) {
        if (sealed) { CloseHandle(mx); wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring line = L"\"" + std::wstring(exe) + L"\" " + args + L" --unsealed"; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 0; }
        MessageBoxW(nullptr, L"Direct3D 初始化失败，见 DesktopTilt.log。", L"DesktopTilt", MB_ICONERROR); return 1; }
    SetupKeys();
    g_rec.done = [](bool ok, const std::wstring& f) { PostMessageW(g_hwnd, WM_APP_REC, ok, (LPARAM) new std::wstring(f)); };
    g_r.askWindows = [] { g_desks.Ask(); }; g_r.dropWindows = WakeWorker;   // the desks thread wakes the worker once it knows the desktops
    g_testNoDesks = has(L"--test-no-desks"); g_testHangDesks = has(L"--test-hang-desks");
    CloseHandle(CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr)); std::thread worker(WorkerMain), desks(DeskMain), render([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); g_r.Loop(); if (g_visible) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; } }), test;
    if (has(L"--bench") || has(L"--align ") || has(L"--shots") || has(L"--livealign") || has(L"--desks") || has(L"--pointer")) test = std::thread(TestMain, args); if (has(L"--test-hang-render")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangRender = 1; Post(CMD_LAYOUT); }).detach(); if (has(L"--test-hang-ui")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangUi = 1; }).detach(); if (has(L"--test-crash")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); *(volatile int*)8 = 1; }).detach();
    g_recent.Used(GetForegroundWindow()); SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, [](HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) { g_recent.Used(h); }, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    SetTimer(g_hwnd, 1, 200, nullptr); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    ShowWindow(g_hwnd, SW_HIDE); g_visible = false; g_rec.Finish(6000);   // a file that is not finished cannot be played
    g_quit = true; Post(CMD_QUIT); { std::lock_guard<std::mutex> l(g_workM); } g_workCv.notify_all(); { std::lock_guard<std::mutex> l(g_desks.m); } g_desks.cv.notify_all(); desks.detach(); Tray(NIM_DELETE); ViewKeys(false); render.detach(); worker.detach(); if (test.joinable()) test.detach(); Sleep(150); TerminateProcess(GetCurrentProcess(), 0); return 0;
}
