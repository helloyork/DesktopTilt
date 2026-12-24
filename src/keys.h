// How keys are written in the settings file: "Ctrl+Alt+F9". Shared by the program and its settings window.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
static const std::pair<const char*, UINT> kNames[] = {{"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"ENTER", VK_RETURN}, {"ESC", VK_ESCAPE}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"BACKSPACE", VK_BACK}};
struct Key { UINT mod = 0, vk = 0; };
// A modifier pressed and let go of by itself. Only the layout key can be one.
static UINT LoneMod(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s == "SHIFT" ? VK_SHIFT : s == "CTRL" ? VK_CONTROL : 0; }
static bool ParseKey(std::string s, UINT& mod, UINT& key) {
    mod = 0; key = 0; for (auto& c : s) c = (char)toupper((unsigned char)c); size_t i = 0;
    while (i <= s.size()) { size_t e = s.find('+', i); if (e == std::string::npos) e = s.size(); std::string t = s.substr(i, e - i); t.erase(0, t.find_first_not_of(' ')); while (!t.empty() && t.back() == ' ') t.pop_back(); i = e + 1;
        if (t == "CTRL") mod |= MOD_CONTROL; else if (t == "ALT") mod |= MOD_ALT; else if (t == "SHIFT") mod |= MOD_SHIFT; else if (t == "WIN") mod |= MOD_WIN; else if (t == "TAB") key = VK_TAB; else if (t == "SPACE") key = VK_SPACE; else if (t == "`") key = VK_OEM_3; else if (auto n = std::find_if(std::begin(kNames), std::end(kNames), [&](auto& p) { return t == p.first; }); n != std::end(kNames)) key = n->second;
        else if (t.size() == 1 && isalnum((unsigned char)t[0])) key = t[0]; else if (t[0] == 'F' && atoi(t.c_str() + 1) >= 1 && atoi(t.c_str() + 1) <= 24) key = VK_F1 + atoi(t.c_str() + 1) - 1; else return false; }
    return key != 0;
}
// The other way round; empty: a key that has no name here and cannot be used.
static std::string KeyText(UINT mod, UINT vk) {
    std::string k; if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) k = (char)vk; else if (vk >= VK_F1 && vk <= VK_F24) k = "F" + std::to_string(vk - VK_F1 + 1); else if (vk == VK_TAB) k = "Tab"; else if (vk == VK_SPACE) k = "Space"; else if (vk == VK_OEM_3) k = "`";
    else for (auto& n : kNames) if (n.second == vk) { k = n.first; for (size_t i = 1; i < k.size(); ++i) k[i] = (char)tolower(k[i]); if (k == "Pageup") k = "PageUp"; if (k == "Pagedown") k = "PageDown"; }
    if (k.empty()) return k; return std::string(mod & MOD_WIN ? "Win+" : "") + (mod & MOD_CONTROL ? "Ctrl+" : "") + (mod & MOD_ALT ? "Alt+" : "") + (mod & MOD_SHIFT ? "Shift+" : "") + k;
}
