// Starting another program: always by its full path, with CreateProcess. Not ShellExecute, which
// looks up what "open" means for the file, and where a bare "notepad.exe" is, in the person's own part
// of the registry (HKCU: file associations, App Paths). Any program may write there, and DesktopTilt
// and its settings window often run as administrator: whatever stood there would run as one too.
#pragma once
#include <windows.h>
#include <string>
inline std::wstring SystemFolder() { wchar_t b[MAX_PATH] = L""; GetSystemDirectoryW(b, MAX_PATH); return std::wstring(b) + L"\\"; }           // System32, with the backslash
inline std::wstring WindowsFolder() { wchar_t b[MAX_PATH] = L""; GetSystemWindowsDirectoryW(b, MAX_PATH); return std::wstring(b) + L"\\"; }
inline bool Launch(const std::wstring& exe, const std::wstring& args = L"", const std::wstring& dir = L"") {
    std::wstring line = L"\"" + exe + L"\""; if (!args.empty()) line += L" " + args;
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true;
}
// A folder, in the Explorer that is already running. "C:\" would end in an escaped quote.
inline bool OpenFolder(const std::wstring& folder) {
    const DWORD a = GetFileAttributesW(folder.c_str()); if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return false;
    return Launch(WindowsFolder() + L"explorer.exe", L"\"" + folder + (folder.back() == L'\\' ? L"." : L"") + L"\"");
}
