// Checks src\find.h by itself: which titles have what was typed, and which of them comes first. Shows nothing.
#include <algorithm>
#include <string>
#include <windows.h>
#include "../src/find.h"
#include <cstdio>
#pragma comment(lib, "user32.lib")
static int Score(const wchar_t* title, const wchar_t* typed) { std::wstring low, ini, q = typed; FindKeys(title, low, ini); Lower(q); return FindScore(low, ini, q); }
int main() {
    int bad = 0; auto check = [&](const char* n, bool ok) { printf("%s: %s\n", ok ? "ok  " : "FAIL", n); bad += !ok; };
    check("the start of the title", Score(L"Budget Review", L"bud") > 0); check("large and small letters", Score(L"Budget Review", L"BUD") == Score(L"BUDGET Review", L"bud")); check("a space in it", Score(L"Quick Excel notes", L"quick ex") > 0); check("digits", Score(L"alpha 2024", L"2024") > 0);
    check("nothing of the kind", !Score(L"Budget Review", L"zzz")); check("the letters in another order", !Score(L"Budget", L"tegdub"));
    check("first letters of words", Score(L"Visual Studio Code", L"vsc") > 0); check("first letters of Chinese names", Score(L"\u5B63\u5EA6\u62A5\u8868.txt - Notepad", L"jdbb") > 0 && Score(L"\u5FAE\u4FE1", L"wx") > 0); check("Chinese itself", Score(L"\u5B63\u5EA6\u62A5\u8868", L"\u62A5\u8868") > 0);
    check("letters with accents, large ones too", Score(L"\u00DCbersicht", L"\u00FCb") > 0 && Score(L"\u041E\u0442\u0447\u0451\u0442", L"\u043E\u0442\u0447") > 0);
    check("the start before a word before the middle", Score(L"excel", L"ex") > Score(L"my excel", L"ex") && Score(L"my excel", L"ex") > Score(L"annex b", L"ex")); check("a word before first letters before scattered ones", Score(L"x vsc", L"vsc") > Score(L"Visual Studio Code", L"vsc") && Score(L"Visual Studio Code", L"vsc") > Score(L"vast cos", L"vsc"));
    printf("%d failed\n", bad); return bad != 0;
}
