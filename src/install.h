// What the installer does to the computer: the files, the scheduled task that starts the program with
// administrator rights at sign-in, the Start menu, the installed-apps entry. No window in here.
#pragma once
#include <windows.h>
#include <aclapi.h>
#include <lm.h>
#include <sddl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <taskschd.h>
#include <tlhelp32.h>
#include <wtsapi32.h>
#include <wrl/client.h>
#include <functional>
#include <string>
#include <vector>
#include "app.h"
#include "inifile.h"
#include "lang.h"
#include "version.h"
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "wtsapi32.lib")

namespace inst {
using Microsoft::WRL::ComPtr;
static const wchar_t* const kTask = L"DesktopTilt";
static const wchar_t* const kEntry = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\DesktopTilt";
static const wchar_t* const kExe = L"DesktopTilt.exe"; static const wchar_t* const kSet = L"DesktopTiltSettings.exe"; static const wchar_t* const kIni = L"DesktopTilt.ini"; static const wchar_t* const kSetup = L"DesktopTiltSetup.exe"; static const wchar_t* const kLicenses = L"licenses.txt";
static const wchar_t* const kFolderSddl = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)";

inline std::wstring Known(REFKNOWNFOLDERID id) { PWSTR p = nullptr; std::wstring s; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) s = p; CoTaskMemFree(p); return s; }
inline HRESULT Last() { const DWORD e = GetLastError(); return e ? HRESULT_FROM_WIN32(e) : E_FAIL; }
inline std::wstring& FolderRef() { static std::wstring p; return p; }
inline std::wstring DefaultFolder() { const std::wstring p = Known(FOLDERID_ProgramFiles); return p.empty() ? p : p + L"\\DesktopTilt"; }
// Where it is installed: chosen on a first installation, then kept in the uninstall entry (InstallLocation) and
// used by every later update and by the uninstaller. Folder() is that place; SetFolder() sets it.
inline const std::wstring& Folder() { std::wstring& p = FolderRef(); if (p.empty()) p = DefaultFolder(); return p; }
inline void SetFolder(const std::wstring& p) { FolderRef() = p; }
inline std::wstring RegistryFolder() {
    wchar_t v[1024] = L""; DWORD n = sizeof v;
    return RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"InstallLocation", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, v, &n) == ERROR_SUCCESS ? std::wstring(v) : std::wstring();
}
inline bool DriveLetter(wchar_t c) { return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'); }
// As the person typed it: quotes and stray spaces off, slashes one way, absolute, no trailing backslash. A drive
// root becomes the DesktopTilt folder on that drive (D:\ -> D:\DesktopTilt), as a folder picker on the drive would.
inline std::wstring CleanFolder(std::wstring p) {
    while (!p.empty() && (p.front() == L' ' || p.front() == L'"')) p.erase(0, 1);
    while (!p.empty() && (p.back() == L' ' || p.back() == L'"')) p.pop_back();
    for (auto& c : p) if (c == L'/') c = L'\\';
    if (p.size() == 2 && DriveLetter(p[0]) && p[1] == L':') p += L'\\';
    if (p.size() >= 3 && DriveLetter(p[0]) && p[1] == L':' && p[2] == L'\\') {
        wchar_t full[2 * MAX_PATH]; const DWORD n = GetFullPathNameW(p.c_str(), 2 * MAX_PATH, full, nullptr);
        if (n && n < 2 * MAX_PATH) p.assign(full, n);
        while (p.size() > 3 && p.back() == L'\\') p.pop_back();
        if (p.size() == 3) p += L"DesktopTilt";
    }
    return p;
}
// What is wrong with it, in words; empty when it can be installed to. The elevated part checks it too.
inline std::wstring FolderProblem(const std::wstring& p) {
    if (p.empty()) return TR(L"请输入安装位置", L"Enter an installation folder");
    if (p.size() < 3 || !DriveLetter(p[0]) || p[1] != L':' || p[2] != L'\\') return TR(L"请输入带盘符的完整路径，例如 D:\\Apps\\DesktopTilt", L"Enter a full path with a drive letter, such as D:\\Apps\\DesktopTilt");
    if (p.size() > 180) return TR(L"路径太长", L"The path is too long");
    if (p.find_first_of(L"<>\"|?*:", 3) != std::wstring::npos) return TR(L"路径中有不能使用的字符", L"The path contains characters that cannot be used");
    for (size_t i = 3; i <= p.size(); ) {
        size_t j = p.find(L'\\', i); if (j == std::wstring::npos) j = p.size();
        const std::wstring part = p.substr(i, j - i);
        if (part.empty() || part == L"." || part == L"..") return TR(L"路径中有空的或无效的文件夹名", L"The path contains an empty or invalid folder name");
        i = j + 1;
    }
    const UINT kind = GetDriveTypeW(p.substr(0, 3).c_str());
    if (kind == DRIVE_REMOTE) return TR(L"不支持网络盘，请选择本机的盘", L"Network drives are not supported. Choose a local drive");
    if (kind == DRIVE_UNKNOWN || kind == DRIVE_NO_ROOT_DIR || kind == DRIVE_CDROM) return TR(L"找不到这个盘符", L"That drive was not found");
    wchar_t fs[32] = L""; if (!GetVolumeInformationW(p.substr(0, 3).c_str(), nullptr, 0, nullptr, nullptr, nullptr, fs, 32)) return TR(L"这个盘现在不可用", L"That drive is not available");
    if (_wcsicmp(fs, L"NTFS") && _wcsicmp(fs, L"ReFS")) return TR(L"只能安装到 NTFS 或 ReFS 格式的盘", L"It can only be installed on an NTFS or ReFS drive");
    return L"";
}
// The program runs as administrator at sign-in, so its folder must not be writable by ordinary users. Program Files
// already is; a folder chosen elsewhere is given the same protected rights: SYSTEM and Administrators change it,
// Users only read and run it.
inline HRESULT SecureFolder(const std::wstring& d) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kFolderSddl, SDDL_REVISION_1, &sd, nullptr)) return Last();
    BOOL present = FALSE, def = FALSE; PACL acl = nullptr;
    HRESULT hr = GetSecurityDescriptorDacl(sd, &present, &acl, &def) ? S_OK : Last();
    if (SUCCEEDED(hr)) {
        // The folder may have been made by the person asking (a standard user, with an administrator's password); its
        // owner can always change the rights back, so it becomes the elevated user's as well.
        alignas(void*) BYTE tb[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; PSID owner = nullptr; HANDLE tok = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) { DWORD n = 0; if (GetTokenInformation(tok, TokenUser, tb, sizeof tb, &n)) owner = ((TOKEN_USER*)tb)->User.Sid; }
        const DWORD e = SetNamedSecurityInfoW(const_cast<wchar_t*>(d.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION | (owner ? OWNER_SECURITY_INFORMATION : 0), owner, nullptr, acl, nullptr);
        if (e) hr = HRESULT_FROM_WIN32(e); if (tok) CloseHandle(tok);
    }
    LocalFree(sd); return hr;
}
// Create a folder with those rights from the start, so that there is no moment in which an ordinary user could write
// to it or rename it.
inline HRESULT CreateProtected(const std::wstring& d) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kFolderSddl, SDDL_REVISION_1, &sd, nullptr)) return Last();
    SECURITY_ATTRIBUTES sa{sizeof sa, sd, FALSE};
    const BOOL ok = CreateDirectoryW(d.c_str(), &sa);
    const DWORD e = ok ? ERROR_SUCCESS : GetLastError();
    LocalFree(sd);
    return e == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(e);
}
// A folder we may take over: not there yet, empty, or already holding DesktopTilt. Somebody else's folder stays theirs.
inline HRESULT FreeForUs(const std::wstring& d) {
    const DWORD a = GetFileAttributesW(d.c_str()); if (a == INVALID_FILE_ATTRIBUTES) return S_OK;
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return HRESULT_FROM_WIN32(ERROR_DIRECTORY);
    WIN32_FIND_DATAW f{}; const HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return Last();
    HRESULT hr = S_OK;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        bool ours = false;
        for (const wchar_t* n : {kExe, kSet, kIni, kSetup, kLicenses, L"DesktopTilt.log", L"DesktopTilt.prev.log", L"DesktopTilt.ini.bak"}) {
            if (!_wcsicmp(f.cFileName, n)) { ours = true; break; }
            const std::wstring s = std::wstring(n) + L".new", o = std::wstring(n) + L".old";
            if (!_wcsicmp(f.cFileName, s.c_str()) || !_wcsicmp(f.cFileName, o.c_str())) { ours = true; break; }
        }
        if (!ours) { hr = HRESULT_FROM_WIN32(ERROR_DIR_NOT_EMPTY); break; }   // somebody else's file: the folder is theirs
    } while (FindNextFileW(h, &f)); FindClose(h);
    return hr;
}
// Owner of a file or folder, as a SID string; empty when it cannot be read.
inline std::wstring OwnerOf(const std::wstring& p) {
    PSID owner = nullptr; PSECURITY_DESCRIPTOR sd = nullptr; std::wstring out;
    if (GetNamedSecurityInfoW(const_cast<wchar_t*>(p.c_str()), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &sd) == ERROR_SUCCESS && owner) { PWSTR s = nullptr; if (ConvertSidToStringSidW(owner, &s)) { out = s; LocalFree(s); } }
    if (sd) LocalFree(sd); return out;
}
inline std::wstring Menu() { return Known(FOLDERID_CommonPrograms); }
inline std::wstring Self() { wchar_t p[2 * MAX_PATH]; const DWORD n = GetModuleFileNameW(nullptr, p, 2 * MAX_PATH); return std::wstring(p, n); }
inline std::wstring SystemDir() { wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH); return p; }
inline bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
inline bool Same(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }
inline std::wstring Parent(const std::wstring& p) { const size_t i = p.find_last_of(L'\\'); return i == std::wstring::npos ? L"" : p.substr(0, i); }
inline std::string Resource(int id) { const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); return r ? std::string((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r)) : std::string(); }

