// UI thread: window, hotkeys, tray icon, full-screen check, watchdog, command line.
#pragma once
static UINT g_layKey = VK_TAB; static std::wstring g_hkName; static bool g_escOk = false; static UINT g_taskbarMsg;

static bool ParseKey(std::string s, UINT& mod, UINT& key) {
    mod = 0; key = 0; for (auto& c : s) c = (char)toupper((unsigned char)c); size_t i = 0;
    while (i <= s.size()) { size_t e = s.find('+', i); if (e == std::string::npos) e = s.size(); std::string t = s.substr(i, e - i); t.erase(0, t.find_first_not_of(' ')); while (!t.empty() && t.back() == ' ') t.pop_back(); i = e + 1;
        if (t == "CTRL") mod |= MOD_CONTROL; else if (t == "ALT") mod |= MOD_ALT; else if (t == "SHIFT") mod |= MOD_SHIFT; else if (t == "WIN") mod |= MOD_WIN; else if (t == "TAB") key = VK_TAB; else if (t == "SPACE") key = VK_SPACE; else if (t == "`") key = VK_OEM_3;
        else if (t.size() == 1 && isalnum((unsigned char)t[0])) key = t[0]; else if (t[0] == 'F' && t.size() > 1) key = VK_F1 + atoi(t.c_str() + 1) - 1; else return false; }
    return key != 0;
}
static std::wstring Exe(HWND h) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return L"?"; wchar_t b[MAX_PATH] = {}; DWORD n = MAX_PATH; QueryFullProcessImageNameW(p, 0, b, &n); CloseHandle(p); std::wstring s = b; return s.substr(s.find_last_of(L'\\') + 1); }
static bool FullscreenForeground(std::wstring& why) {
    QUERY_USER_NOTIFICATION_STATE q; if (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN) { why = L"exclusive full screen"; return true; }
    HWND h = GetForegroundWindow(); if (!h || h == GetShellWindow() || h == GetDesktopWindow() || h == g_hwnd) return false; wchar_t c[64] = {}; GetClassNameW(h, c, 64); if (!wcscmp(c, L"WorkerW") || !wcscmp(c, L"Progman")) return false;
    RECT r; MONITORINFO m{sizeof m}; if (!GetWindowRect(h, &r) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &m) || !(m.dwFlags & MONITORINFOF_PRIMARY)) return false;
    if (r.left > m.rcMonitor.left || r.top > m.rcMonitor.top || r.right < m.rcMonitor.right || r.bottom < m.rcMonitor.bottom) return false; const LONG st = GetWindowLongW(h, GWL_STYLE); if ((st & WS_MAXIMIZE) && (st & WS_CAPTION) == WS_CAPTION) return false;
    std::wstring e = Exe(h); for (const wchar_t* s : {L"explorer.exe", L"StartMenuExperienceHost.exe", L"SearchHost.exe", L"ShellExperienceHost.exe", L"ShellHost.exe", L"TextInputHost.exe"}) if (!_wcsicmp(e.c_str(), s)) return false; why = e; return true;
}
static void ViewKeys(bool on) {
    if (on) { if (!g_escOk) { g_escOk = RegisterHotKey(g_hwnd, HK_ESC, MOD_NOREPEAT, VK_ESCAPE) != 0; if (!g_escOk) Log(L"Esc is taken by another program; the watchdog polls it instead"); RegisterHotKey(g_hwnd, HK_LAYOUT, MOD_NOREPEAT, g_layKey); } }
    else { UnregisterHotKey(g_hwnd, HK_ESC); UnregisterHotKey(g_hwnd, HK_LAYOUT); g_escOk = false; }
}
static void Toggle() {
    if (!g_visible) { std::wstring w; if (g_r.t.blockFs && FullscreenForeground(w)) { Log(L"ignored: full screen (%ls)", w.c_str()); return; } g_uiBeat = NowMs(); ViewKeys(true); } Post(CMD_TOGGLE);
}
static void Tray(DWORD op, const wchar_t* balloon = nullptr) {
    NOTIFYICONDATAW n{sizeof n}; n.hWnd = g_hwnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; n.uCallbackMessage = WM_APP_TRAY; n.hIcon = LoadIconW(nullptr, IDI_APPLICATION); swprintf_s(n.szTip, L"DesktopTilt（%ls）", g_hkName.c_str());
    if (balloon) { n.uFlags |= NIF_INFO; n.dwInfoFlags = NIIF_WARNING; wcscpy_s(n.szInfoTitle, L"DesktopTilt"); wcsncpy_s(n.szInfo, balloon, _TRUNCATE); } Shell_NotifyIconW(op, &n);
}
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbarMsg && m) { Tray(NIM_ADD); return 0; }
    switch (m) {
    case WM_HOTKEY: if (w == HK_TOGGLE) Toggle(); else if (w == HK_ESC) Post(CMD_CLOSE); else if (w == HK_LAYOUT) Post(CMD_LAYOUT); return 0;
    case WM_APP_STATE: ViewKeys(w != 0 || g_visible); return 0;
    case WM_APP_ESC: Post(CMD_CLOSE); return 0;
    case WM_APP_CMD: if (w == CMD_TOGGLE) Toggle(); else if (w == CMD_QUIT) { g_quit = true; Post(CMD_QUIT); PostQuitMessage(0); } else Post((int)w, (int)l); return 0;
    case WM_APP_TRAY: if (l == WM_RBUTTONUP || l == WM_LBUTTONUP) { POINT p; GetCursorPos(&p); HMENU u = CreatePopupMenu(); AppendMenuW(u, MF_STRING, 1, L"打开参数文件"); AppendMenuW(u, MF_STRING, 2, L"退出"); SetForegroundWindow(h); const int r = TrackPopupMenu(u, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr); DestroyMenu(u); if (r == 1) ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + g_r.cfg.path + L"\"").c_str(), nullptr, SW_SHOWNORMAL); if (r == 2) SendMessageW(h, WM_APP_CMD, CMD_QUIT, 0); } return 0;
    case WM_TIMER: g_uiBeat = NowMs(); if (g_testHangUi && g_visible) Sleep(INFINITE); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, g_hand ? IDC_HAND : IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: { g_mx = GET_X_LPARAM(l); g_my = GET_Y_LPARAM(l); TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); SetEvent(g_wake); return 0; }
    case WM_MOUSELEAVE: g_mx = -1; SetEvent(g_wake); return 0;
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

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    const std::wstring args = cmd; auto has = [&](const wchar_t* s) { return args.find(s) != std::wstring::npos; };
    HANDLE mx = CreateMutexW(nullptr, FALSE, L"Local\\DesktopTilt"); if (GetLastError() == ERROR_ALREADY_EXISTS) { if (HWND h = FindWindowW(L"DesktopTilt.overlay", nullptr)) PostMessageW(h, WM_APP_CMD, has(L"--quit") ? CMD_QUIT : has(L"--layout") ? CMD_LAYOUT : CMD_TOGGLE, 0); return 0; } (void)mx;
    if (has(L"--quit")) return 0;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetUnhandledExceptionFilter(Crash); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Never run throttled just because whatever started it was.
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); DWORD_PTR pm, sm; if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) SetProcessAffinityMask(GetCurrentProcess(), sm);
    PROCESS_POWER_THROTTLING_STATE pt{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0}; SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt);
    winrt::init_apartment(winrt::apartment_type::single_threaded); DeleteFileW((ExeDir() + L"DesktopTilt.log").c_str());
    g_r.cfg.Reload(); g_r.t.Load(g_r.cfg); g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = L"DesktopTilt.overlay"; RegisterClassW(&wc);
    // Never activated: taking the focus would grey out the title bar of the active window, which
    // would be visible in the picture at both ends. Keys come in as hotkeys while it is up.
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"DesktopTilt", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, inst, nullptr);
    BOOL off = TRUE; DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off); SetPropW(g_hwnd, L"NonRudeHWND", (HANDLE)1);
    if (g_r.t.exclude && !has(L"--align ")) { if (!SetWindowDisplayAffinity(g_hwnd, WDA_EXCLUDEFROMCAPTURE)) { Log(L"cannot hide from capture (%lu): using a still picture", GetLastError()); g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); } } else { g_r.cfg.kv["live"] = "0"; g_r.t.Load(g_r.cfg); }
    if (!g_r.Init()) { MessageBoxW(nullptr, L"Direct3D 初始化失败，见 DesktopTilt.log。", L"DesktopTilt", MB_ICONERROR); return 1; }
    UINT m2; ParseKey(g_r.cfg.S("layout_key", "Tab"), m2, g_layKey);
    { std::string list = g_r.cfg.S("hotkey", "Ctrl+Alt+D, Ctrl+Alt+R, Ctrl+Shift+F9"); size_t i = 0; bool ok = false; std::string tried; while (i < list.size() && !ok) { size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); std::string k = list.substr(i, e - i); i = e + 1; k.erase(0, k.find_first_not_of(' '));
        if (ParseKey(k, g_hkMod, g_hkKey) && !(g_hkMod == MOD_WIN && g_hkKey == VK_TAB) && !(g_hkMod == (MOD_CONTROL | MOD_ALT) && g_hkKey == 'J') && RegisterHotKey(g_hwnd, HK_TOGGLE, g_hkMod | MOD_NOREPEAT, g_hkKey)) { ok = true; g_hkName.assign(k.begin(), k.end()); } else tried += k + " "; }
      Log(L"hotkey %ls (unavailable: %hs)", ok ? g_hkName.c_str() : L"none", tried.empty() ? "-" : tried.c_str()); Tray(NIM_ADD); if (!ok) Tray(NIM_MODIFY, L"快捷键都被占用了。在 DesktopTilt.ini 里改 hotkey，然后重新启动。"); else if (!tried.empty()) Tray(NIM_MODIFY, (L"首选快捷键被占用，改用 " + g_hkName).c_str()); }
    g_r.askWindows = [] { g_desks.Ask(); }; g_r.dropWindows = WakeWorker;   // the desks thread wakes the worker once it knows the desktops
    g_testNoDesks = has(L"--test-no-desks"); g_testHangDesks = has(L"--test-hang-desks");
    CloseHandle(CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr)); std::thread worker(WorkerMain), desks(DeskMain), render([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); g_r.Loop(); if (g_visible) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; } }), test;
    if (has(L"--bench") || has(L"--align ") || has(L"--shots") || has(L"--livealign") || has(L"--desks")) test = std::thread(TestMain, args); if (has(L"--test-hang-render")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangRender = 1; Post(CMD_LAYOUT); }).detach(); if (has(L"--test-hang-ui")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); g_testHangUi = 1; }).detach(); if (has(L"--test-crash")) std::thread([] { while (!g_visible) Sleep(20); Sleep(900); *(volatile int*)8 = 1; }).detach();
    SetTimer(g_hwnd, 1, 200, nullptr); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_quit = true; Post(CMD_QUIT); { std::lock_guard<std::mutex> l(g_workM); } g_workCv.notify_all(); { std::lock_guard<std::mutex> l(g_desks.m); } g_desks.cv.notify_all(); desks.detach(); Tray(NIM_DELETE); ViewKeys(false); render.detach(); worker.detach(); if (test.joinable()) test.detach(); Sleep(150); TerminateProcess(GetCurrentProcess(), 0); return 0;
}
