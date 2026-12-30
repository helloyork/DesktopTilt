// What the installer does to the computer: the files, the scheduled task that starts the program with
// administrator rights at sign-in, the Start menu, the installed-apps entry. No window in here.
#pragma once
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <taskschd.h>
#include <tlhelp32.h>
#include <winioctl.h>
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
// The owner is the group of the administrators, not the person: the ordinary programs of somebody who is an administrator run
// under the same account, and an owner can always give himself every right. The last two are the packaged apps, as in Program
// Files: the Start menu and the Settings app read the icon as one of them.
static const wchar_t* const kFolderSddl = L"O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)(A;OICI;0x1200a9;;;AC)(A;OICI;0x1200a9;;;S-1-15-2-2)";
static const wchar_t* const kFileSddl = L"O:BAD:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;0x1200a9;;;BU)(A;;0x1200a9;;;AC)(A;;0x1200a9;;;S-1-15-2-2)";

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
inline bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
inline bool Same(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }
inline std::wstring Self() { wchar_t p[2 * MAX_PATH]; const DWORD n = GetModuleFileNameW(nullptr, p, 2 * MAX_PATH); return std::wstring(p, n); }
inline std::wstring Parent(const std::wstring& p) { const size_t i = p.find_last_of(L'\\'); return i == std::wstring::npos ? L"" : p.substr(0, i); }
inline bool Usual(const std::wstring& d) { return Same(d, DefaultFolder()); }   // Program Files: only administrators can make anything there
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
// A drive that can be pulled out and written to on another PC, where these rights mean nothing, or that may be missing at sign-in,
// so that another one gets its letter: USB and cards, network disks, disks made from a file, and those that do not tell.
inline bool Portable(wchar_t drive) {
    const HANDLE h = CreateFileW((std::wstring(L"\\\\.\\") + drive + L":").c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return true;
    STORAGE_PROPERTY_QUERY q{}; q.PropertyId = StorageDeviceProperty; q.QueryType = PropertyStandardQuery; alignas(void*) BYTE b[1024]{}; DWORD n = 0;
    const BOOL ok = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &n, nullptr); CloseHandle(h); if (!ok) return true; const auto* d = (const STORAGE_DEVICE_DESCRIPTOR*)b; if (d->RemovableMedia) return true;
    switch (d->BusType) { case BusTypeScsi: case BusTypeAta: case BusTypeAtapi: case BusTypeSata: case BusTypeSas: case BusTypeRAID: case BusTypeNvme: case BusTypeUfs: case BusTypeSCM: case BusTypeSpaces: return false; default: return true; }
}
// What is wrong with it, in words; empty when it can be installed to. The elevated part checks it too.
inline std::wstring FolderProblem(const std::wstring& p) {
    if (p.empty()) return TR(L"请指定安装位置", L"Specify an install location");
    if (p.size() < 3 || !DriveLetter(p[0]) || p[1] != L':' || p[2] != L'\\') return TR(L"请输入包含驱动器号的完整路径，例如 D:\\DesktopTilt", L"Enter a full path that includes a drive letter, such as D:\\DesktopTilt");
    if (p.size() > 180) return TR(L"路径超出长度限制", L"The path exceeds the maximum length");
    if (p.find_first_of(L"<>\"|?*:%", 3) != std::wstring::npos) return TR(L"路径包含无效字符", L"The path contains invalid characters");
    for (size_t i = 3; i <= p.size(); ) {   // %: Task Scheduler puts the variables of the person into a path, and any program can set those
        size_t j = p.find(L'\\', i); if (j == std::wstring::npos) j = p.size();
        const std::wstring part = p.substr(i, j - i);
        if (part.empty() || part.back() == L'.' || part.back() == L' ' || part.front() == L' ') return TR(L"路径包含无效的文件夹名称", L"The path contains an invalid folder name");
        i = j + 1;
    }
    const UINT kind = GetDriveTypeW(p.substr(0, 3).c_str());
    if (kind == DRIVE_REMOTE) return TR(L"不支持网络驱动器。请选择本地驱动器", L"Network drives are not supported. Select a local drive");
    if (kind == DRIVE_UNKNOWN || kind == DRIVE_NO_ROOT_DIR || kind == DRIVE_CDROM) return TR(L"找不到指定的驱动器", L"The specified drive was not found");
    if (kind != DRIVE_FIXED || (!Same(p.substr(0, 3), DefaultFolder().substr(0, 3)) && Portable(p[0]))) return TR(L"不支持可移动驱动器。请选择内置驱动器", L"Removable drives are not supported. Select an internal drive");
    wchar_t fs[32] = L""; if (!GetVolumeInformationW(p.substr(0, 3).c_str(), nullptr, 0, nullptr, nullptr, nullptr, fs, 32)) return TR(L"指定的驱动器不可用", L"The specified drive is not available");
    if (_wcsicmp(fs, L"NTFS") && _wcsicmp(fs, L"ReFS")) return TR(L"驱动器必须使用 NTFS 或 ReFS 文件系统", L"The drive must use the NTFS or ReFS file system");
    return L"";
}
// ---- a place that ordinary programs cannot change. The program runs as administrator at sign-in without a prompt, so whoever
// can replace it, or the folder it is in, is an administrator.
struct Rights { PSECURITY_DESCRIPTOR sd = nullptr; PSID owner = nullptr; PACL dacl = nullptr; ~Rights() { LocalFree(sd); } Rights() = default; Rights(const Rights&) = delete; Rights& operator=(const Rights&) = delete; };
inline bool RightsOf(const std::wstring& p, Rights& r) { return GetNamedSecurityInfoW(p.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &r.owner, nullptr, &r.dacl, nullptr, &r.sd) == ERROR_SUCCESS; }
// SYSTEM, the group of the administrators, and the installer of Windows. Not a person, whoever that is: see kFolderSddl.
inline bool IsAdminSid(PSID sid) {
    if (!sid) return false; if (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid)) return true;
    PSID ti = nullptr; const bool same = ConvertStringSidToSidW(L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464", &ti) && EqualSid(sid, ti); LocalFree(ti); return same;
}
// Nobody else has any of these rights. inside: nor would he get them on what is made in there.
inline bool OnlyAdmins(const Rights& r, ACCESS_MASK these, bool inside) {
    ACL_SIZE_INFORMATION si{}; if (!r.dacl || !GetAclInformation(r.dacl, &si, sizeof si, AclSizeInformation)) return false;   // no DACL lets everyone in
    for (DWORD i = 0; i < si.AceCount; ++i) {
        void* ace = nullptr; if (!GetAce(r.dacl, i, &ace)) return false; const auto* a = (const ACCESS_ALLOWED_ACE*)ace; const BYTE type = a->Header.AceType;
        if (type == ACCESS_DENIED_ACE_TYPE || type == ACCESS_DENIED_OBJECT_ACE_TYPE || type == ACCESS_DENIED_CALLBACK_ACE_TYPE || type == ACCESS_DENIED_CALLBACK_OBJECT_ACE_TYPE) continue;
        if (!inside && (a->Header.AceFlags & INHERIT_ONLY_ACE)) continue; if (!(a->Mask & these)) continue;   // the mask is in the same place in all of them
        if (type != ACCESS_ALLOWED_ACE_TYPE && type != ACCESS_ALLOWED_CALLBACK_ACE_TYPE) return false; const PSID who = (PSID)&a->SidStart;
        if ((a->Header.AceFlags & INHERIT_ONLY_ACE) && IsWellKnownSid(who, WinCreatorOwnerSid)) continue;   // whoever makes something in there, and only administrators can
        if (!IsAdminSid(who)) return false;
    }
    return true;
}
// A folder on the way: nobody else may rename or delete what is in it, or it. New things in it are harmless.
inline bool WayIsSafe(const Rights& r, bool root) { return OnlyAdmins(r, FILE_DELETE_CHILD | WRITE_DAC | WRITE_OWNER | GENERIC_ALL | (root ? 0 : DELETE), false); }
// The folder itself, or a file in it: nobody else may change anything.
inline bool Tight(const std::wstring& p) {
    Rights r; return RightsOf(p, r) && IsAdminSid(r.owner) && OnlyAdmins(r, FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_EA | FILE_WRITE_ATTRIBUTES | FILE_DELETE_CHILD | DELETE | WRITE_DAC | WRITE_OWNER | GENERIC_WRITE | GENERIC_ALL, true);
}
inline HRESULT Secure(const std::wstring& p, const wchar_t* sddl) {
    PSECURITY_DESCRIPTOR sd = nullptr; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, nullptr)) return Last(); BOOL present = FALSE, def = FALSE; PACL acl = nullptr; PSID owner = nullptr; std::wstring at = p;
    HRESULT hr = GetSecurityDescriptorDacl(sd, &present, &acl, &def) && GetSecurityDescriptorOwner(sd, &owner, &def) ? S_OK : Last();
    if (SUCCEEDED(hr)) hr = HRESULT_FROM_WIN32(SetNamedSecurityInfoW(at.data(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, owner, nullptr, acl, nullptr)); LocalFree(sd); return hr;
}
// With those rights from its first moment. Fails when there is something of that name.
inline HRESULT CreateProtected(const std::wstring& d) {
    SECURITY_ATTRIBUTES sa{sizeof sa}; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kFolderSddl, SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr)) return Last();
    const HRESULT hr = CreateDirectoryW(d.c_str(), &sa) ? S_OK : Last(); LocalFree(sa.lpSecurityDescriptor); return hr;
}
inline HANDLE OpenFolder(const std::wstring& p, DWORD access, DWORD share, DWORD more = 0) { return CreateFileW(p.c_str(), access, share, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | more, nullptr); }
inline std::wstring PathOf(HANDLE h) { wchar_t b[2 * MAX_PATH]; const DWORD n = GetFinalPathNameByHandleW(h, b, 2 * MAX_PATH, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS); return n > 4 && n < 2 * MAX_PATH ? std::wstring(b + 4, n - 4) : std::wstring(); }   // without its \\?\ .
// One folder can be written in several ways: with a short name (C:\PROGRA~1), or through a drive made by subst.
inline bool SameFolder(const std::wstring& a, const std::wstring& b) {
    if (a.empty() || b.empty()) return false; if (Same(a, b)) return true; const DWORD all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE; const HANDLE x = OpenFolder(a, 0, all), y = OpenFolder(b, 0, all); FILE_ID_INFO i{}, j{};
    const bool same = x != INVALID_HANDLE_VALUE && y != INVALID_HANDLE_VALUE && GetFileInformationByHandleEx(x, FileIdInfo, &i, sizeof i) && GetFileInformationByHandleEx(y, FileIdInfo, &j, sizeof j) && i.VolumeSerialNumber == j.VolumeSerialNumber && !memcmp(&i.FileId, &j.FileId, sizeof i.FileId);
    if (x != INVALID_HANDLE_VALUE) CloseHandle(x); if (y != INVALID_HANDLE_VALUE) CloseHandle(y); return same;
}
inline bool SelfIn(const std::wstring& d) { const std::wstring s = Self(), at = Parent(s); return Same(s.substr(at.size() + 1), kSetup) && SameFolder(at, d); }   // this program is the uninstaller in there
// The one way to write it that goes into the task and the registry. What is not there yet is taken as written.
inline std::wstring Canonical(const std::wstring& d) {
    std::wstring at = d, rest; while (!Exists(at)) { const size_t i = at.find_last_of(L'\\'); if (at.size() <= 3 || i == std::wstring::npos) return d; rest = at.substr(i) + rest; at = at.substr(0, i); if (at.size() == 2) at += L'\\'; }
    const HANDLE h = OpenFolder(at, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE); if (h == INVALID_HANDLE_VALUE) return d; std::wstring p = PathOf(h); CloseHandle(h); if (p.size() < 3) return d; while (p.back() == L'\\') p.pop_back(); return p + rest;
}
// Everything the programs and the installer put into the folder.
inline bool OurName(const wchar_t* name) {
    for (const wchar_t* n : {kExe, kSet, kIni, kSetup, kLicenses, L"DesktopTilt.log", L"DesktopTilt.prev.log", L"DesktopTilt.ini.bak"}) for (const wchar_t* end : {L"", L".new", L".old"}) if (Same(name, std::wstring(n) + end)) return true; return false;
}
struct Contents { bool any = false, others = false, odd = false; };   // others: files of somebody else; odd: a folder or a link under one of our names
inline HRESULT Look(const std::wstring& d, Contents& c) {
    WIN32_FIND_DATAW f{}; const HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return Last();
    do { if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue; c.any = true; if (!OurName(f.cFileName)) c.others = true; else if (f.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) c.odd = true; } while (FindNextFileW(h, &f));
    const DWORD e = GetLastError(); FindClose(h); return e == ERROR_NO_MORE_FILES ? S_OK : HRESULT_FROM_WIN32(e);
}
inline std::wstring Menu() { return Known(FOLDERID_CommonPrograms); }
inline std::wstring SystemDir() { wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH); return p; }
inline std::string Resource(int id) { const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); return r ? std::string((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r)) : std::string(); }