// ---- who
inline bool Elevated() { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }
inline std::wstring SidOf(HANDLE process) {
    std::wstring s; HANDLE t = nullptr; if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return s; alignas(void*) BYTE b[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; DWORD n = 0; PWSTR w = nullptr;
    if (GetTokenInformation(t, TokenUser, b, sizeof b, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &w)) { s = w; LocalFree(w); } CloseHandle(t); return s;
}
inline bool IsSid(const std::wstring& s) { PSID p = nullptr; const bool ok = s.compare(0, 4, L"S-1-") == 0 && ConvertStringSidToSidW(s.c_str(), &p); LocalFree(p); return ok; }
// Whether the owner of a folder is an administrator, so that a folder made by one administrator can be used by another.
inline bool IsAdminSid(PSID sid) {
    if (!sid) return false;
    if (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid)) return true;
    if (const std::wstring me = SidOf(GetCurrentProcess()); !me.empty()) { PSID p = nullptr; if (ConvertStringSidToSidW(me.c_str(), &p)) { const bool same = EqualSid(sid, p); LocalFree(p); if (same) return true; } }
    { PSID ti = nullptr; if (ConvertStringSidToSidW(L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464", &ti)) { const bool same = EqualSid(sid, ti); LocalFree(ti); if (same) return true; } }
    wchar_t name[256] = L"", dom[256] = L""; DWORD nl = 256, dl = 256; SID_NAME_USE use;
    if (!LookupAccountSidW(nullptr, sid, name, &nl, dom, &dl, &use)) return false;
    wchar_t admin[256] = L"", adom[256] = L""; DWORD an = 256, ad = 256; SID_NAME_USE au; BYTE ab[SECURITY_MAX_SID_SIZE]; DWORD asz = sizeof ab;
    if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, ab, &asz) || !LookupAccountSidW(nullptr, ab, admin, &an, adom, &ad, &au)) return false;
    if (use == SidTypeUser) {
        LPWSTR* groups = nullptr; DWORD read = 0, total = 0; const std::wstring full = std::wstring(dom) + L"\\" + name;
        const NET_API_STATUS st = NetUserGetLocalGroups(nullptr, full.c_str(), 0, LG_INCLUDE_INDIRECT, (LPBYTE*)&groups, MAX_PREFERRED_LENGTH, &read, &total);
        bool ok = false; if (st == NERR_Success && groups) { for (DWORD i = 0; i < read; ++i) if (!_wcsicmp(groups[i], admin)) { ok = true; break; } NetApiBufferFree(groups); } return ok;
    }
    LPBYTE buf = nullptr; DWORD read = 0, total = 0;
    if (NetLocalGroupGetMembers(nullptr, admin, 2, &buf, MAX_PREFERRED_LENGTH, &read, &total, nullptr) == NERR_Success && buf) {
        bool ok = false; for (DWORD i = 0; i < read; ++i) { const auto& m = ((LOCALGROUP_MEMBERS_INFO_2*)buf)[i]; if (m.lgrmi2_sid && EqualSid(m.lgrmi2_sid, sid)) { ok = true; break; } }
        NetApiBufferFree(buf); return ok;
    }
    return false;
}
inline bool OwnerIsAdmin(const std::wstring& p) {
    PSID owner = nullptr; PSECURITY_DESCRIPTOR sd = nullptr; bool ok = false;
    if (GetNamedSecurityInfoW(const_cast<wchar_t*>(p.c_str()), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &sd) == ERROR_SUCCESS && owner) ok = IsAdminSid(owner);
    if (sd) LocalFree(sd); return ok;
}
// No ordinary user may be able to rename or delete a folder on the way, or change its rights. Writing new files in it
// is harmless: the target below is protected, and the program is started from there.
inline bool AclSafe(const std::wstring& p, bool root) {
    PSECURITY_DESCRIPTOR sd = nullptr; PACL dacl = nullptr; bool ok = true;
    if (GetNamedSecurityInfoW(const_cast<wchar_t*>(p.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &sd) != ERROR_SUCCESS) return false;
    if (!dacl) { if (sd) LocalFree(sd); return false; }   // a NULL DACL lets everyone in
    {
        ACL_SIZE_INFORMATION si{}; if (!GetAclInformation(dacl, &si, sizeof si, AclSizeInformation)) ok = false;
        const ACCESS_MASK danger = FILE_DELETE_CHILD | WRITE_DAC | WRITE_OWNER | GENERIC_ALL | (root ? 0 : DELETE);
        for (DWORD i = 0; ok && i < si.AceCount; ++i) {
            void* ace = nullptr; if (!GetAce(dacl, i, &ace)) { ok = false; break; }
            const ACE_HEADER* h = (const ACE_HEADER*)ace; if (h->AceFlags & INHERIT_ONLY_ACE) continue;
            if (h->AceType == ACCESS_ALLOWED_ACE_TYPE || h->AceType == ACCESS_ALLOWED_CALLBACK_ACE_TYPE) {
                const auto* a = (const ACCESS_ALLOWED_ACE*)ace; if ((a->Mask & danger) && !IsAdminSid((PSID)&a->SidStart)) ok = false;
            } else if (h->AceType == ACCESS_ALLOWED_OBJECT_ACE_TYPE || h->AceType == ACCESS_ALLOWED_CALLBACK_OBJECT_ACE_TYPE) {
                const auto* a = (const ACCESS_ALLOWED_OBJECT_ACE*)ace; if (a->Mask & danger) ok = false;   // conditional: not worth trusting
            }
        }
    }
    if (sd) LocalFree(sd); return ok;
}
inline std::vector<std::wstring> Components(const std::wstring& d) {
    std::vector<std::wstring> v; if (d.size() < 3) return v; v.push_back(d.substr(0, 3));
    for (size_t i = 3; i < d.size(); ) { size_t j = d.find(L'\\', i); if (j == std::wstring::npos) j = d.size(); v.push_back(d.substr(0, j)); i = j + 1; }
    return v;
}
// A path somebody else set up: a folder of theirs above the target, or a link or mount point. Every existing folder on
// the way must belong to an administrator, and no ordinary user may be able to rename or delete one of them.
inline std::wstring PathProblem(const std::wstring& d) {
    const auto parts = Components(d);
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::wstring& p = parts[i]; if (!Exists(p)) continue;
        const DWORD a = GetFileAttributesW(p.c_str());
        if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return TR(L"路径中有同名文件，无法创建文件夹", L"A file with the same name is in the way");
        if (a & FILE_ATTRIBUTE_REPARSE_POINT) return TR(L"安装位置不能经过链接或挂载点", L"The install location cannot go through a link or a mount point");
        if (!OwnerIsAdmin(p)) return TR(L"请选择 SYSTEM 或管理员创建的文件夹，或直接放在盘符根目录下（例如 D:\\DesktopTilt）", L"Choose a folder owned by SYSTEM or an administrator, or put it directly on the drive (for example D:\\DesktopTilt)");
        if (i + 1 < parts.size() && !AclSafe(p, i == 0)) return TR(L"这个文件夹允许普通用户改名或删除其中的文件夹，不能用来安装。请选择管理员创建的文件夹，或直接放在盘符根目录下（例如 D:\\DesktopTilt）", L"Ordinary users can rename or delete folders in this one, so it cannot be used for the installation. Choose a folder made by an administrator, or put it directly on the drive (for example D:\\DesktopTilt)");
    }
    return L"";
}
// Create the missing folders, each already protected, so that a folder made for the installation cannot be swapped later.
inline HRESULT PrepareFolder(const std::wstring& d, std::vector<std::wstring>& created) {
    for (const std::wstring& p : Components(d)) {
        const DWORD a = GetFileAttributesW(p.c_str());
        if (a != INVALID_FILE_ATTRIBUTES) {
            if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return HRESULT_FROM_WIN32(ERROR_DIRECTORY);
            if (a & FILE_ATTRIBUTE_REPARSE_POINT) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
            if (!OwnerIsAdmin(p)) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
            if (p.size() < d.size() && !AclSafe(p, p.size() == 3)) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
            continue;
        }
        if (const HRESULT hr = CreateProtected(p); FAILED(hr)) return hr;
        if (p.size() < d.size()) created.push_back(p);
    }
    return S_OK;
}
// The person at the desktop. Started with somebody else's administrator account that is the owner of the
// shell, started by a service whoever is signed in; neither is the owner of this process.
inline std::wstring Person() {
    std::wstring s; DWORD pid = 0, n = 0; if (!Elevated()) return SidOf(GetCurrentProcess()); if (const HWND w = GetShellWindow(); w && GetWindowThreadProcessId(w, &pid)) if (const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) { s = SidOf(p); CloseHandle(p); } if (!s.empty()) return s;
    PWSTR user = nullptr, dom = nullptr; const DWORD at = WTSGetActiveConsoleSessionId(); if (WTSQuerySessionInformationW(nullptr, at, WTSUserName, &user, &n) && *user && WTSQuerySessionInformationW(nullptr, at, WTSDomainName, &dom, &n)) { alignas(void*) BYTE b[SECURITY_MAX_SID_SIZE]; wchar_t d[256]; DWORD nb = sizeof b, nd = 256; SID_NAME_USE use; PWSTR w = nullptr; if (LookupAccountNameW(nullptr, (std::wstring(dom) + L"\\" + user).c_str(), b, &nb, d, &nd, &use) && ConvertSidToStringSidW(b, &w)) { s = w; LocalFree(w); } } WTSFreeMemory(user); WTSFreeMemory(dom);
    return s.empty() ? SidOf(GetCurrentProcess()) : s;
}

// ---- the scheduled task
struct Bstr { BSTR b; explicit Bstr(const std::wstring& s) : b(SysAllocString(s.c_str())) {} ~Bstr() { SysFreeString(b); } Bstr(const Bstr&) = delete; Bstr& operator=(const Bstr&) = delete; };
inline VARIANT None() { VARIANT v; VariantInit(&v); return v; }
inline HRESULT Root(ComPtr<ITaskFolder>& f) { ComPtr<ITaskService> s; HRESULT hr = CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s)); if (SUCCEEDED(hr)) hr = s->Connect(None(), None(), None(), None()); return FAILED(hr) ? hr : s->GetFolder(Bstr(L"\\").b, &f); }
inline HRESULT GetTask(ComPtr<IRegisteredTask>& t) { ComPtr<ITaskFolder> f; const HRESULT hr = Root(f); return FAILED(hr) ? hr : f->GetTask(Bstr(kTask).b, &t); }
inline std::wstring Xml(const std::wstring& s) { std::wstring o; for (wchar_t c : s) if (c == L'&') o += L"&amp;"; else if (c == L'<') o += L"&lt;"; else if (c == L'>') o += L"&gt;"; else o += c; return o; }
inline HRESULT MakeTask(const std::wstring& sid, bool logon) {
    // Task Scheduler's own defaults would stop the program after three days, run it at low priority and not at all on battery.
    const std::wstring x = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.3\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\"><RegistrationInfo><Description>" + std::wstring(TR(L"DesktopTilt：登录时启动", L"DesktopTilt: starts at sign-in")) + L"</Description></RegistrationInfo>"
        L"<Triggers><LogonTrigger><Enabled>" + (logon ? L"true" : L"false") + L"</Enabled><UserId>" + sid + L"</UserId></LogonTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + sid + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
        L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><AllowStartOnDemand>true</AllowStartOnDemand><Enabled>true</Enabled><IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
        L"<Actions Context=\"Author\"><Exec><Command>" + Xml(Folder() + L"\\" + kExe) + L"</Command><WorkingDirectory>" + Xml(Folder()) + L"</WorkingDirectory></Exec></Actions></Task>";
    ComPtr<ITaskFolder> f; HRESULT hr = Root(f); if (FAILED(hr)) return hr; ComPtr<IRegisteredTask> t; Bstr name(kTask), xml(x), may(L"D:(A;;FA;;;BA)(A;;FA;;;SY)(A;;FRFX;;;" + sid + L")"); VARIANT v = None(); v.vt = VT_BSTR; v.bstrVal = may.b;   // the person may start it, without a prompt
    return f->RegisterTask(name.b, xml.b, TASK_CREATE_OR_UPDATE, None(), None(), TASK_LOGON_INTERACTIVE_TOKEN, v, &t);
}
inline HRESULT DropTask() { ComPtr<ITaskFolder> f; HRESULT hr = Root(f); if (FAILED(hr)) return hr; hr = f->DeleteTask(Bstr(kTask).b, 0); return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ? S_OK : hr; }
inline bool AtLogon() {   // what it does now; on when there is no task yet
    ComPtr<IRegisteredTask> t; BSTR x = nullptr; if (FAILED(GetTask(t)) || FAILED(t->get_Xml(&x)) || !x) return true; const std::wstring s = x; SysFreeString(x); const size_t a = s.find(L"<LogonTrigger"), b = s.find(L"</LogonTrigger>"); return a == std::wstring::npos || b == std::wstring::npos || s.substr(a, b - a).find(L"<Enabled>false") == std::wstring::npos;
}
// ---- programs that are running
inline bool Gone(HANDLE p, DWORD ms) { return WaitForSingleObject(p, ms) == WAIT_OBJECT_0; }
inline bool EndWindow(const wchar_t* cls, UINT msg, WPARAM w, DWORD patience, bool* had) {   // asked first; every copy, wherever it is, because only one can run
    for (int i = 0; i < 4; ++i) {
        const HWND h = FindWindowW(cls, nullptr); if (!h) return true; if (had) *had = true; DWORD pid = 0; GetWindowThreadProcessId(h, &pid); const HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid); if (!p) return !IsWindow(h);
        PostMessageW(h, msg, w, 0); bool ok = Gone(p, patience); if (!ok) { TerminateProcess(p, 1); ok = Gone(p, 5000); } CloseHandle(p); if (!ok) return false;
    } return !FindWindowW(cls, nullptr);
}
template <class F> inline void Copies(const std::wstring& path, DWORD access, F f) {   // the processes that run this very file, in every session
    const HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (s == INVALID_HANDLE_VALUE) return; PROCESSENTRY32W e{sizeof e}; const std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    for (BOOL more = Process32FirstW(s, &e); more; more = Process32NextW(s, &e)) { if (_wcsicmp(e.szExeFile, name.c_str()) || e.th32ProcessID == GetCurrentProcessId()) continue; const HANDLE p = OpenProcess(access | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID); if (!p) continue; wchar_t at[2 * MAX_PATH]; DWORD n = 2 * MAX_PATH; if (QueryFullProcessImageNameW(p, 0, at, &n) && Same(at, path)) f(p, e.th32ProcessID); CloseHandle(p); } CloseHandle(s);
}
inline bool EndFrom(const std::wstring& path, bool* had) { bool ok = true; Copies(path, SYNCHRONIZE | PROCESS_TERMINATE, [&](HANDLE p, DWORD) { if (had) *had = true; TerminateProcess(p, 1); ok &= Gone(p, 5000); }); return ok; }   // what is left, in other sessions too
inline bool Running() {   // its window, or a copy in another session, whose windows cannot be seen from here
    if (FindWindowW(kOverlayClass, nullptr)) return true; bool other = false; DWORD mine = 0; ProcessIdToSessionId(GetCurrentProcessId(), &mine); Copies(Folder() + L"\\" + kExe, 0, [&](HANDLE, DWORD pid) { DWORD s = 0; other |= ProcessIdToSessionId(pid, &s) && s != mine; }); return other;
}
inline HRESULT StartProgram() {   // through the task: no prompt, and with the rights of the person at the desktop whoever asks
    ComPtr<IRegisteredTask> t; HRESULT hr = GetTask(t); ComPtr<IRunningTask> r; if (SUCCEEDED(hr)) hr = t->Run(None(), &r); if (FAILED(hr)) return hr; for (int i = 0; i < 50; ++i) { if (Running()) return S_OK; Sleep(100); } return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
inline bool EndAll(bool* had) {   // the settings window saves what is waiting
    const std::wstring d = Folder() + L"\\"; return EndWindow(kSettingsClass, WM_CLOSE, 0, 3000, nullptr) && EndWindow(kOverlayClass, WM_APP_COMMAND, kCommandQuit, 10000, had) && EndFrom(d + kSet, nullptr) && EndFrom(d + kExe, had);
}

// ---- files, shortcuts, the installed-apps entry
inline HRESULT Put(const std::wstring& path, const std::string& data) {   // beside its place; Commit puts it there
    const HANDLE f = CreateFileW((path + L".new").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return Last(); DWORD n = 0; HRESULT hr = WriteFile(f, data.data(), (DWORD)data.size(), &n, nullptr) && n == data.size() && FlushFileBuffers(f) ? S_OK : Last(); CloseHandle(f); return hr;
}
inline HRESULT Move(const std::wstring& a, const std::wstring& b) { for (int i = 0; ; ++i) { if (MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return S_OK; if (i == 40) return Last(); Sleep(50); } }   // a virus scanner may have it open for a moment
inline HRESULT Drop(const std::wstring& path) { SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL); for (int i = 0; ; ++i) { if (DeleteFileW(path.c_str())) return S_OK; const DWORD e = GetLastError(); if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return S_OK; if (i == 40) return HRESULT_FROM_WIN32(e); Sleep(50); } }
inline HRESULT Commit(const std::vector<std::wstring>& files) {   // all of them, or everything as it was
    HRESULT hr = S_OK; std::vector<std::pair<std::wstring, bool>> done; for (auto& f : files) { if (!Exists(f + L".new")) continue; const bool old = Exists(f); if (old && FAILED(hr = Move(f, f + L".old"))) break; done.push_back({f, old}); if (FAILED(hr = Move(f + L".new", f))) break; }
    if (FAILED(hr)) for (auto i = done.rbegin(); i != done.rend(); ++i) i->second ? Move(i->first + L".old", i->first) : Drop(i->first); else for (auto& f : done) if (f.second) Drop(f.first + L".old"); return hr;
}
inline HRESULT Link(const std::wstring& link, const std::wstring& target, const std::wstring& args, const std::wstring& dir, const std::wstring& icon, int show) {
    ComPtr<IShellLinkW> l; HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l)); if (FAILED(hr)) return hr; l->SetPath(target.c_str()); l->SetArguments(args.c_str()); l->SetWorkingDirectory(dir.c_str()); l->SetIconLocation(icon.c_str(), 0); l->SetShowCmd(show);
    ComPtr<IPersistFile> f; hr = l.As(&f); if (SUCCEEDED(hr)) hr = f->Save(link.c_str(), TRUE); if (SUCCEEDED(hr)) SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW, link.c_str(), nullptr); return hr;
}
inline std::wstring MainLink() { return Menu() + L"\\DesktopTilt.lnk"; }
inline std::wstring SetLink(bool zh) { return Menu() + (zh ? L"\\DesktopTilt \u8BBE\u7F6E.lnk" : L"\\DesktopTilt Settings.lnk"); }
inline HRESULT MakeLinks() {
    const std::wstring d = Folder(); if (Menu().empty()) return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND); Drop(SetLink(!g_zh));   // the other language's, from before
    const HRESULT hr = Link(MainLink(), SystemDir() + L"\\schtasks.exe", std::wstring(L"/run /tn ") + kTask, SystemDir(), d + L"\\" + kExe, SW_SHOWMINNOACTIVE);   // through the task, so without a prompt
    return FAILED(hr) ? hr : Link(SetLink(g_zh), d + L"\\" + kSet, L"", d, d + L"\\" + kSet, SW_SHOWNORMAL);
}
inline HRESULT DropLinks() { HRESULT a = Drop(MainLink()), b = Drop(SetLink(true)), c = Drop(SetLink(false)); return FAILED(a) ? a : FAILED(b) ? b : c; }
inline std::wstring Installed() {   // the version there now; "?" for a copy from before there were versions; empty: none
    wchar_t v[64] = L""; DWORD n = sizeof v; if (!Exists(Folder() + L"\\" + kExe)) return L""; return RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"DisplayVersion", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, v, &n) == ERROR_SUCCESS && *v ? v : L"?";
}
inline HRESULT MakeEntry(size_t bytes) {
    HKEY k; LSTATUS s = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kEntry, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &k, nullptr); if (s) return HRESULT_FROM_WIN32(s); const std::wstring d = Folder(), un = L"\"" + d + L"\\" + kSetup + L"\" --uninstall";
    auto text = [&](const wchar_t* n, const std::wstring& v) { if (!s) s = RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2); }; auto num = [&](const wchar_t* n, DWORD v) { if (!s) s = RegSetValueExW(k, n, 0, REG_DWORD, (const BYTE*)&v, 4); };
    SYSTEMTIME t; GetLocalTime(&t); wchar_t day[16]; swprintf_s(day, L"%04u%02u%02u", t.wYear, t.wMonth, t.wDay);
    text(L"DisplayName", L"DesktopTilt"); text(L"DisplayVersion", L"" DT_VERSION); text(L"Publisher", L"" DT_COMPANY); text(L"DisplayIcon", d + L"\\" + kExe + L",0"); text(L"InstallLocation", d); text(L"InstallDate", day); text(L"UninstallString", un); text(L"QuietUninstallString", un + L" --silent"); num(L"EstimatedSize", (DWORD)((bytes + 1023) / 1024)); num(L"NoModify", 1); num(L"NoRepair", 1);
    num(L"VersionMajor", DT_VERSION_MAJOR); num(L"VersionMinor", DT_VERSION_MINOR); RegCloseKey(k); return HRESULT_FROM_WIN32(s);
}
inline void EntryText(const wchar_t* n, const std::wstring& v) {   // put one of the entry's texts back, after a failed move
    HKEY k; if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, kEntry, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &k)) { RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2); RegCloseKey(k); }
}
inline HRESULT DropEntry() { const LSTATUS s = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kEntry, KEY_WOW64_64KEY, 0); return s == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(s); }
// Everything the programs ever leave in the folder. Anything else in there is somebody's, and stays.
inline HRESULT DropFiles() {
    HRESULT first = S_OK; const std::wstring d = Folder() + L"\\"; auto drop = [&](const std::wstring& p) { const HRESULT hr = Drop(p); if (FAILED(hr) && SUCCEEDED(first)) first = hr; };
    for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, L"DesktopTilt.ini.bak", L"DesktopTilt.log", L"DesktopTilt.prev.log"}) { drop(d + n); drop(d + n + L".new"); drop(d + n + L".old"); } drop(d + kSetup + L".new"); drop(d + kSetup + L".old"); if (!Same(Self(), d + kSetup)) drop(d + kSetup); return first;
}
// The uninstaller cannot delete the file it runs from, but it can move it: to a new folder that only
// administrators can write to, from where a command that waits for the end of this program deletes it.
inline HRESULT MoveSelfAway() {
    const std::wstring self = Self(); if (!Same(Parent(self), Folder())) return S_OK; wchar_t win[MAX_PATH]; GetSystemWindowsDirectoryW(win, MAX_PATH); GUID g; wchar_t id[40]; if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, id, 40)) return E_FAIL; const std::wstring d = std::wstring(win) + L"\\Temp\\DesktopTilt-" + id, to = d + L"\\" + kSetup;
    SECURITY_ATTRIBUTES sa{sizeof sa}; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kFolderSddl, SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr)) return Last(); const BOOL made = CreateDirectoryW(d.c_str(), &sa); const HRESULT hr = made ? S_OK : Last(); LocalFree(sa.lpSecurityDescriptor); if (!made) return hr;
    if (!MoveFileExW(self.c_str(), to.c_str(), 0)) { const HRESULT e = Last(); RemoveDirectoryW(d.c_str()); return e; }
    const std::wstring sys = SystemDir(); std::wstring line = L"\"" + sys + L"\\cmd.exe\" /d /c for /l %i in (1,1,3600) do @(del /f /q \"" + to + L"\" & if not exist \"" + to + L"\" (rd \"" + d + L"\" & exit) else \"" + sys + L"\\ping.exe\" -n 2 127.0.0.1)";
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (CreateProcessW((sys + L"\\cmd.exe").c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sys.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    MoveFileExW(to.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT); MoveFileExW(d.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT); return S_OK;   // in case that one is stopped
}

// ---- the whole thing. The steps are what the window shows while it waits, and what a failure is told by.
enum class Step { None, Close, Files, Task, Menu, Entry, Start, Remove, Scheduler, Other };   // Scheduler: the service does not answer; Task: it does, and refuses the task
struct Outcome { Step failed = Step::None; HRESULT error = S_OK; bool restarted = false; bool Ok() const { return failed == Step::None; } };
using Progress = std::function<void(Step)>;
struct Request { bool uninstall = false, logon = true, start = false; std::wstring sid, lang, dir; };   // start: at the end, also when it was not running; lang: put into the settings when given; dir: where

inline Outcome Install(const Request& r, const Progress& at) {
    Outcome o; const std::wstring d = Folder(), ini = d + L"\\" + kIni; const bool fresh = !Exists(d + L"\\" + kExe); bool had = false;
    std::vector<std::wstring> created;   // the folders this installation made, above d, to be taken away again on failure
    // An installed copy somewhere else: this is an update that moves it here. Its settings come along and the old
    // copy goes once everything points at the new one.
    const std::wstring old = RegistryFolder(); const bool moving = !old.empty() && !Same(old, d) && Exists(old + L"\\" + kExe);
    DWORD oldSize = 0, osn = sizeof oldSize; if (moving) RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"EstimatedSize", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &oldSize, &osn);
    std::wstring oldVersion, oldDate;
    if (moving) { wchar_t b[128]; DWORD n = sizeof b; if (RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"DisplayVersion", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, b, &n) == ERROR_SUCCESS) oldVersion = b; n = sizeof b; if (RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"InstallDate", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, b, &n) == ERROR_SUCCESS) oldDate = b; }
    auto fail = [&](Step s, HRESULT hr) {
        o.failed = s; o.error = FAILED(hr) ? hr : E_FAIL; for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, kSetup}) DeleteFileW((d + L"\\" + n + L".new").c_str());
        if (moving) {   // the old copy stays the installed one
            if (s != Step::Files && s != Step::Close) { SetFolder(old); MakeTask(r.sid, r.logon); MakeLinks(); MakeEntry((size_t)oldSize * 1024); if (!oldVersion.empty()) EntryText(L"DisplayVersion", oldVersion); if (!oldDate.empty()) EntryText(L"InstallDate", oldDate); if (had) o.restarted = SUCCEEDED(StartProgram()); SetFolder(d); }
            else if (had) { SetFolder(old); o.restarted = SUCCEEDED(StartProgram()); SetFolder(d); }
            if (fresh) { DropFiles(); RemoveDirectoryW(d.c_str()); }
        } else if (fresh) {
            DropTask(); DropLinks(); DropEntry(); DropFiles(); RemoveDirectoryW(d.c_str());   // a first installation leaves nothing behind
        } else if (had && s != Step::Start) o.restarted = SUCCEEDED(StartProgram());   // an update leaves what was there, running
        for (auto it = created.rbegin(); it != created.rend(); ++it) RemoveDirectoryW(it->c_str());
        return o;
    };
    if (d.empty()) { o.failed = Step::Files; o.error = HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND); return o; }
    at(Step::Files);
    if (!FolderProblem(d).empty()) { o.failed = Step::Files; o.error = HRESULT_FROM_WIN32(ERROR_INVALID_NAME); return o; }
    if (const HRESULT hr = FreeForUs(d); FAILED(hr)) { o.failed = Step::Files; o.error = hr; return o; }
    // Everything above the target must belong to an administrator, and no ordinary user may be able to rename or delete
    // a folder on the way: otherwise the folder could be swapped after it has been secured, and with it the program
    // that starts as administrator.
    if (!PathProblem(d).empty()) { o.failed = Step::Files; o.error = HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED); return o; }
    if (const HRESULT hr = PrepareFolder(d, created); FAILED(hr)) return fail(Step::Files, hr);
    if (const HRESULT hr = SecureFolder(d); FAILED(hr)) return fail(Step::Files, hr);
    // Files that are already there keep their own owner and rights; the setup exe cannot be written over while it runs,
    // so it is secured where it lies instead of being replaced.
    for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, kSetup, L"DesktopTilt.ini.bak", L"DesktopTilt.log", L"DesktopTilt.prev.log"}) {
        const std::wstring f = d + L"\\" + n;
        if (Exists(f)) if (const HRESULT hr = SecureFolder(f); FAILED(hr)) return fail(Step::Files, hr);
    }
    const std::string exe = Resource(3), set = Resource(4), lic = Resource(5); std::string self; if (exe.empty() || set.empty() || lic.empty() || !IniFile::Read(Self(), self, nullptr)) return fail(Step::Files, E_FAIL); const bool own = Same(Self(), d + L"\\" + kSetup);
    for (auto& f : {std::pair{kExe, &exe}, std::pair{kSet, &set}, std::pair{kLicenses, &lic}, std::pair{kSetup, (const std::string*)&self}}) if (f.first != kSetup || !own) if (const HRESULT hr = Put(d + L"\\" + f.first, *f.second); FAILED(hr)) return fail(Step::Files, hr);
    at(Step::Close); if (moving) { SetFolder(old); const bool ok = EndAll(&had); SetFolder(d); if (!ok) return fail(Step::Close, E_FAIL); } if (!EndAll(&had)) return fail(Step::Close, E_FAIL);
    at(Step::Files); std::string was; bool have = moving ? IniFile::Read(old + L"\\" + kIni, was, nullptr) : false; if (!have) have = IniFile::Read(ini, was, nullptr); std::string lang = "auto"; if (have) IniFile::Find(IniFile::Lines(was), "language", lang); const bool ask = !r.lang.empty(); if (ask) lang = r.lang == L"zh" ? "zh" : r.lang == L"en" ? "en" : "auto"; g_zh = ZhFor(lang);   // the settings are read after the settings window has saved
    std::string now = Resource(g_zh ? 1 : 2); if (have) now = IniFile::Merge(was, now); if (ask) now = IniFile::Merge("language = " + lang, now); if (now != was) { if (Exists(ini) && !CopyFileW(ini.c_str(), (ini + L".bak").c_str(), FALSE)) return fail(Step::Files, Last()); if (const HRESULT hr = Put(ini, now); FAILED(hr)) return fail(Step::Files, hr); }
    if (const HRESULT hr = Commit({d + L"\\" + kExe, d + L"\\" + kSet, d + L"\\" + kLicenses, d + L"\\" + kSetup, ini}); FAILED(hr)) return fail(Step::Files, hr);
    at(Step::Task); { ComPtr<ITaskFolder> f; if (const HRESULT hr = Root(f); FAILED(hr)) return fail(Step::Scheduler, hr); } if (const HRESULT hr = MakeTask(r.sid, r.logon); FAILED(hr)) return fail(Step::Task, hr);
    at(Step::Menu); if (const HRESULT hr = MakeLinks(); FAILED(hr)) return fail(Step::Menu, hr);
    at(Step::Entry); if (const HRESULT hr = MakeEntry(exe.size() + set.size() + self.size() + now.size()); FAILED(hr)) return fail(Step::Entry, hr);
    if (moving) { SetFolder(old); DropFiles(); MoveSelfAway(); RemoveDirectoryW(old.c_str()); SetFolder(d); }   // everything points here now: the old copy goes
    if (had || r.start) { at(Step::Start); if (const HRESULT hr = StartProgram(); FAILED(hr)) { o.failed = Step::Start; o.error = hr; return o; } o.restarted = true; } return o;
}
inline Outcome Uninstall(const Progress& at) {   // goes on after a failure; the first one is told
    Outcome o; auto note = [&](Step s, HRESULT hr) { if (FAILED(hr) && o.Ok()) o.failed = s, o.error = hr; }; const std::wstring d = Folder(); if (d.empty()) { note(Step::Remove, HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)); return o; }
    at(Step::Close); if (!EndAll(nullptr)) { note(Step::Close, E_FAIL); return o; } at(Step::Task); note(Step::Task, DropTask()); at(Step::Menu); note(Step::Menu, DropLinks()); at(Step::Remove); note(Step::Remove, DropFiles()); note(Step::Remove, MoveSelfAway());
    if (!RemoveDirectoryW(d.c_str())) { const DWORD e = GetLastError(); if (e != ERROR_DIR_NOT_EMPTY && e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) note(Step::Remove, HRESULT_FROM_WIN32(e)); }
    if (o.Ok()) { at(Step::Entry); note(Step::Entry, DropEntry()); } return o;   // while something is left, it can be uninstalled again
}

