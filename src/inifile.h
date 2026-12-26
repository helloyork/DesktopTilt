// DesktopTilt.ini for the settings window. The file stays the user's: a change replaces one value and
// leaves comments, order and everything else alone. Changes made elsewhere in the meantime are kept,
// because the file is read again right before every write.
#pragma once
#include <windows.h>
#include <aclapi.h>
#pragma comment(lib, "advapi32.lib")
#include <map>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
#include "ini_text.h"

struct IniFile : IniText {
    std::wstring path; std::string shipped;                 // the file as it ships: the defaults
    std::vector<std::string> lines; bool bom = false, crlf = false; FILETIME stamp{};
    std::wstring loadedPath; uint64_t bytes = 0; bool loaded = false;
    std::map<std::string, std::string> pending;             // changed here, not written yet

    static constexpr size_t kIniLimit = 4 * 1024 * 1024;
    static bool Read(const std::wstring& p, std::string& out, FILETIME* t, size_t limit = 64 * 1024 * 1024) {
        for (int i = 0; i < 6; ++i) {
            // Deny in-place writes while reading, but permit atomic replacement by an editor.
            HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (f == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_SHARING_VIOLATION) return false; Sleep(25); continue; }
            LARGE_INTEGER size{}; FILETIME time{};
            if (!GetFileSizeEx(f, &size) || size.QuadPart < 0 || (uint64_t)size.QuadPart > limit || !GetFileTime(f, nullptr, nullptr, &time)) { CloseHandle(f); return false; }
            std::string data; data.reserve((size_t)size.QuadPart); char b[8192]; DWORD n = 0; bool ok = true;
            while ((ok = ReadFile(f, b, sizeof b, &n, nullptr) != 0) && n) {
                if (n > limit || data.size() > limit - n) { ok = false; break; }
                data.append(b, n);
            }
            CloseHandle(f);
            if (!ok || data.size() != (size_t)size.QuadPart) return false;
            if (t) *t = time; out.swap(data); return true;
        }
        return false;
    }
    bool Load() {
        std::string t; FILETIME time{}; const bool ok = Read(path, t, &time, kIniLimit);
        // A temporary sharing or read error must not reset the UI to defaults.
        // Keep the previous good snapshot only for the same file.
        if (!ok && loaded && loadedPath == path) return false;
        if (!ok) t = shipped;
        lines = Lines(t, &bom, &crlf); loaded = ok; loadedPath = path;
        stamp = time; bytes = t.size(); return ok;
    }
    bool ChangedOutside() const {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) &&
            (!loaded || loadedPath != path || CompareFileTime(&d.ftLastWriteTime, &stamp) != 0 ||
             ((uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow) != bytes);
    }

    std::string Default(const std::string& key) const { std::string v; Find(Lines(shipped), key, v); return v; }
    LegacyKeys OldHotkeys() const { std::string list; Find(lines, "hotkey", list); return ParseLegacyKeys(list); }
    std::string Get(const std::string& key) const {
        if (auto i = pending.find(key); i != pending.end()) return i->second;
        // The same migration rules as installer Merge; do not build a second list.
        if (key == "hotkey" || key == "hotkey_spare")
            if (auto k = OldHotkeys(); k.list) return key == "hotkey" ? k.first : k.second;
        std::string v; return Find(lines, key, v) ? v : Default(key);
    }
    void Set(const std::string& key, const std::string& val) {
        if (key == "hotkey" || key == "hotkey_spare") if (auto k = OldHotkeys(); k.list) {
            pending.try_emplace("hotkey", std::move(k.first)); pending.try_emplace("hotkey_spare", std::move(k.second));
        }
        pending[key] = val;
    }
    // Serialize the two DesktopTilt writers (settings and renderer's layout save). A unique
    // staging path cannot collide with the setup program's .new or another process's probe.
    struct WriteLock {
        HANDLE h = CreateMutexW(nullptr, FALSE, L"Global\\DesktopTilt.ini.writer");
        bool held = false;
        WriteLock() { if (h) { const DWORD r = WaitForSingleObject(h, 250); held = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED; } }
        ~WriteLock() { if (held) ReleaseMutex(h); if (h) CloseHandle(h); }
    };
    static std::wstring TempPath(const std::wstring& path) {
        static std::atomic<unsigned long> seq{0};
        return path + L".new." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64()) + L"." + std::to_wstring(++seq);
    }
    static bool SameVersion(const std::wstring& path, bool existed, FILETIME time, size_t size) {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) {
            const DWORD e = GetLastError(); return !existed && (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND);
        }
        const uint64_t bytes = (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
        return existed && !(d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) && bytes == size && !CompareFileTime(&time, &d.ftLastWriteTime);
    }
    // Preserve existing security when replacing the configuration, especially when the
    // elevated installation is edited through a different administrator account.
    static bool CopySecurity(const std::wstring& from, const std::wstring& to) {
        PSID owner = nullptr, current = nullptr; PACL dacl = nullptr; PSECURITY_DESCRIPTOR src = nullptr, dst = nullptr;
        DWORD e = GetNamedSecurityInfoW(const_cast<wchar_t*>(from.c_str()), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, nullptr, &dacl, nullptr, &src);
        if (e == ERROR_SUCCESS) e = GetNamedSecurityInfoW(const_cast<wchar_t*>(to.c_str()), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &current, nullptr, nullptr, nullptr, &dst);
        SECURITY_DESCRIPTOR_CONTROL control = 0; DWORD revision = 0;
        if (e == ERROR_SUCCESS && src && owner && current && GetSecurityDescriptorControl(src, &control, &revision)) {
            SECURITY_INFORMATION change = DACL_SECURITY_INFORMATION | ((control & SE_DACL_PROTECTED) ? PROTECTED_DACL_SECURITY_INFORMATION : UNPROTECTED_DACL_SECURITY_INFORMATION);
            if (!EqualSid(owner, current)) change |= OWNER_SECURITY_INFORMATION;
            e = SetNamedSecurityInfoW(const_cast<wchar_t*>(to.c_str()), SE_FILE_OBJECT, change, (change & OWNER_SECURITY_INFORMATION) ? owner : nullptr, nullptr, dacl, nullptr);
        } else if (e == ERROR_SUCCESS) e = ERROR_INVALID_SECURITY_DESCR;
        LocalFree(src); LocalFree(dst); return e == ERROR_SUCCESS;
    }
    // All or nothing for a normal completed write: preserve the other writer's changes and
    // never turn a transient read failure into replacement by the shipped defaults.
    bool Save() {
        if (pending.empty()) return true;
        WriteLock lock; if (!lock.held) return false;
        const DWORD attr = GetFileAttributesW(path.c_str());
        const DWORD attrErr = attr == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
        const bool existed = attr != INVALID_FILE_ATTRIBUTES;
        if ((existed && (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) ||
            (!existed && attrErr != ERROR_FILE_NOT_FOUND && attrErr != ERROR_PATH_NOT_FOUND)) return false;
        std::string original; FILETIME time{}; if (existed && !Read(path, original, &time, kIniLimit)) return false;
        const auto ship = Lines(shipped); bool outBom = false, outCRLF = false;
        auto next = Lines(existed ? original : shipped, &outBom, &outCRLF);
        for (auto& p : pending) Put(next, ship, p.first, p.second);
        const std::string t = Join(next, outBom, outCRLF);
        if (t.size() > kIniLimit) return false;
        const std::wstring tmp = TempPath(path);
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0; bool ok = WriteFile(f, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size() && FlushFileBuffers(f); CloseHandle(f);
        if (ok && existed) ok = CopySecurity(path, tmp);
        // Another editor may have changed/replaced the original while we wrote our temporary file.
        // Recheck on each retry, so it is never intentionally overwritten with a stale snapshot.
        bool moved = false;
        for (int i = 0; ok && i < 8; ++i) {
            if (!SameVersion(path, existed, time, original.size())) break;
            if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { moved = true; break; }
            Sleep(25);
        }
        if (!moved) { DeleteFileW(tmp.c_str()); return false; }
        pending.clear(); lines = std::move(next); bom = outBom; crlf = outCRLF;
        loaded = true; loadedPath = path; bytes = t.size();
        WIN32_FILE_ATTRIBUTE_DATA d{}; if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) stamp = d.ftLastWriteTime;
        return true;
    }
};