// ---- who
inline bool Elevated() { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }
inline std::wstring SidOf(HANDLE process) {
    std::wstring s; HANDLE t = nullptr; if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return s; alignas(void*) BYTE b[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; DWORD n = 0; PWSTR w = nullptr;
    if (GetTokenInformation(t, TokenUser, b, sizeof b, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &w)) { s = w; LocalFree(w); } CloseHandle(t); return s;
}
inline bool IsSid(const std::wstring& s) { PSID p = nullptr; const bool ok = s.compare(0, 4, L"S-1-") == 0 && ConvertStringSidToSidW(s.c_str(), &p); LocalFree(p); return ok; }
inline std::vector<std::wstring> Components(const std::wstring& d) {
    std::vector<std::wstring> v; if (d.size() < 3) return v; v.push_back(d.substr(0, 3));
    for (size_t i = 3; i < d.size(); ) { size_t j = d.find(L'\\', i); if (j == std::wstring::npos) j = d.size(); v.push_back(d.substr(0, j)); i = j + 1; }
    return v;
}
// Why it cannot be installed there: in words for the window, and as a code for the part with administrator rights, which asks
// again. Everything that exists on the way has to be out of the reach of ordinary programs. The folder itself may be missing, or
// empty (then it is made anew), or be as tight as one of ours; a loose one with something in it is not taken over, because
// somebody may have it open, or have put a file there that would be loaded.
struct Refusal { std::wstring why; HRESULT code = S_OK; explicit operator bool() const { return FAILED(code); } };
inline Refusal Refused(const std::wstring& d) {
    auto no = [](std::wstring why, DWORD e) { return Refusal{std::move(why), HRESULT_FROM_WIN32(e)}; }; if (std::wstring w = FolderProblem(d); !w.empty()) return no(std::move(w), ERROR_INVALID_NAME);
    const std::wstring loose = TR(L"此位置的权限配置不符合安装要求。请选择其他位置", L"The permissions on this location do not meet the requirements. Select another location"); const auto parts = Components(d);
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::wstring& p = parts[i]; const DWORD a = GetFileAttributesW(p.c_str()); if (a == INVALID_FILE_ATTRIBUTES) { const DWORD e = GetLastError(); if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) break; return no(TR(L"无法访问此位置", L"This location cannot be accessed"), e); }
        if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return no(TR(L"存在同名文件，无法创建文件夹", L"The folder cannot be created because a file with the same name exists"), ERROR_DIRECTORY);
        if (a & FILE_ATTRIBUTE_REPARSE_POINT) return no(TR(L"安装位置不能包含链接或装入点", L"The install location cannot contain links or mount points"), ERROR_ACCESS_DENIED);
        if (i + 1 < parts.size()) {
            if (Rights r; RightsOf(p, r) && IsAdminSid(r.owner) && WayIsSafe(r, i == 0)) continue;
            return no(i ? loose : std::wstring(TR(L"此驱动器根目录的权限配置不符合安装要求。请选择其他驱动器", L"The permissions on the root of this drive do not meet the requirements. Select another drive")), ERROR_ACCESS_DENIED);
        }
        Contents c; if (const HRESULT hr = Look(d, c); FAILED(hr)) return Refusal{TR(L"无法访问此位置", L"This location cannot be accessed"), hr}; if (!c.any) break;
        const bool tight = Tight(d); if (c.odd || (c.others && (!tight || !(Usual(d) || SameFolder(RegistryFolder(), d))))) return no(TR(L"目标文件夹不为空。请选择其他位置", L"The destination folder is not empty. Select another location"), ERROR_DIR_NOT_EMPTY);
        if (!tight && !Usual(d)) return no(loose, ERROR_ACCESS_DENIED);
    }
    return {};
}
// The place on a drive: in its Program Files, which is made when it is not there. One that ordinary programs can change stays as it
// is, other programs may count on that; then it is a folder of its own in the root.
inline std::wstring PlaceOn(const std::wstring& root) {
    const std::wstring usual = DefaultFolder(); if (usual.size() < 4 || Same(root, usual.substr(0, 3))) return usual; const std::wstring in = root + usual.substr(3), own = root + L"DesktopTilt"; return Refused(in) && !Refused(own) ? own : in;
}
// An empty Program Files that we made on another drive goes with the last thing in it. Windows makes them, too, but those are owned by SYSTEM.
inline void DropPlace(const std::wstring& d) {
    const std::wstring up = Parent(d), usual = Parent(DefaultFolder()); if (up.size() < 4 || Same(up, usual) || !Same(up.substr(3), usual.substr(3)) || !Tight(up)) return;
    bool ours; { Rights r; ours = RightsOf(up, r) && IsWellKnownSid(r.owner, WinBuiltinAdministratorsSid); } if (ours) RemoveDirectoryW(up.c_str());
}
// The drives the window offers, each with its place. A place that is known already (where it is installed, or --dir) stays the one
// of its drive. Not those that cannot be used at all, nor a second letter that subst made.
struct Drive { std::wstring name, place; };
inline std::vector<Drive> Drives(const std::vector<std::wstring>& known) {
    std::vector<Drive> v; const DWORD have = GetLogicalDrives();
    for (wchar_t c = L'A'; c <= L'Z'; ++c) {
        if (!(have & (1u << (c - L'A')))) continue; const std::wstring root = std::wstring(1, c) + L":\\"; if (!FolderProblem(root + L"DesktopTilt").empty()) continue; std::wstring place;
        for (const std::wstring& k : known) if (Same(k.substr(0, 3), root)) { place = k; break; } if (place.empty()) place = PlaceOn(root);
        const HANDLE h = OpenFolder(root, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE); if (h == INVALID_HANDLE_VALUE) continue; const bool own = Same(PathOf(h), root); CloseHandle(h); if (!own) continue;
        wchar_t label[MAX_PATH + 1] = L""; GetVolumeInformationW(root.c_str(), label, MAX_PATH + 1, nullptr, nullptr, nullptr, nullptr, 0); v.push_back({std::wstring(*label ? label : TR(L"本地磁盘", L"Local Disk")) + L" (" + c + L":)", place});
    }
    return v;
}
// Makes what is missing, each folder tight from its first moment. An empty folder that was there is made anew: the old one may be
// open somewhere, with rights from before. In Program Files the rights come from there.
inline HRESULT PrepareFolder(const std::wstring& d, std::vector<std::wstring>& created, bool& made) {
    const bool usual = Usual(d);
    for (const std::wstring& p : Components(d)) {
        const bool last = p.size() == d.size(); bool again = false;
        if (Exists(p)) {
            if (!last) continue; Contents c; if (const HRESULT hr = Look(p, c); FAILED(hr)) return hr;
            if (usual || c.any) {   // it stays. Outside Program Files it has to be tight already, whatever Refused saw a moment ago
                if (Tight(p)) continue; if (!usual) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED); if (const HRESULT hr = Secure(p, kFolderSddl); FAILED(hr)) return hr;
                Contents now; if (const HRESULT hr = Look(p, now); FAILED(hr)) return hr; if (now.others) return HRESULT_FROM_WIN32(ERROR_DIR_NOT_EMPTY); continue;   // put there while it was loose
            }
            for (int i = 0; !RemoveDirectoryW(p.c_str()); ++i) { const HRESULT hr = Last(); if (i == 40) return hr; Sleep(50); } again = true;
        }
        for (int i = 0; ; ++i) { const HRESULT hr = last && usual ? (CreateDirectoryW(p.c_str(), nullptr) ? S_OK : Last()) : CreateProtected(p); if (SUCCEEDED(hr)) break; if (!again || i == 40 || hr != HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) return hr; Sleep(50); }   // a folder that is open somewhere is gone only when that is closed
        if (last) made = true; else created.push_back(p);
    }
    return S_OK;
}
// Keeps the folder and those made above it where they are until the end: while they are open like this, none on the way can be
// renamed or deleted. One cannot be opened so while somebody holds it with the right to do that, or when it is not the folder that
// was asked for.
struct Hold {
    std::vector<HANDLE> all; Hold() = default; ~Hold() { Close(); } Hold(const Hold&) = delete; Hold& operator=(const Hold&) = delete; void Close() { for (HANDLE h : all) CloseHandle(h); all.clear(); }
    HRESULT Take(const std::wstring& d) {
        HANDLE h; for (int i = 0; (h = OpenFolder(d, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_FLAG_OPEN_REPARSE_POINT)) == INVALID_HANDLE_VALUE; ++i) { const HRESULT hr = Last(); if (i == 40) return hr; Sleep(50); } all.push_back(h);
        FILE_ATTRIBUTE_TAG_INFO t{}; return GetFileInformationByHandleEx(h, FileAttributeTagInfo, &t, sizeof t) && (t.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(t.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && Same(PathOf(h), d) ? S_OK : HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
    }
};
// The folder is ours now, and nothing on the way can change any more: is it what it was taken for? Something may have been swapped,
// or put in and taken out again, between the looks before. Whatever they saw, it has to be tight here.
inline HRESULT Settle(const std::wstring& d, const std::vector<std::wstring>& created, Hold& hold) {
    for (const std::wstring& p : created) if (const HRESULT hr = hold.Take(p); FAILED(hr)) return hr; if (const HRESULT hr = hold.Take(d); FAILED(hr) && !Usual(d)) return hr;
    if (!Tight(d)) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED); return Refused(d).code;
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
// "Not found" is also what comes back while the service is not running. Then the task is still there, and is started again with it.
inline bool SchedulerRuns() { SERVICE_STATUS s{}; const SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), v = m ? OpenServiceW(m, L"Schedule", SERVICE_QUERY_STATUS) : nullptr; const bool ok = v && QueryServiceStatus(v, &s) && s.dwCurrentState == SERVICE_RUNNING; if (v) CloseServiceHandle(v); if (m) CloseServiceHandle(m); return ok; }
inline HRESULT NoTask(HRESULT hr) { return hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ? hr : SchedulerRuns() ? S_OK : HRESULT_FROM_WIN32(ERROR_SERVICE_NOT_ACTIVE); }
inline HRESULT DropTask() { ComPtr<ITaskFolder> f; HRESULT hr = Root(f); if (FAILED(hr)) return hr; ComPtr<IRegisteredTask> t; if (hr = f->GetTask(Bstr(kTask).b, &t); FAILED(hr)) return NoTask(hr); return NoTask(f->DeleteTask(Bstr(kTask).b, 0)); }
inline bool TaskMissing() { ComPtr<IRegisteredTask> t; const HRESULT hr = GetTask(t); return FAILED(hr) && SUCCEEDED(NoTask(hr)); }   // for certain: not when it cannot be read
// Installed without the task, because Task Scheduler refuses it on this PC (#11): started by hand, with the rights of the person.
// Kept in the uninstall entry, which only administrators can change.
inline bool ByHand() { DWORD v = 0, n = sizeof v; return RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"StartedByHand", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &v, &n) == ERROR_SUCCESS && v == 1; }
inline bool TaskLeadsTo(const std::wstring& d) {   // so that the folder has to stay: anybody could make another one in its place. Also when the task cannot be read
    ComPtr<ITaskFolder> f; if (FAILED(Root(f))) return true; ComPtr<IRegisteredTask> t; if (const HRESULT hr = f->GetTask(Bstr(kTask).b, &t); FAILED(hr)) return FAILED(NoTask(hr)); BSTR x = nullptr; if (FAILED(t->get_Xml(&x)) || !x) return true; std::wstring s = x; SysFreeString(x);
    const size_t a = s.find(L"<Command>"), b = s.find(L"</Command>"); if (a == std::wstring::npos || b == std::wstring::npos) return true; s = s.substr(a + 9, b - a - 9); for (size_t i = 0; (i = s.find(L"&amp;", i)) != std::wstring::npos; ++i) s.erase(i + 1, 4); return SameFolder(Parent(s), d);
}
inline bool AtLogon() {   // what it does now; on when there is no task yet
    if (ByHand()) return false;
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
// Without the task. The part with administrator rights must not hand them on: it takes those of the shell, whose owner is the person at
// the desktop. There is none when it is started from outside the desktop; then nothing is started.
inline HRESULT StartAsPerson() {
    const std::wstring d = Folder(), exe = d + L"\\" + kExe; std::wstring line = L"\"" + exe + L"\""; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; HRESULT hr = S_OK;
    if (!Elevated()) hr = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, d.c_str(), &si, &pi) ? S_OK : Last();
    else {
        DWORD pid = 0; const HWND w = GetShellWindow(); if (!w || !GetWindowThreadProcessId(w, &pid)) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND); const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return Last(); HANDLE t = nullptr, own = nullptr;
        if (!OpenProcessToken(p, TOKEN_DUPLICATE, &t) || !DuplicateTokenEx(t, TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID, nullptr, SecurityImpersonation, TokenPrimary, &own) || !CreateProcessWithTokenW(own, 0, exe.c_str(), line.data(), 0, nullptr, d.c_str(), &si, &pi)) hr = Last();
        if (own) CloseHandle(own); if (t) CloseHandle(t); CloseHandle(p);
    }
    if (FAILED(hr)) return hr; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); for (int i = 0; i < 50; ++i) { if (Running()) return S_OK; Sleep(100); } return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
