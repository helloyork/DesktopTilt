// Chinese or English. A text is written as a pair, side by side, so that neither can be forgotten.
// "auto" follows the language Windows is displayed in: Chinese for any kind of Chinese, else English.
#pragma once
#include <windows.h>
#include <atomic>
#include <string>
inline std::atomic<bool> g_zh{false};
#define TR(zh, en) (g_zh ? zh : en)
struct Txt { const wchar_t *zh, *en; const wchar_t* get() const { return g_zh ? zh : en; } bool empty() const { return !*zh; } };
inline bool ZhName(const wchar_t* locale) { return !_wcsnicmp(locale, L"zh", 2) && (!locale[2] || locale[2] == L'-'); }
inline bool SystemZh() { wchar_t n[LOCALE_NAME_MAX_LENGTH] = L""; LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), n, LOCALE_NAME_MAX_LENGTH, 0); return ZhName(n); }
inline bool ZhFor(const std::string& setting) { return setting == "zh" || (setting != "en" && SystemZh()); }
