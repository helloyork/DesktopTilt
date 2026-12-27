// The search: which windows have what was typed in their title. Plain string work, done once per card for
// the title and once per keystroke for the whole list, so it costs nothing worth measuring.
#pragma once
#include <algorithm>
#include <string>
#include <windows.h>

// The pinyin initial of a Chinese character, from where it lies in GB2312's first level, the 3755 that
// are used most. 0: not one of them, or this Windows has no GB2312 to ask about it.
static wchar_t PinyinInitial(wchar_t ch) {
    if (ch < 0x4E00 || ch > 0x9FFF) return 0;
    char g[2]; if (WideCharToMultiByte(936, 0, &ch, 1, g, 2, nullptr, nullptr) != 2) return 0;
    const int code = ((unsigned char)g[0] << 8) | (unsigned char)g[1];
    if (code < 0xB0A1 || code > 0xD7F9) return 0;   // what comes after it is the second level: rare characters
    static const int kAt[] = {0xB0A1, 0xB0C5, 0xB2C1, 0xB4EE, 0xB6EA, 0xB7A2, 0xB8C1, 0xB9FE, 0xBBF7, 0xBFA6, 0xC0AC, 0xC2E8, 0xC4C3, 0xC5B6, 0xC5BE, 0xC6DA, 0xC8BB, 0xC8F6, 0xCBFA, 0xCDDA, 0xCEF4, 0xD1B9, 0xD4D1};   // where each letter starts: 啊 芭 擦 搭 …
    static const char kLetter[] = "abcdefghjklmnopqrstwxyz";   // no i, u or v: no syllable starts with them
    int i = 22; while (i > 0 && code < kAt[i]) --i; return (wchar_t)kLetter[i];
}

static void Lower(std::wstring& s) { if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size()); }   // letters of every language

// What is compared: the name in lower case, and its initials, the first letter of every word and the
// pinyin initial of every Chinese character. "Visual Studio Code" leaves "vsc", "微信 WeChat" leaves "wxw":
// what fits on a keyboard can reach a name that cannot be typed.
static void FindKeys(const std::wstring& title, std::wstring& low, std::wstring& ini) {
    low = title; Lower(low); ini.clear(); ini.reserve(title.size() + 8); bool word = true;
    for (const wchar_t c : low) {
        if (const wchar_t p = PinyinInitial(c)) { ini.push_back(p); word = false; }
        else if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || (c > 127 && c < 0x2E80 && IsCharAlphaW(c))) { if (word) ini.push_back(c); word = false; }
        else word = true;
    }
}

static bool InOrder(const std::wstring& s, const std::wstring& q) {   // the letters of q come in s, in order
    size_t i = 0; for (const wchar_t c : s) if (i < q.size() && c == q[i]) ++i; return i == q.size();
}

// 0: this window is not kept. Higher is better: the name starts with what was typed, then a word of it,
// then it is in it anywhere, then the initials start with it, then its letters come in order, then the
// name's do. Two that score the same are told apart by which was used last, where they are chosen.
static int FindScore(const std::wstring& low, const std::wstring& ini, const std::wstring& q) {
    if (q.empty()) return 0;
    if (const size_t at = low.find(q); at != std::wstring::npos) {
        const wchar_t before = at ? low[at - 1] : L' '; const bool word = !((before >= L'a' && before <= L'z') || (before >= L'0' && before <= L'9'));
        return (at ? word ? 800 : 600 : 1000) - (int)std::min<size_t>(at, size_t(150));
    }
    if (ini.size() >= q.size() && ini.compare(0, q.size(), q) == 0) return 500 - (int)std::min<size_t>(ini.size() - q.size(), size_t(100));
    if (InOrder(ini, q)) return 400;
    if (InOrder(low, q)) return 300;
    return 0;
}