inline HRESULT StartProgram() {   // through the task: no prompt, and with the rights of the person at the desktop whoever asks
    if (ByHand()) return StartAsPerson(); ComPtr<IRegisteredTask> t; HRESULT hr = GetTask(t); ComPtr<IRunningTask> r; if (SUCCEEDED(hr)) hr = t->Run(None(), &r); if (FAILED(hr)) return hr; for (int i = 0; i < 50; ++i) { if (Running()) return S_OK; Sleep(100); } return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
inline bool EndAll(bool* had) {   // the settings window saves what is waiting
    const std::wstring d = Folder() + L"\\"; return EndWindow(kSettingsClass, WM_CLOSE, 0, 3000, nullptr) && EndWindow(kOverlayClass, WM_APP_COMMAND, kCommandQuit, 10000, had) && EndFrom(d + kSet, nullptr) && EndFrom(d + kExe, had);
}

// ---- files, shortcuts, the installed-apps entry
inline HRESULT Drop(const std::wstring& path);
inline HRESULT Put(const std::wstring& path, const std::string& data) {   // beside its place, always a new file; Commit puts it there
    if (const HRESULT hr = Drop(path + L".new"); FAILED(hr)) return hr; const HANDLE f = CreateFileW((path + L".new").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return Last(); DWORD n = 0; HRESULT hr = WriteFile(f, data.data(), (DWORD)data.size(), &n, nullptr) && n == data.size() && FlushFileBuffers(f) ? S_OK : Last(); CloseHandle(f); return hr;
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
inline HRESULT MakeLinks(bool byHand) {
    const std::wstring d = Folder(); if (Menu().empty()) return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND); Drop(SetLink(!g_zh));   // the other language's, from before
    const HRESULT hr = byHand ? Link(MainLink(), d + L"\\" + kExe, L"", d, d + L"\\" + kExe, SW_SHOWMINNOACTIVE) : Link(MainLink(), SystemDir() + L"\\schtasks.exe", std::wstring(L"/run /tn ") + kTask, SystemDir(), d + L"\\" + kExe, SW_SHOWMINNOACTIVE);   // through the task, so without a prompt
    return FAILED(hr) ? hr : Link(SetLink(g_zh), d + L"\\" + kSet, L"", d, d + L"\\" + kSet, SW_SHOWNORMAL);
}
inline HRESULT DropLinks() { HRESULT a = Drop(MainLink()), b = Drop(SetLink(true)), c = Drop(SetLink(false)); return FAILED(a) ? a : FAILED(b) ? b : c; }
inline std::wstring Installed() {   // the version there now; "?" for a copy from before there were versions; empty: none
    wchar_t v[64] = L""; DWORD n = sizeof v; if (!Exists(Folder() + L"\\" + kExe)) return L""; return RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"DisplayVersion", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, v, &n) == ERROR_SUCCESS && *v ? v : L"?";
}
inline HRESULT MakeEntry(size_t bytes, bool byHand) {
    HKEY k; LSTATUS s = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kEntry, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &k, nullptr); if (s) return HRESULT_FROM_WIN32(s); const std::wstring d = Folder(), un = L"\"" + d + L"\\" + kSetup + L"\" --uninstall";
    auto text = [&](const wchar_t* n, const std::wstring& v) { if (!s) s = RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2); }; auto num = [&](const wchar_t* n, DWORD v) { if (!s) s = RegSetValueExW(k, n, 0, REG_DWORD, (const BYTE*)&v, 4); };
    SYSTEMTIME t; GetLocalTime(&t); wchar_t day[16]; swprintf_s(day, L"%04u%02u%02u", t.wYear, t.wMonth, t.wDay);
    text(L"DisplayName", L"DesktopTilt"); text(L"DisplayVersion", L"" DT_VERSION); text(L"Publisher", L"" DT_COMPANY); text(L"DisplayIcon", d + L"\\" + kExe + L",0"); text(L"InstallLocation", d); text(L"InstallDate", day); text(L"UninstallString", un); text(L"QuietUninstallString", un + L" --silent"); num(L"EstimatedSize", (DWORD)((bytes + 1023) / 1024)); num(L"NoModify", 1); num(L"NoRepair", 1);
    num(L"VersionMajor", DT_VERSION_MAJOR); num(L"VersionMinor", DT_VERSION_MINOR); num(L"StartedByHand", byHand); RegCloseKey(k); return HRESULT_FROM_WIN32(s);
}
inline void EntryText(const wchar_t* n, const std::wstring& v) {   // put one of the entry's texts back, after a failed move
    HKEY k; if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, kEntry, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &k)) { RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2); RegCloseKey(k); }
}
inline HRESULT DropEntry() { const LSTATUS s = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kEntry, KEY_WOW64_64KEY, 0); return s == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(s); }
// Everything the programs ever leave in the folder. Anything else in there is somebody's, and stays.
inline HRESULT DropFiles() {
    HRESULT first = S_OK; const std::wstring d = Folder() + L"\\"; auto drop = [&](const std::wstring& p) { const HRESULT hr = Drop(p); if (FAILED(hr) && SUCCEEDED(first)) first = hr; };
    for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, L"DesktopTilt.ini.bak", L"DesktopTilt.log", L"DesktopTilt.prev.log"}) { drop(d + n); drop(d + n + L".new"); drop(d + n + L".old"); } drop(d + kSetup + L".new"); drop(d + kSetup + L".old"); if (!SelfIn(Folder())) drop(d + kSetup); return first;
}
// The uninstaller cannot delete the file it runs from, but it can move it on the same drive: to a new folder that only
// administrators can write to, in Windows\Temp or at the root of another drive, from where a command that waits for the end of this program deletes it.
inline HRESULT MoveSelfAway() {
    const std::wstring self = Self(); if (!SelfIn(Folder())) return S_OK; wchar_t win[MAX_PATH]; GetSystemWindowsDirectoryW(win, MAX_PATH); GUID g; wchar_t id[40]; if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, id, 40)) return E_FAIL; const std::wstring d = (Same(self.substr(0, 3), std::wstring(win).substr(0, 3)) ? std::wstring(win) + L"\\Temp\\DesktopTilt-" : self.substr(0, 3) + L"DesktopTilt-") + id, to = d + L"\\" + kSetup;
    SECURITY_ATTRIBUTES sa{sizeof sa}; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kFolderSddl, SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr)) return Last(); const BOOL made = CreateDirectoryW(d.c_str(), &sa); const HRESULT hr = made ? S_OK : Last(); LocalFree(sa.lpSecurityDescriptor); if (!made) return hr;
    if (!MoveFileExW(self.c_str(), to.c_str(), 0)) { const HRESULT e = Last(); RemoveDirectoryW(d.c_str()); return e; }
    const std::wstring sys = SystemDir(); std::wstring line = L"\"" + sys + L"\\cmd.exe\" /d /c for /l %i in (1,1,3600) do @(del /f /q \"" + to + L"\" & if not exist \"" + to + L"\" (rd \"" + d + L"\" & exit) else \"" + sys + L"\\ping.exe\" -n 2 127.0.0.1)";
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (CreateProcessW((sys + L"\\cmd.exe").c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sys.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    MoveFileExW(to.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT); MoveFileExW(d.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT); return S_OK;   // in case that one is stopped
}

// ---- the whole thing. The steps are what the window shows while it waits, and what a failure is told by.
enum class Step { None, Close, Files, Task, Menu, Entry, Start, Remove, Scheduler, Other };   // Scheduler: the service does not answer; Task: it does, and refuses the task
struct Outcome { Step failed = Step::None; HRESULT error = S_OK; bool restarted = false, byHand = false; bool Ok() const { return failed == Step::None; } };
using Progress = std::function<void(Step)>;
struct Request { bool uninstall = false, logon = true, start = false; std::wstring sid, lang, dir; };   // start: at the end, also when it was not running; lang: put into the settings when given; dir: where

inline Outcome Install(const Request& r, const Progress& at) {
    Outcome o; const std::wstring asked = Folder(); auto never = [&](HRESULT hr) { o.failed = Step::Files; o.error = hr; return o; }; if (asked.empty()) return never(HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND));
    at(Step::Files); if (const Refusal no = Refused(asked)) return never(no.code);   // as it was written, in which a link can still be seen
    const std::wstring d = Canonical(asked), ini = d + L"\\" + kIni; if (!Same(d, asked)) if (const Refusal no = Refused(d)) return never(no.code); SetFolder(d);
    const bool fresh = !Exists(d + L"\\" + kExe); const bool wasByHand = ByHand(); bool had = false, made = false, wrote = false; Hold hold;
    std::vector<std::wstring> created;   // the folders this installation made, above d, to be taken away again on failure
    // An installed copy somewhere else: this is an update that moves it here. Its settings come along and the old
    // copy goes once everything points at the new one.
    const std::wstring old = RegistryFolder(); const bool moving = !old.empty() && !SameFolder(old, d) && Exists(old + L"\\" + kExe);
    DWORD oldSize = 0, osn = sizeof oldSize; if (moving) RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"EstimatedSize", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &oldSize, &osn);
    std::wstring oldVersion, oldDate;
    if (moving) { wchar_t b[128]; DWORD n = sizeof b; if (RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"DisplayVersion", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, b, &n) == ERROR_SUCCESS) oldVersion = b; n = sizeof b; if (RegGetValueW(HKEY_LOCAL_MACHINE, kEntry, L"InstallDate", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, b, &n) == ERROR_SUCCESS) oldDate = b; }
    auto fail = [&](Step s, HRESULT hr) {
        o.failed = s; o.error = FAILED(hr) ? hr : E_FAIL; hold.Close(); if (wrote) for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, kSetup}) DeleteFileW((d + L"\\" + n + L".new").c_str());
        if (moving) {   // the old copy stays the installed one
            if (s != Step::Files && s != Step::Close) { SetFolder(old); const bool none = FAILED(MakeTask(r.sid, r.logon)); if (none && TaskLeadsTo(d)) DropTask(); MakeLinks(none && wasByHand); MakeEntry((size_t)oldSize * 1024, none && wasByHand); if (!oldVersion.empty()) EntryText(L"DisplayVersion", oldVersion); if (!oldDate.empty()) EntryText(L"InstallDate", oldDate); }
            if (had) { SetFolder(old); o.restarted = SUCCEEDED(StartProgram()); } SetFolder(d);
        } else if (fresh && wrote) {   // a first installation leaves nothing behind
            DropTask(); DropLinks(); DropEntry();
        } else if (had && s != Step::Start) o.restarted = SUCCEEDED(StartProgram());   // an update leaves what was there, running
        if ((made || fresh) && !Usual(d) && TaskLeadsTo(d)) return o; if (fresh && wrote) DropFiles(); if (made || (fresh && wrote)) RemoveDirectoryW(d.c_str());
        for (auto it = created.rbegin(); it != created.rend(); ++it) RemoveDirectoryW(it->c_str());
        return o;
    };
    if (const HRESULT hr = PrepareFolder(d, created, made); FAILED(hr)) return fail(Step::Files, hr);
    if (const HRESULT hr = Settle(d, created, hold); FAILED(hr)) return fail(Step::Files, hr);
    for (const wchar_t* n : {kExe, kSet, kIni, kLicenses, kSetup, L"DesktopTilt.ini.bak", L"DesktopTilt.log", L"DesktopTilt.prev.log"}) if (const std::wstring f = d + L"\\" + n; Exists(f) && !Tight(f)) if (const HRESULT hr = Secure(f, kFileSddl); FAILED(hr)) return fail(Step::Files, hr);   // those that are not replaced too
    const std::string exe = Resource(3), set = Resource(4), lic = Resource(5); std::string self; if (exe.empty() || set.empty() || lic.empty() || !IniFile::Read(Self(), self, nullptr)) return fail(Step::Files, E_FAIL); const bool own = SelfIn(d); wrote = true;
    for (auto& f : {std::pair{kExe, &exe}, std::pair{kSet, &set}, std::pair{kLicenses, &lic}, std::pair{kSetup, (const std::string*)&self}}) if (f.first != kSetup || !own) if (const HRESULT hr = Put(d + L"\\" + f.first, *f.second); FAILED(hr)) return fail(Step::Files, hr);
    at(Step::Close); if (moving) { SetFolder(old); const bool ok = EndAll(&had); SetFolder(d); if (!ok) return fail(Step::Close, E_FAIL); } if (!EndAll(&had)) return fail(Step::Close, E_FAIL);
    at(Step::Files); std::string was; bool have = moving ? IniFile::Read(old + L"\\" + kIni, was, nullptr) : false; if (!have) have = IniFile::Read(ini, was, nullptr); std::string lang = "auto"; if (have) IniFile::Find(IniFile::Lines(was), "language", lang); const bool ask = !r.lang.empty(); if (ask) lang = r.lang == L"zh" ? "zh" : r.lang == L"en" ? "en" : "auto"; g_zh = ZhFor(lang);   // the settings are read after the settings window has saved
    std::string now = Resource(g_zh ? 1 : 2); if (have) now = IniFile::Merge(was, now); if (ask) now = IniFile::Merge("language = " + lang, now); if (now != was || moving) { if (Exists(ini) && !CopyFileW(ini.c_str(), (ini + L".bak").c_str(), FALSE)) return fail(Step::Files, Last()); if (const HRESULT hr = Put(ini, now); FAILED(hr)) return fail(Step::Files, hr); }
    if (const HRESULT hr = Commit({d + L"\\" + kExe, d + L"\\" + kSet, d + L"\\" + kLicenses, d + L"\\" + kSetup, ini}); FAILED(hr)) return fail(Step::Files, hr);
    at(Step::Task); { ComPtr<ITaskFolder> f; if (const HRESULT hr = Root(f); FAILED(hr)) return fail(Step::Scheduler, hr); } if (const HRESULT hr = MakeTask(r.sid, r.logon); FAILED(hr)) { if (r.logon || !TaskMissing()) return fail(Step::Task, hr); o.byHand = true; }   // it is not needed when nothing is to start at sign-in. One that is there is not left behind: it would go on starting what it did
    at(Step::Menu); if (const HRESULT hr = MakeLinks(o.byHand); FAILED(hr)) return fail(Step::Menu, hr);
    at(Step::Entry); if (const HRESULT hr = MakeEntry(exe.size() + set.size() + self.size() + now.size(), o.byHand); FAILED(hr)) return fail(Step::Entry, hr);
    if (moving) { SetFolder(old); DropFiles(); MoveSelfAway(); RemoveDirectoryW(old.c_str()); DropPlace(old); SetFolder(d); }   // everything points here now: the old copy goes
    if (had || r.start) { at(Step::Start); if (const HRESULT hr = StartProgram(); FAILED(hr)) { if (o.byHand) return o; o.failed = Step::Start; o.error = hr; return o; } o.restarted = true; } return o;
}
// Goes on after a failure; the first one is told. Only a task that stays ends it: with the files gone, others
// could make the folder again and have what they put there started by it.
inline Outcome Uninstall(const Progress& at) {
    Outcome o; auto note = [&](Step s, HRESULT hr) { if (FAILED(hr) && o.Ok()) o.failed = s, o.error = hr; }; const std::wstring d = Folder(); if (d.empty()) { note(Step::Remove, HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)); return o; }
    at(Step::Close); if (!EndAll(nullptr)) { note(Step::Close, E_FAIL); return o; } at(Step::Task); note(Step::Task, DropTask()); if (!o.Ok()) return o; at(Step::Menu); note(Step::Menu, DropLinks()); at(Step::Remove); note(Step::Remove, DropFiles()); note(Step::Remove, MoveSelfAway());
    if (!RemoveDirectoryW(d.c_str())) { const DWORD e = GetLastError(); if (e != ERROR_DIR_NOT_EMPTY && e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) note(Step::Remove, HRESULT_FROM_WIN32(e)); } DropPlace(d);
    if (o.Ok()) { at(Step::Entry); note(Step::Entry, DropEntry()); } return o;   // while something is left, it can be uninstalled again
}

// ---- from the part with administrator rights to the window that waits for it: an exit code. Never 259, which would mean "still running".
static constexpr DWORD kByHand = 1u << 22;   // only with nothing failed: otherwise the bit belongs to the error
inline DWORD Code(const Outcome& o) { return (o.restarted ? 1u << 23 : 0) | (o.Ok() ? (o.byHand ? kByHand : 0) : (DWORD)o.failed << 24 | (HRESULT_FACILITY(o.error) & 0x7F) << 16 | HRESULT_CODE(o.error)); }
inline Outcome FromCode(DWORD c) { Outcome o; o.restarted = (c >> 23 & 1) != 0; c &= ~(1u << 23); if (c == kByHand) { o.byHand = true; return o; } if (!c) return o; const DWORD s = c >> 24; if (!s || s >= (DWORD)Step::Other) { o.restarted = false; o.failed = Step::Other; o.error = E_UNEXPECTED; return o; } o.failed = (Step)s; o.error = (HRESULT)(0x80000000u | (c & 0x7FFFFF)); return o; }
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