// ---- from the part with administrator rights to the window that waits for it: an exit code. Never 259, which would mean "still running".
inline DWORD Code(const Outcome& o) { return (o.restarted ? 1u << 23 : 0) | (o.Ok() ? 0 : (DWORD)o.failed << 24 | (HRESULT_FACILITY(o.error) & 0x7F) << 16 | HRESULT_CODE(o.error)); }
inline Outcome FromCode(DWORD c) { Outcome o; o.restarted = (c >> 23 & 1) != 0; c &= ~(1u << 23); if (!c) return o; const DWORD s = c >> 24; if (!s || s >= (DWORD)Step::Other) { o.restarted = false; o.failed = Step::Other; o.error = E_UNEXPECTED; return o; } o.failed = (Step)s; o.error = (HRESULT)(0x80000000u | (c & 0x7FFFFF)); return o; }
// In words, for the window and for a command line.
inline std::wstring Problem(const Outcome& o, bool uninstall) {
    const wchar_t* w = L""; switch (o.failed) {
    case Step::None: return L""; case Step::Close: w = TR(L"无法关闭正在运行的 DesktopTilt", L"DesktopTilt is running and could not be closed"); break; case Step::Files: w = TR(L"无法写入安装文件夹", L"The installation folder could not be written to"); break;
    case Step::Task: w = uninstall ? TR(L"无法删除计划任务", L"The scheduled task could not be removed") : TR(L"无法创建计划任务", L"The scheduled task could not be created"); break; case Step::Menu: w = TR(L"无法更改“开始”菜单", L"The Start menu could not be changed"); break; case Step::Entry: w = TR(L"无法更改已安装的应用列表", L"The list of installed apps could not be changed"); break;
    case Step::Scheduler: w = TR(L"无法连接 Windows 的任务计划程序服务", L"The Task Scheduler service of Windows could not be reached"); break;
    case Step::Start: w = TR(L"已安装，但无法启动 DesktopTilt", L"DesktopTilt is installed but could not be started"); break; case Step::Remove: w = TR(L"无法删除部分文件", L"Some files could not be removed"); break; default: w = TR(L"安装程序意外终止", L"Setup ended unexpectedly"); }
    // Elsewhere these two are this program's own way of saying that there is no code. From Task Scheduler they are its answer, and all there is to go by (#11).
    const bool theirs = o.failed == Step::Task || o.failed == Step::Scheduler;
    std::wstring s = w; if (!theirs && (o.error == E_FAIL || o.error == E_UNEXPECTED)) return s + TR(L"。", L".");
    PWSTR t = nullptr; const DWORD lang = g_zh ? MAKELANGID(LANG_CHINESE_SIMPLIFIED, SUBLANG_CHINESE_SIMPLIFIED) : MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US); DWORD n = 0; for (DWORD l : {lang, (DWORD)0}) if (!n) n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, (DWORD)o.error, l, (PWSTR)&t, 0, nullptr);
    std::wstring why(t ? t : L"", n); LocalFree(t); while (!why.empty() && wcschr(L"\r\n .\u3002", why.back())) why.pop_back(); wchar_t hex[16]; swprintf_s(hex, L"0x%08X", (unsigned)o.error); return s + TR(L"：", L": ") + (why.empty() ? hex : why + L" (" + hex + L")") + TR(L"。", L".");
}
}  // namespace inst
