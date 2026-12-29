// "End task" in the menu of a window (menu.h): which process that is, and which are not to be ended. It is done at once, as by the
// taskbar's own menu, and nothing asks first. So these rules are all there is, and in doubt it is not to be had.
#pragma once
#include <windows.h>
#include <string>
#include <utility>

// The process of a window, held from the moment the menu opens: as long as it is, its number cannot become that of another one.
struct EndTask {
    HANDLE process = nullptr; DWORD pid = 0; HWND own = nullptr; std::wstring exe;
    EndTask() = default; EndTask(const EndTask&) = delete; EndTask& operator=(const EndTask&) = delete; ~EndTask() { Drop(); }
    void Drop() { if (process) CloseHandle(process); process = nullptr; }

    // Whether this window's process may be ended. No: process stays empty.
    bool Find(HWND h) {
        Drop(); own = OwnWindow(h); if (!own || !GetWindowThreadProcessId(own, &pid) || !pid || pid == GetCurrentProcessId()) return false;
        if (pid == Of(GetShellWindow()) || pid == Of(FindWindowW(L"Shell_TrayWnd", nullptr))) return false;   // the taskbar and the desktop
        process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid); if (!process) return false;   // protected, or of somebody else. One that is run as administrator can be opened for this
        BOOL critical = TRUE; wchar_t path[1024]; DWORD n = 1024;
        if (IsProcessCritical(process, &critical) && !critical && Person(process) && QueryFullProcessImageNameW(process, 0, path, &n) && Program(path)) return true;   // critical: Windows stops when it ends
        Drop(); return false;
    }
    bool End() { return process && Of(own) == pid && TerminateProcess(process, 1); }

private:
    static DWORD Of(HWND h) { DWORD p = 0; if (h) GetWindowThreadProcessId(h, &p); return p; }
    // Run by someone's account, an ordinary or a Microsoft Entra one. Not by the system, a service or the window manager.
    static bool Person(HANDLE p) {
        HANDLE t = nullptr; if (!OpenProcessToken(p, TOKEN_QUERY, &t)) return false; alignas(TOKEN_USER) BYTE b[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; DWORD n = 0; const bool ok = GetTokenInformation(t, TokenUser, b, sizeof b, &n) != 0; CloseHandle(t); if (!ok) return false;
        const PSID s = ((TOKEN_USER*)b)->User.Sid; if (!*GetSidSubAuthorityCount(s)) return false; const BYTE who = GetSidIdentifierAuthority(s)->Value[5]; const DWORD first = *GetSidSubAuthority(s, 0); return (who == 5 && first == SECURITY_NT_NON_UNIQUE) || (who == 12 && first == 1);
    }
    // Not a part of Windows' own surface, nor the process that has the frames of all store apps, nor this program.
    bool Program(std::wstring path) {
        exe = path.substr(path.find_last_of(L'\\') + 1); wchar_t win[MAX_PATH]; const UINT n = GetSystemWindowsDirectoryW(win, MAX_PATH); const std::wstring apps = std::wstring(win, n < MAX_PATH ? n : 0) + L"\\SystemApps\\";
        if (!n || !_wcsnicmp(path.c_str(), apps.c_str(), apps.size()) || !_wcsnicmp(exe.c_str(), L"DesktopTilt", 11)) return false;
        for (const wchar_t* s : {L"explorer.exe", L"ApplicationFrameHost.exe", L"dwm.exe", L"sihost.exe", L"ShellHost.exe"}) if (!_wcsicmp(exe.c_str(), s)) return false; return true;
    }
};
