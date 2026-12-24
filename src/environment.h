// The environment a process is given is partly the person's own: whatever stands under
// HKCU\Environment is put into it, also for a program that Task Scheduler starts as administrator
// without a prompt, and a "windir" or "SystemRoot" there replaces the real one. Windows expands these
// when it looks up where a component is (%SystemRoot%\system32\twinapi.dll for the virtual desktops,
// comdlg32.dll for the folder dialog), so any program could have a DLL of its own loaded into this one.
// First thing in wWinMain, before anything is looked up: the real values. The programs started from
// here get them too.
#pragma once
#include <windows.h>
#include <shlobj.h>
inline void TrueEnvironment() {
    wchar_t w[MAX_PATH] = L""; const UINT n = GetSystemWindowsDirectoryW(w, MAX_PATH);
    if (n > 2 && n < MAX_PATH) { SetEnvironmentVariableW(L"SystemRoot", w); SetEnvironmentVariableW(L"windir", w); w[2] = 0; SetEnvironmentVariableW(L"SystemDrive", w); }   // the drive first: the folders below are found with it
    const struct { const wchar_t* name; const KNOWNFOLDERID* id; } known[] = {
        {L"ProgramFiles", &FOLDERID_ProgramFiles}, {L"ProgramW6432", &FOLDERID_ProgramFilesX64}, {L"ProgramFiles(x86)", &FOLDERID_ProgramFilesX86},
        {L"CommonProgramFiles", &FOLDERID_ProgramFilesCommon}, {L"CommonProgramW6432", &FOLDERID_ProgramFilesCommonX64}, {L"CommonProgramFiles(x86)", &FOLDERID_ProgramFilesCommonX86},
        {L"ProgramData", &FOLDERID_ProgramData}, {L"ALLUSERSPROFILE", &FOLDERID_ProgramData}};
    for (const auto& k : known) { PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*k.id, KF_FLAG_DONT_VERIFY, nullptr, &p)) && p && *p) SetEnvironmentVariableW(k.name, p); CoTaskMemFree(p); }
}
