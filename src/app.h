// What the program, its settings window and its installer have to agree on.
#pragma once
#include <windows.h>
#include <string>
static const wchar_t* const kOverlayClass = L"DesktopTilt.overlay";     // the program's window
static const wchar_t* const kSettingsClass = L"DesktopTilt.settings";
static const wchar_t* const kSetupClass = L"DesktopTilt.setup";
static constexpr UINT WM_APP_COMMAND = WM_APP + 3;                      // to the program's window, from any program
static constexpr WPARAM kCommandToggle = 1, kCommandQuit = 8;
static constexpr int kAppIcon = 1;
// For the taskbar and Alt+Tab. micula's caption draws an icon as its silhouette, so the windows are made without one.
inline void WindowIcon(HWND h) { for (int big = 0; big < 2; ++big) SendMessageW(h, WM_SETICON, big, (LPARAM)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIcon), IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON), GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_SHARED)); }
// Recording is only in the special build (build.cmd recording). What is released runs as administrator
// and would write where any program tells it to, so there the code does not exist.
#ifdef DESKTOPTILT_RECORDING
#define IF_RECORDING(...) __VA_ARGS__
#else
#define IF_RECORDING(...)
#endif

// GetModuleFileNameW returns a truncated buffer, not a safe path, when the buffer is too small.
inline std::wstring ModulePath() {
    std::wstring p(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, p.data(), (DWORD)p.size());
        if (!n) return {};
        if (n < p.size()) { p.resize(n); return p; }
        if (p.size() >= 32768) return {};
        p.resize(p.size() * 2 > 32768 ? 32768 : p.size() * 2);
    }
}
inline std::wstring ModuleDir() { const auto s = ModulePath(); return s.empty() ? s : s.substr(0, s.find_last_of(L'\\') + 1); }

inline bool ProcessHasPath(HANDLE process, const std::wstring& mine) {
    if (!process) return false; std::wstring other(32768, L'\0'); DWORD n = (DWORD)other.size();
    if (mine.empty() || !QueryFullProcessImageNameW(process, 0, other.data(), &n) || !n) return false;
    other.resize(n);
    return CompareStringOrdinal(mine.c_str(), -1, other.c_str(), -1, TRUE) == CSTR_EQUAL;
}

inline bool SameProgram(HANDLE process) { return ProcessHasPath(process, ModulePath()); }
