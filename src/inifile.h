// DesktopTilt.ini for the settings window. The file stays the user's: a change replaces one value and
// leaves comments, order and everything else alone. Changes made elsewhere in the meantime are kept,
// because the file is read again right before every write.
#pragma once
#include <windows.h>
#include <map>
#include <string>
#include <vector>

struct IniFile {
    std::wstring path; std::string shipped;                 // the file as it ships: the defaults
    std::vector<std::string> lines; bool bom = false, crlf = false; FILETIME stamp{};
    std::map<std::string, std::string> pending;             // changed here, not written yet

    static std::string Trim(const std::string& s) { const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
    static bool Split(const std::string& l, std::string& key, std::string& val, size_t* at = nullptr, size_t* end = nullptr) {   // the program's own rules: "#" and ";" start a comment
        size_t c = l.find_first_of("#;"); if (c == std::string::npos) c = l.size(); const size_t e = l.find('='); if (e == std::string::npos || e >= c) return false;
        key = Trim(l.substr(0, e)); val = Trim(l.substr(e + 1, c - e - 1)); if (at) *at = e + 1; if (end) *end = c; return !key.empty();
    }
    static std::vector<std::string> Lines(std::string t, bool* bom = nullptr, bool* crlf = nullptr) {
        const bool b = t.compare(0, 3, "\xEF\xBB\xBF") == 0; if (b) t.erase(0, 3); if (bom) *bom = b; if (crlf) *crlf = t.find("\r\n") != std::string::npos;
        std::vector<std::string> v; size_t i = 0; while (i <= t.size()) { size_t e = t.find('\n', i); if (e == std::string::npos) e = t.size(); std::string l = t.substr(i, e - i); if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); i = e + 1; } return v;
    }
    static bool Find(const std::vector<std::string>& v, const std::string& key, std::string& val) { bool f = false; std::string k, x; for (auto& l : v) if (Split(l, k, x) && k == key) { val = x; f = true; } return f; }   // the last one counts
    static bool Read(const std::wstring& p, std::string& out, FILETIME* t) {
        for (int i = 0; i < 20; ++i) {
            HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (f == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_SHARING_VIOLATION) return false; Sleep(25); continue; }
            out.clear(); char b[4096]; DWORD n = 0; bool ok; while ((ok = ReadFile(f, b, sizeof b, &n, nullptr) != 0) && n) out.append(b, n); if (t) GetFileTime(f, nullptr, nullptr, t); CloseHandle(f); return ok;
        }
        return false;
    }
    bool Load() { std::string t; const bool ok = Read(path, t, &stamp); if (!ok) t = shipped; lines = Lines(t, &bom, &crlf); return ok; }
    bool ChangedOutside() const { WIN32_FILE_ATTRIBUTE_DATA d{}; return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) && CompareFileTime(&d.ftLastWriteTime, &stamp) != 0; }

    std::string Default(const std::string& key) const { std::string v; Find(Lines(shipped), key, v); return v; }
    std::string Get(const std::string& key) const {
        if (auto i = pending.find(key); i != pending.end()) return i->second;
        std::string v; const bool has = Find(lines, key, v);
        if (key == "hotkey" || key == "hotkey_spare") {      // older files: one list, with Win+Tab in it
            std::string list; if (Find(lines, "hotkey", list) && list.find(',') != std::string::npos) {
                std::vector<std::string> k; size_t i = 0; while (i <= list.size()) { size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); const std::string x = Trim(list.substr(i, e - i)); if (!x.empty() && x != "Win+Tab") k.push_back(x); i = e + 1; }
                const size_t at = key == "hotkey" ? 0 : 1; return at < k.size() ? k[at] : ""; } }
        return has ? v : Default(key);
    }
    void Set(const std::string& key, const std::string& val) {
        if (key == "hotkey" || key == "hotkey_spare") { std::string list; if (Find(lines, "hotkey", list) && list.find(',') != std::string::npos) for (const char* k : {"hotkey", "hotkey_spare"}) if (!pending.count(k)) pending[k] = Get(k); }
        pending[key] = val;
    }
    static void Put(std::vector<std::string>& v, const std::vector<std::string>& ship, const std::string& key, const std::string& val) {
        std::string k, x; size_t a = 0, e = 0; int at = -1; for (size_t i = 0; i < v.size(); ++i) if (Split(v[i], k, x) && k == key) at = (int)i;
        std::string l = key + " = "; if (at >= 0) l = v[at]; else for (auto& s : ship) if (Split(s, k, x) && k == key) l = s;
        if (!Split(l, k, x, &a, &e)) a = e = l.size(); const std::string tail = l.substr(e); std::string head = l.substr(0, a) + (val.empty() ? "" : " " + val);
        if (!tail.empty()) head.append(head.size() + 1 < e ? e - head.size() : 1, ' ');      // the comment stays where it was
        l = head + tail; if (at >= 0) v[at] = l; else { while (!v.empty() && v.back().empty()) v.pop_back(); v.push_back(l); v.push_back(""); }
    }
    // An update: the new file, with its comments and entries, and the values the old one had for them; entries that are gone, are gone. The only
    // place where the rules for older files are written down; test\setup.ps1 has the cases.
    static std::string Merge(const std::string& old, const std::string& fresh) {
        std::map<std::string, std::string> have; std::string k, x; for (auto& l : Lines(old)) if (Split(l, k, x)) have[k] = x;
        if (have["hotkey"].find(',') != std::string::npos) {   // it used to be a list, with Win+Tab in it
            bool tab = false; std::vector<std::string> v; const std::string list = have["hotkey"]; for (size_t i = 0; i <= list.size();) { size_t e = list.find(',', i); if (e == std::string::npos) e = list.size(); const std::string t = Trim(list.substr(i, e - i)); i = e + 1; if (t == "Win+Tab") tab = true; else if (!t.empty()) v.push_back(t); }
            if (!have.count("take_win_tab")) have["take_win_tab"] = tab ? "1" : "0"; have["hotkey"] = v.empty() ? "" : v[0]; have["hotkey_spare"] = v.size() > 1 ? v[1] : "";
        } else if (have["hotkey"].empty() && !Has(old, "hotkey")) have.erase("hotkey");
        bool bom, crlf; auto v = Lines(fresh, &bom, &crlf); const auto ship = v; for (auto& h : have) if (Find(ship, h.first, x) && x != h.second) Put(v, ship, h.first, h.second);
        // Up to 0.3.0 the keys that choose were W, S, A and D, and the desktops Q and E. They are the arrows now, with Ctrl for the desktops,
        // so that every letter is free for the find field: a file that still has all six as they were gets the new ones.
        const char* was[6][2] = {{"key_up", "W"}, {"key_down", "S"}, {"key_left", "A"}, {"key_right", "D"}, {"key_desk_left", "Q"}, {"key_desk_right", "E"}};
        bool untouched = true; for (auto& w : was) if (have[w[0]] != w[1]) untouched = false;
        if (untouched) for (auto& w : was) { std::string d; if (Find(ship, w[0], d)) Put(v, ship, w[0], d); }
        // Left and right used to change the desktop in the tilt layout, before there were keys for that alone. Where they were set to what are
        // now those, the desktops keep the keys, and left and right get their usual ones, unless something else has them.
        const char* view[] = {"key_up", "key_down", "key_left", "key_right", "key_choose", "key_leave", "key_desk_left", "key_desk_right"}; auto now = [&](const std::string& n) { std::string s; Find(v, n, s); return s; };
        for (const char* side : {"key_left", "key_right"}) if (const std::string s = now(side); !s.empty() && (s == now("key_desk_left") || s == now("key_desk_right"))) { std::string d; Find(ship, side, d); for (const char* o : view) if (o != std::string(side) && now(o) == d) d = ""; Put(v, ship, side, d); }
        std::string t = bom ? "\xEF\xBB\xBF" : ""; for (size_t i = 0; i < v.size(); ++i) { t += v[i]; if (i + 1 < v.size()) t += crlf ? "\r\n" : "\n"; } return t;
    }
    static bool Has(const std::string& text, const std::string& key) { std::string v; return Find(Lines(text), key, v); }
    // All or nothing: written beside the file, then put in its place.
    bool Save() {
        if (pending.empty()) return true; Load(); const auto ship = Lines(shipped); for (auto& p : pending) Put(lines, ship, p.first, p.second);
        std::string t = bom ? "\xEF\xBB\xBF" : ""; for (size_t i = 0; i < lines.size(); ++i) { t += lines[i]; if (i + 1 < lines.size()) t += crlf ? "\r\n" : "\n"; }
        const std::wstring tmp = path + L".new"; HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0; bool ok = WriteFile(f, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size() && FlushFileBuffers(f); CloseHandle(f);
        for (int i = 0; ok && !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING); ++i) { if (i == 40) { ok = false; break; } Sleep(25); }   // the program may be reading it
        if (!ok) { DeleteFileW(tmp.c_str()); return false; } pending.clear(); Load(); return true;
    }
};
