// What the installer says to a place, and what an ordinary program can try on one. For test\place.ps1.
//   why <folder>...     each: the code, the folder as it would be used, and the words
//   grab <folder> <go>  opens the folder with the right to rename it, waits until the file <go> is there, then renames it
//   drives              the drives that the window offers
//   flip <folder> <go>  puts a file into the folder and takes it out again, as fast as it can, until the file <go> is there
//   race <folder>       the same in the one order that matters, against the installer's own steps: it has to end with a refusal
//   (as My.exe)         leaves a trace: it was started in place of "My Apps\..."
#include "../src/install.h"
#include <cstdio>
int wmain(int n, wchar_t** a) {
    const std::wstring self = inst::Self(); if (inst::Same(self.substr(self.find_last_of(L'\\') + 1), L"My.exe")) { FILE* f = nullptr; if (!_wfopen_s(&f, L"C:\\r\\my-ran.txt", L"w") && f) fclose(f); return 0; }
    SetConsoleOutputCP(CP_UTF8); g_zh = false; const std::wstring what = n > 1 ? a[1] : L"";
    auto say = [](const std::wstring& s) { char b[2048]; const int k = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, b, sizeof b, nullptr, nullptr); if (k) puts(b); };
    if (what == L"why") { for (int i = 2; i < n; ++i) { const std::wstring p = inst::CleanFolder(a[i]); const inst::Refusal no = inst::Refused(p); say(std::to_wstring(HRESULT_CODE(no.code)) + L" | " + inst::Canonical(p) + L" | " + no.why); } return 0; }
    if (what == L"grab" && n == 4) {
        const HANDLE h = inst::OpenFolder(a[2], DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE); say(h == INVALID_HANDLE_VALUE ? L"not opened" : L"opened"); fflush(stdout); if (h == INVALID_HANDLE_VALUE) return 1;
        for (int i = 0; i < 1200 && !inst::Exists(a[3]); ++i) Sleep(100); const std::wstring to = std::wstring(a[2]) + L"-taken"; std::vector<BYTE> b(sizeof(FILE_RENAME_INFO) + to.size() * 2); auto* r = (FILE_RENAME_INFO*)b.data(); r->FileNameLength = (DWORD)to.size() * 2; memcpy(r->FileName, to.c_str(), to.size() * 2);
        say(SetFileInformationByHandle(h, FileRenameInfo, r, (DWORD)b.size()) ? L"renamed" : L"refused " + std::to_wstring(GetLastError())); CloseHandle(h); return 0;
    }
    if (what == L"flip" && n == 4) { const std::wstring f = std::wstring(a[2]) + L"\\DesktopTilt.ini"; int k = 0; while (!inst::Exists(a[3])) { const HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, 7, nullptr, CREATE_NEW, 0, nullptr); if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); if (DeleteFileW(f.c_str())) ++k; } } say(std::to_wstring(k)); return 0; }
    if (what == L"race" && n == 3) {
        const std::wstring d = a[2], f = d + L"\\DesktopTilt.ini"; std::vector<std::wstring> created; bool made = false; inst::Hold hold; auto put = [&] { CloseHandle(CreateFileW(f.c_str(), GENERIC_WRITE, 7, nullptr, CREATE_ALWAYS, 0, nullptr)); };
        say(L"empty: " + std::to_wstring(HRESULT_CODE(inst::Refused(d).code))); put(); say(L"prepared: " + std::to_wstring(HRESULT_CODE(inst::PrepareFolder(d, created, made)))); DeleteFileW(f.c_str()); say(L"settled: " + std::to_wstring(HRESULT_CODE(inst::Settle(d, created, hold)))); return 0;
    }
    if (what == L"drives") { for (const auto& d : inst::Drives({ inst::DefaultFolder() })) say(d.name + L" | " + d.place); return 0; }
    return 2;
}
