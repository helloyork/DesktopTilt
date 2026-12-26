// Platform-independent parser and merge rules shared by both Windows interfaces and portable regression tests.
#pragma once
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct IniText {
    static std::string_view TrimView(std::string_view s) {
        const size_t a = s.find_first_not_of(" \t\r\n");
        return a == std::string_view::npos ? std::string_view{} : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    }
    static bool SplitView(std::string_view l, std::string_view& key, std::string_view& val, size_t* at = nullptr, size_t* end = nullptr) {
        size_t c = l.find_first_of("#;"); if (c == std::string_view::npos) c = l.size();
        const size_t e = l.find('='); if (e == std::string_view::npos || e >= c) return false;
        key = TrimView(l.substr(0, e)); val = TrimView(l.substr(e + 1, c - e - 1));
        if (at) *at = e + 1;
        if (end) *end = c;
        return !key.empty();
    }
    static bool Split(const std::string& l, std::string& key, std::string& val, size_t* at = nullptr, size_t* end = nullptr) {
        std::string_view k, x;
        // Preserve the original outputs when there is an equals sign but the key is empty.
        size_t a = 0, e = 0; const bool ok = SplitView(l, k, x, &a, &e);
        if (a) { key = k; val = x; if (at) *at = a; if (end) *end = e; }
        return ok;
    }
    template<class Visit>
    static void EachLine(std::string_view t, Visit visit, bool* bom = nullptr, bool* crlf = nullptr) {
        const bool b = t.starts_with("\xEF\xBB\xBF"); if (b) t.remove_prefix(3);
        if (bom) *bom = b;
        if (crlf) *crlf = t.find("\r\n") != std::string_view::npos;
        for (;;) {
            const size_t e = t.find('\n'); auto line = t.substr(0, e);
            if (line.ends_with('\r')) line.remove_suffix(1);
            visit(line);
            if (e == std::string_view::npos) break;
            t.remove_prefix(e + 1);
        }
    }
    static std::vector<std::string> Lines(std::string_view t, bool* bom = nullptr, bool* crlf = nullptr) {
        std::vector<std::string> v; EachLine(t, [&](std::string_view l) { v.emplace_back(l); }, bom, crlf); return v;
    }
    static bool Find(const std::vector<std::string>& v, const std::string& key, std::string& val) {
        bool found = false; std::string_view k, x;
        for (const auto& l : v) if (SplitView(l, k, x) && k == key) { val = x; found = true; }
        return found;   // the last one counts
    }
    static void Put(std::vector<std::string>& v, const std::vector<std::string>& ship, const std::string& key, const std::string& val) {
        std::string_view k, x; size_t a = 0, e = 0; int at = -1; for (size_t i = 0; i < v.size(); ++i) if (SplitView(v[i], k, x) && k == key) at = (int)i;
        std::string l = key + " = "; if (at >= 0) l = v[at]; else for (auto& s : ship) if (SplitView(s, k, x) && k == key) l = s;
        if (!SplitView(l, k, x, &a, &e)) a = e = l.size();
        const std::string tail = l.substr(e); std::string head = l.substr(0, a) + (val.empty() ? "" : " " + val);
        if (!tail.empty()) head.append(head.size() + 1 < e ? e - head.size() : 1, ' ');      // the comment stays where it was
        l = head + tail; if (at >= 0) v[at] = l; else { while (!v.empty() && v.back().empty()) v.pop_back(); v.push_back(l); v.push_back(""); }
    }
    struct LegacyKeys { bool list = false, tab = false; std::string first, second; };
    static LegacyKeys ParseLegacyKeys(std::string_view text) {
        LegacyKeys keys; if (!(keys.list = text.find(',') != std::string_view::npos)) return keys;
        for (;;) {
            const size_t end = text.find(','); const auto token = TrimView(text.substr(0, end));
            if (token == "Win+Tab") keys.tab = true; else if (!token.empty()) {
                if (keys.first.empty()) keys.first = token; else if (keys.second.empty()) keys.second = token;
            }
            if (end == std::string_view::npos) return keys;
            text.remove_prefix(end + 1);
        }
    }
    static std::string Join(const std::vector<std::string>& lines, bool bom, bool crlf) {
        std::string t = bom ? "\xEF\xBB\xBF" : "";
        for (size_t i = 0; i < lines.size(); ++i) { t += lines[i]; if (i + 1 < lines.size()) t += crlf ? "\r\n" : "\n"; }
        return t;
    }
    // An update: the new file, with its comments and entries, and the values the old one had for them; entries that are gone, are gone. The only
    // place where the rules for older files are written down; test\setup.ps1 has the cases.
    static std::string Merge(const std::string& old, const std::string& fresh) {
        bool bom, crlf; auto v = Lines(fresh, &bom, &crlf); const auto ship = v;
        std::map<std::string, std::string, std::less<>> shipped, have;
        std::string_view k, x;
        for (const auto& l : ship) if (SplitView(l, k, x)) shipped[std::string(k)] = x;
        // Only values in the new schema or needed for migration can influence the
        // result. Do not allocate a map entry or rescan the template for every
        // obsolete key in a large configuration.
        EachLine(old, [&](std::string_view l) {
            if (SplitView(l, k, x) && (shipped.count(k) || k == "hotkey" || k == "take_win_tab"))
                have[std::string(k)] = x;
        });
        if (auto hot = have.find("hotkey"); hot != have.end()) if (auto keys = ParseLegacyKeys(hot->second); keys.list) {
            if (!have.count("take_win_tab")) have["take_win_tab"] = keys.tab ? "1" : "0";
            have["hotkey"] = std::move(keys.first); have["hotkey_spare"] = std::move(keys.second);
        }
        for (const auto& h : have) if (auto it = shipped.find(h.first); it != shipped.end() && it->second != h.second) Put(v, ship, h.first, h.second);
        // Left and right used to change the desktop in the tilt layout, before there were keys for that alone. Where they were set to what are
        // now those, the desktops keep the keys, and left and right get their usual ones, unless something else has them.
        const char* view[] = {"key_up", "key_down", "key_left", "key_right", "key_choose", "key_leave", "key_desk_left", "key_desk_right"}; auto now = [&](const std::string& n) { std::string s; Find(v, n, s); return s; };
        for (const char* side : {"key_left", "key_right"}) if (const std::string s = now(side); !s.empty() && (s == now("key_desk_left") || s == now("key_desk_right"))) { std::string d; Find(ship, side, d); for (const char* o : view) if (o != std::string(side) && now(o) == d) d = ""; Put(v, ship, side, d); }
        return Join(v, bom, crlf);
    }
};
