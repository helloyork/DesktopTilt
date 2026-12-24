// DesktopTilt's settings window, made with micula. It edits DesktopTilt.ini and nothing else; the
// program notices that the file has changed. Every change saves itself: no OK, no Apply.
// One line of description per setting at most.
#include <micula/micula.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include "inifile.h"
#include "keys.h"
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using namespace micula;

static const wchar_t *kClass = L"DesktopTilt.settings";
static constexpr UINT WM_APP_CMD = WM_APP + 3, WM_APP_RAISE = WM_APP + 20, WM_APP_KEY = WM_APP + 21;   // the first is the program's
static constexpr int CMD_TOGGLE = 1;
static IniFile g_ini;

static std::wstring W(const std::string &s) { std::wstring o((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &o[0], (int)o.size()); return o; }
static std::string U(const std::wstring &s) { std::string o((size_t)WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &o[0], (int)o.size(), nullptr, nullptr); return o; }
static std::wstring Dir() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); std::wstring s = p; return s.substr(0, s.find_last_of(L'\\') + 1); }
static HWND Program() { return FindWindowW(L"DesktopTilt.overlay", nullptr); }

// ---------------------------------------------------------------- a row of a page

// micula's card, which can also say in red why something was refused, in place of its second line, and
// which greys out with its control.
struct Row : Card {
    using Card::Card;
    std::wstring note; Timer noteOff;
    void Say(std::wstring s) { note = std::move(s); if (surface()) noteOff.Start(surface(), 6000, [this] { noteOff.Stop(); note.clear(); InvalidateLayout(); Invalidate(); }); InvalidateLayout(); Invalidate(); }
    void Quiet() { if (note.empty()) return; noteOff.Stop(); note.clear(); InvalidateLayout(); Invalidate(); }
    void Paint(const Painter &p) override {
        const Palette &c = *p.pal; const Spec &sp = layout->spec; const std::wstring was = detail; if (!note.empty()) detail = note;
        p.FillRound(rect, metric::kRadiusControl, c.cardBg); p.StrokeRound(rect, metric::kRadiusControl, c.cardStroke);
        const D2D1_COLOR_F ink = enabled ? c.textPrimary : c.textDisabled, dim = enabled ? c.textSecondary : c.textDisabled;
        if (!icon.empty()) p.Text(icon, { rect.left + sp.cardPad, rect.top, rect.left + sp.cardPad + 20, rect.bottom }, p.font->icon, ink);
        const Text t = Wording(*p.font, sp); if (t.hasValue) p.Text(t.said, t.value, p.font->body, dim); p.Text(text, t.title, p.font->body, ink);
        if (t.hasUnder) p.Text(detail, t.under, p.font->caption, note.empty() ? dim : c.bad);
        detail = was;
    }
    void Enable(bool on) { enabled = on; for (auto &k : children) k->enabled = on; }
};

// ---------------------------------------------------------------- a key

// Shows a key; a click waits for a new one. While it waits, a keyboard hook takes everything typed, or
// Win+Tab and the like would do what they do now instead of being recorded.
struct KeyBox;
static struct Capture { KeyBox *box = nullptr; HHOOK hook = nullptr; UINT mod = 0; std::set<DWORD> down; bool done = false; int presses = 0; HWND wnd = nullptr; } g_cap;
struct KeyBox : Button {
    std::string value; std::function<void(Key)> onKey;
    KeyBox(std::string v, std::function<void(Key)> f) : Button(L"", ButtonStyle::Standard, nullptr), value(std::move(v)), onKey(std::move(f)) { onClick = [this] { if (g_cap.box == this) Stop(); else Begin(); }; }
    ~KeyBox() override { if (g_cap.box == this) Stop(); }
    static std::wstring Nice(const std::string &s) {
        std::wstring o; size_t i = 0; while (i < s.size()) { size_t e = s.find('+', i); if (e == std::string::npos) e = s.size(); std::string k = s.substr(i, e - i); i = e + 1; std::wstring n = k == "Space" ? L"空格" : k == "Up" ? L"↑" : k == "Down" ? L"↓" : k == "Left" ? L"←" : k == "Right" ? L"→" : W(k); o += (o.empty() ? L"" : L" + ") + n; } return o;
    }
    static std::wstring Mods(UINT m) { std::wstring o; if (m & MOD_WIN) o += L"Win + "; if (m & MOD_CONTROL) o += L"Ctrl + "; if (m & MOD_ALT) o += L"Alt + "; if (m & MOD_SHIFT) o += L"Shift + "; return o; }
    micula::Want Measure(const Room &room) const override { return micula::Want(Axis::Fixed(196.0f), Axis::Fixed(room.spec->controlH)); }
    const wchar_t *AccessibleName() const override { return nullptr; }
    bool AccessibleValue(std::wstring &out) const override { out = g_cap.box == this ? L"等待按键" : value.empty() ? L"不用" : Nice(value); return true; }
    void OnBlur() override { if (g_cap.box == this) Stop(); }
    void Paint(const Painter &p) override {
        const bool on = g_cap.box == this; label = on ? (g_cap.mod ? Mods(g_cap.mod) + L"…" : std::wstring(L"按下新的键，Esc 取消")) : value.empty() ? L"不用" : Nice(value);
        Button::Paint(p); if (on) p.StrokeRound(rect, metric::kRadiusControl, p.pal->accent, 2.0f);
    }
    static UINT ModOf(DWORD vk) { switch (vk) { case VK_LCONTROL: case VK_RCONTROL: case VK_CONTROL: return MOD_CONTROL; case VK_LMENU: case VK_RMENU: case VK_MENU: return MOD_ALT; case VK_LSHIFT: case VK_RSHIFT: case VK_SHIFT: return MOD_SHIFT; case VK_LWIN: case VK_RWIN: return MOD_WIN; } return 0; }
    static LRESULT CALLBACK Hook(int code, WPARAM w, LPARAM l) {
        const auto *k = (const KBDLLHOOKSTRUCT *)l; if (code != HC_ACTION || k->vkCode == 0xE8) return CallNextHookEx(nullptr, code, w, l);
        if (w == WM_KEYUP || w == WM_SYSKEYUP) {
            if (!g_cap.down.erase(k->vkCode)) return CallNextHookEx(nullptr, code, w, l);   // went down before this began
            g_cap.mod = 0; for (DWORD d : g_cap.down) g_cap.mod |= ModOf(d); if (g_cap.box) { g_cap.box->Invalidate(); if (g_cap.down.empty() && g_cap.presses == 1 && !g_cap.done) { g_cap.done = true; const UINT m = ModOf(k->vkCode); PostMessageW(g_cap.wnd, WM_APP_KEY, MAKEWPARAM(m == MOD_SHIFT ? VK_SHIFT : m == MOD_CONTROL ? VK_CONTROL : m == MOD_ALT ? VK_MENU : VK_LWIN, 0), 0); } if (g_cap.down.empty()) g_cap.presses = 0; } else if (g_cap.down.empty()) PostMessageW(g_cap.wnd, WM_APP_KEY, 0, 1); return 1;
        }
        if (!g_cap.box) { if (g_cap.down.count(k->vkCode)) return 1; return CallNextHookEx(nullptr, code, w, l); }
        const bool first = g_cap.down.insert(k->vkCode).second; if (first) ++g_cap.presses; if (const UINT m = ModOf(k->vkCode)) { g_cap.mod |= m; g_cap.box->Invalidate(); return 1; }
        if (first && !g_cap.done) { g_cap.done = true; PostMessageW(g_cap.wnd, WM_APP_KEY, MAKEWPARAM(k->vkCode, g_cap.mod), 0); } return 1;
    }
    void Begin() {
        if (g_cap.box) g_cap.box->Stop(); Unhook(); Surface *s = surface(); if (!s) return; g_cap.wnd = s->hwnd; g_cap.mod = 0; g_cap.done = false; g_cap.presses = 0; g_cap.down.clear();
        g_cap.hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, GetModuleHandleW(nullptr), 0); if (g_cap.hook) g_cap.box = this; Invalidate();
    }
    // The hook stays until the keys are up again: letting go of Win alone would open Start.
    void Stop() { g_cap.box = nullptr; if (g_cap.down.empty()) Unhook(); Invalidate(); }
    static void Unhook() { if (g_cap.hook) UnhookWindowsHookEx(g_cap.hook); g_cap.hook = nullptr; g_cap.down.clear(); }
    static void OnMessage(WPARAM w, LPARAM l) {
        if (l) { if (!g_cap.box) Unhook(); return; } KeyBox *b = g_cap.box; if (!b) return; const Key k{ HIWORD(w), LOWORD(w) }; b->Stop(); if (k.vk == VK_ESCAPE && !k.mod) return; b->onKey(k);
    }
};

// ---------------------------------------------------------------- what can be set

enum class Role { Global, View, Hold };   // works anywhere; only while stepped back; while Win is kept down
struct KeyItem { const char *key; const wchar_t *title, *detail; Role role; };
static const KeyItem kKeys[] = {
    { "hotkey", L"后退 / 返回", L"什么时候都能按", Role::Global },
    { "hotkey_spare", L"备用键", L"上面那个被别的程序占用时改用它", Role::Global },
    { "key_up", L"选上一张卡片", L"", Role::View }, { "key_down", L"选下一张卡片", L"", Role::View }, { "key_choose", L"切到选中的窗口", L"", Role::View }, { "key_leave", L"切换并离开", L"切到选中的窗口；没有选中的就返回桌面", Role::View },
    { "key_left", L"左边的桌面", L"", Role::View }, { "key_right", L"右边的桌面", L"", Role::View }, { "layout_key", L"切换小组件布局", L"可以是单独按一下的 Shift 或 Ctrl", Role::View },
    { "hold_next", L"选下一张", L"", Role::Hold }, { "hold_prev", L"选上一张", L"", Role::Hold },
    { "record_key", L"开始 / 停止录制", L"什么时候都能按", Role::Global },
};
enum class Show { Percent, Ms, Px, Degree, Number, Bounce, Fps, Mbps, Rate };
struct NumItem { const char *key; const wchar_t *title, *detail; float lo, hi, step; Show show; };
static const NumItem kNums[] = {
    { "a_scale", L"大小", L"", .3f, 1, .01f, Show::Percent }, { "a_x", L"左右位置", L"大画面的中心，0% 是屏幕最左", 0, 1, .005f, Show::Percent }, { "a_y", L"上下位置", L"0% 是屏幕最上", 0, 1, .005f, Show::Percent }, { "a_tilt", L"倾斜", L"", -45, 45, 1, Show::Degree },
    { "b_scale", L"大小", L"", .3f, 1, .01f, Show::Percent }, { "b_x", L"左右位置", L"", 0, 1, .005f, Show::Percent }, { "b_y", L"上下位置", L"", 0, 1, .005f, Show::Percent }, { "b_tilt", L"倾斜", L"", -45, 45, 1, Show::Degree },
    { "column_x", L"左右位置", L"", 0, 1.2f, .001f, Show::Percent }, { "column_width", L"宽度", L"", 200, 800, 10, Show::Px }, { "column_height", L"最大高度", L"超出时用滚轮翻", 400, 1440, 20, Show::Px }, { "column_gap", L"卡片间距", L"", 0, 80, 1, Show::Px }, { "column_tilt", L"倾斜", L"", -45, 45, 1, Show::Degree },
    { "pin_x", L"左右位置", L"", 0, 1.2f, .001f, Show::Percent }, { "pin_width", L"宽度", L"", 80, 400, 5, Show::Px },
    { "row_y", L"上下位置", L"", 0, 1.2f, .005f, Show::Percent }, { "row_tile_width", L"缩略图宽度", L"桌面多时会自动缩小", 80, 500, 4, Show::Px }, { "row_gap", L"间距", L"", 0, 120, 2, Show::Px }, { "row_tilt", L"倾斜", L"", -45, 45, 1, Show::Degree },
    { "eye_distance", L"透视", L"越小越夸张", .4f, 4, .05f, Show::Number }, { "corner_radius", L"圆角", L"", 0, 60, 1, Show::Px }, { "shadow", L"阴影", L"", 0, 1, .02f, Show::Percent }, { "backdrop", L"背景亮度", L"背景是模糊的桌面", 0, 1, .02f, Show::Percent }, { "card_opacity", L"卡片不透明度", L"", .1f, 1, .02f, Show::Percent },
    { "enter_ms", L"后退", L"越短越快", 60, 1500, 20, Show::Ms }, { "exit_ms", L"返回", L"", 60, 1500, 20, Show::Ms }, { "damping", L"后退时的回弹", L"", .4f, 1, .02f, Show::Bounce },
    { "card_ms", L"单张卡片进场", L"", 60, 1500, 20, Show::Ms }, { "stagger_ms", L"相邻卡片错开", L"", 0, 200, 2, Show::Ms }, { "card_slide", L"滑入的距离", L"从右边多远滑进来", 0, 1000, 10, Show::Px },
    { "desk_ms", L"切换桌面", L"", 60, 1500, 20, Show::Ms }, { "layout_ms", L"切换布局", L"", 60, 1500, 20, Show::Ms },
    { "record_mbps", L"画质", L"越高越清楚，文件也越大", 5, 150, 5, Show::Mbps },
    { "idle_max_fps", L"停住时的最高帧率", L"桌面内容在变时才画", 10, 240, 5, Show::Fps }, { "card_update_ms", L"卡片画面的更新间隔", L"越短越流畅，也越占显卡", 0, 500, 1, Show::Ms }, { "hdr_card_gain", L"HDR 卡片亮度", L"只在开着 HDR 时有用", .3f, 3, .05f, Show::Rate },
};
struct SwitchItem { const char *key; const wchar_t *title, *detail; };
static const SwitchItem kSwitches[] = {
    { "take_win_tab", L"用 Win+Tab 打开", L"关掉后 Win+Tab 还给系统的任务视图" }, { "live", L"实时画面", L"关掉后只用按键那一刻的定格画面" },
    { "own_pointer", L"自己画鼠标", L"预览里多出一个鼠标时需要它" }, { "block_injected", L"阻止别的软件注入", L"挡住 NVIDIA 角落提示之类；改动后程序会自己重新启动" },
};
static const char *kOther[] = { "record_fps", "record_folder", "block_fullscreen" };

static std::string NumText(float v, float step) {   // as short as the step allows: 0.66, 0.435, 520
    char b[32]; const int d = step >= 1 ? 0 : step >= .05f ? 2 : 3; sprintf_s(b, "%.*f", d, v); std::string s = b; if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); } return s == "-0" ? "0" : s;
}
static std::wstring Said(const NumItem &n, float v) {
    wchar_t b[32]; switch (n.show) {
    case Show::Percent: { const float p = v * 100; swprintf_s(b, std::fabs(p - std::round(p)) < .02f ? L"%.0f%%" : L"%.1f%%", p); break; }
    case Show::Bounce: if (v > .995f) return L"无"; swprintf_s(b, L"%.0f%%", (1 - v) * 100); break;
    case Show::Ms: swprintf_s(b, L"%.0f 毫秒", v); break; case Show::Px: swprintf_s(b, L"%.0f 像素", v); break; case Show::Degree: swprintf_s(b, L"%.0f°", v); break;
    case Show::Fps: swprintf_s(b, L"每秒 %.0f 帧", v); break; case Show::Mbps: swprintf_s(b, L"%.0f Mbps", v); break; case Show::Rate: swprintf_s(b, L"%.2f 倍", v); break; default: swprintf_s(b, L"%.2f", v); } return b;
}

// Why a key cannot be used here; empty when it can. `fits` is it as it goes into the file.
static std::set<std::string> g_ours;   // keys the program has or had a moment ago: taken, but by us
static std::wstring Refuse(const KeyItem &it, Key k, HWND wnd, std::string &fits) {
    if (it.role == Role::Hold) k.mod &= ~(UINT)MOD_WIN;   // it is down already
    if (!k.mod && (k.vk == VK_SHIFT || k.vk == VK_CONTROL || k.vk == VK_MENU || k.vk == VK_LWIN)) { fits = k.vk == VK_SHIFT ? "Shift" : "Ctrl"; return strcmp(it.key, "layout_key") ? L"还要再加一个键" : LoneMod(fits) == k.vk ? L"" : L"单独一个键只能用 Shift 或 Ctrl"; }
    fits = KeyText(k.mod, k.vk); if (k.vk == VK_ESCAPE) return L"Esc 固定用来返回"; if (fits.empty()) return L"不支持这个键";
    if (it.role == Role::Hold && (k.mod & ~(UINT)MOD_SHIFT)) return L"只能是一个键，或者 Shift 加一个键";
    if (it.role == Role::Global && !(k.mod & ~(UINT)MOD_SHIFT) && !(k.vk >= VK_F1 && k.vk <= VK_F24)) return L"要带上 Ctrl、Alt 或 Win，否则打字时会误触";
    if (it.role != Role::Hold && k.mod == MOD_WIN && k.vk == VK_TAB) return L"Win+Tab 用上面的开关";
    for (auto &o : kKeys) { if (&o == &it || (o.role == Role::Hold) != (it.role == Role::Hold)) continue; UINT m, v; if (ParseKey(g_ini.Get(o.key), m, v) && m == k.mod && v == k.vk) return std::wstring(L"已经用在“") + o.title + L"”上了"; }
    if (it.role == Role::Global && !g_ours.count(fits)) { if (!RegisterHotKey(wnd, 99, k.mod | MOD_NOREPEAT, k.vk) || (k.mod == (MOD_CONTROL | MOD_ALT) && k.vk == 'J')) { UnregisterHotKey(wnd, 99); return KeyBox::Nice(fits) + L" 已经被系统或别的程序占用"; } UnregisterHotKey(wnd, 99); }
    return L"";
}
static bool CanOpen(bool tab, const std::string &a, const std::string &b) { return tab || !a.empty() || !b.empty(); }

// ---------------------------------------------------------------- the line that says a change was saved

struct Toast : Widget {
    std::wstring text; ULONGLONG at = 0; bool bad = false; Timer wake; static constexpr float kIn = 150, kHold = 1800, kOut = 2100;
    void Say(std::wstring s, bool wrong = false) { text = std::move(s); bad = wrong; at = GetTickCount64(); if (Surface *f = surface()) { wake.Start(f, (UINT)Hold(), [this] { wake.Stop(); StartAnimation(surface()); Invalidate(); }); StartAnimation(f); } Invalidate(); }
    float Hold() const { return bad ? 8000.0f : kHold; }
    float Age() const { return (float)(GetTickCount64() - at); }
    float Alpha() const { if (text.empty()) return 0; const float a = Age(), h = Hold(); return std::clamp(a < h ? a / kIn : 1 - (a - h) / (kOut - kHold), 0.0f, 1.0f); }
    bool Animating() const override { const float a = Age(); return !text.empty() && (a < kIn + 50 || (a >= Hold() && a < Hold() + kOut - kHold + 50)); }
    bool Covers(float, float) const override { return false; }
    void Paint(const Painter &p) override {
        const float a = Alpha(); if (a <= 0) return; const Palette &c = *p.pal; const D2D1_COLOR_F ink = bad ? c.bad : c.ok; const float w = (std::min)(Width(rect), p.MeasureWidth(text, p.font->body) + 56); const D2D1_RECT_F b = { rect.right - w, rect.top, rect.right, rect.bottom };
        p.Shadow(b, metric::kRadiusCard, a, 10.0f, 2.0f, 8, 0.08f); p.FillRound(b, metric::kRadiusCard, Fade(c.flyoutBg, a)); p.StrokeRound(b, metric::kRadiusCard, Fade(c.flyoutStroke, a));
        p.Text(bad ? glyph::kWarning : glyph::kCheck, { b.left + 14, b.top, b.left + 34, b.bottom }, p.font->icon, Fade(ink, a)); p.Text(text, { b.left + 40, b.top, b.right - 12, b.bottom }, p.font->body, Fade(c.textPrimary, a));
    }
};
struct RootLayout : Layout {   // the pages, and the line over their lower right corner
    Want Measure(const Room &) const override { return Want(Axis::Fill(), Axis::Fill()); }
    void Arrange(const Room &, const D2D1_RECT_F &b) override { int i = 0; for (auto &c : host_->children) { if (c->AsLayer()) continue; c->rect = i++ == 0 ? b : D2D1_RECT_F{ b.left + 200, b.bottom - 56, b.right - 24, b.bottom - 16 }; } }
};

// ---------------------------------------------------------------- the window

struct Settings : Window {
    NavigationView *nav = nullptr; Toast *toast = nullptr; Tips tooltips{ *this }; Timer saveLater, look; std::vector<std::function<void()>> syncs; bool running = false;
    const wchar_t *ClassName() const override { return kClass; }
    const wchar_t *Title() const override { return L"DesktopTilt 设置"; }
    void MinSize(int *w, int *h) const override { *w = 760; *h = 480; }

    // ---- values
    void Set(const std::string &key, const std::string &v) { if (g_ini.Get(key) == v) return; g_ini.Set(key, v); saveLater.Start(this, 400, [this] { if (capture) return; Save(); }); Sync(); }
    void Save() { saveLater.Stop(); if (g_ini.pending.empty()) return; if (g_ini.Save()) toast->Say(L"已保存"); else toast->Say(L"保存失败：写不了 " + g_ini.path, true); }
    void Bind(std::function<void()> f) { f(); syncs.push_back(std::move(f)); }
    void Sync() { for (auto &f : syncs) f(); if (content) content->InvalidateLayout(); Invalidate(); }
    static bool On(const char *key) { return atof(g_ini.Get(key).c_str()) != 0; }

    // ---- rows
    ScrollView *Page(const wchar_t *icon, const wchar_t *name) { auto *s = nav->AddPage({ icon, name }, new ScrollView()); s->Add(new PageTitle(name)); return s; }
    Row *Line(ScrollView *s, const wchar_t *title, const wchar_t *detail = L"") { return s->Add(new Row(title, detail)); }
    Row *Switch(ScrollView *s, const char *key) {
        const SwitchItem *it = nullptr; for (auto &k : kSwitches) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title, it->detail);
        auto *w = r->Set(new ToggleSwitch(L"", On(key), nullptr));
        w->onChange = [this, key, r, w](bool on) {
            if (!strcmp(key, "take_win_tab") && !CanOpen(on, g_ini.Get("hotkey"), g_ini.Get("hotkey_spare"))) { w->on = true; r->Say(L"先在下面设一个快捷键，否则就没有办法打开了"); return; }
            r->Quiet(); Set(key, on ? "1" : "0"); };
        Bind([w, key] { w->on = On(key); }); return r;
    }
    Row *Number(ScrollView *s, const char *key) {
        const NumItem *it = nullptr; for (auto &k : kNums) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title, it->detail); const bool flip = it->show == Show::Bounce;   // more to the right is more
        auto now = [it] { return (float)atof(g_ini.Get(it->key).c_str()); }; auto turn = [it, flip](float v) { return flip ? it->lo + it->hi - v : v; };
        auto *w = r->Set(new Slider(turn(std::clamp(now(), it->lo, it->hi)), it->lo, it->hi, it->step, nullptr)); r->value = [now, it, w, turn] { return Said(*it, w->dragging ? turn(w->value) : now()); };
        w->onChange = [this](float) { content->InvalidateLayout(); Invalidate(); }; w->onCommit = [this, it, turn](float v) { Set(it->key, NumText(turn(v), it->step)); };
        Bind([w, now, it, turn] { if (!w->dragging) w->value = turn(std::clamp(now(), it->lo, it->hi)); }); return r;
    }
    Row *KeyRow(ScrollView *s, const char *key) {
        const KeyItem *it = nullptr; for (auto &k : kKeys) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title, it->detail);
        auto *w = r->Set(new KeyBox(g_ini.Get(key), nullptr)); w->tips = L"点一下，再按新的键";
        w->onKey = [this, it, r](Key k) { std::string t; const std::wstring no = Refuse(*it, k, hwnd, t); if (!no.empty()) { r->Say(no); return; } r->Quiet(); if (it->role == Role::Global) g_ours.insert(t); Set(it->key, t); };
        auto *x = r->Add(new Button(L"", ButtonStyle::Subtle, nullptr)); x->glyph = glyph::kCancel; x->accessibleName = std::wstring(L"不用：") + it->title; x->tips = L"不用这个键";
        x->onClick = [this, key, r] { if ((!strcmp(key, "hotkey") && !CanOpen(On("take_win_tab"), "", g_ini.Get("hotkey_spare"))) || (!strcmp(key, "hotkey_spare") && !CanOpen(On("take_win_tab"), g_ini.Get("hotkey"), ""))) { r->Say(L"至少要留一个能打开的键"); return; } r->Quiet(); Set(key, ""); };
        Bind([w, x, r, it] { w->value = g_ini.Get(it->key); r->Enable(it->role != Role::Hold || On("take_win_tab")); x->enabled = r->enabled && !w->value.empty(); }); return r;
    }
    void Try(ScrollView *s) {
        Row *r = Line(s, L"看看效果", L"画面后退；再点大画面或按 Esc 返回"); r->Set(new Button(L"试一下", ButtonStyle::Accent, [this, r] { Save(); HWND h = Program(); if (!h) { Start(); r->Say(L"DesktopTilt 没有在运行，正在启动，稍后再点一次"); return; } PostMessageW(h, WM_APP_CMD, CMD_TOGGLE, 0); }));
    }
    void Reset(ScrollView *s, std::vector<std::string> keys) {
        s->Add(new Label(L"", TextRole::Caption)); auto *line = s->Add(new View()); auto *l = new RowLayout(); line->SetLayout(l); s->Add(new Label(L"", TextRole::Caption));
        line->Add(new Button(L"这一页恢复默认", ButtonStyle::Standard, [this, keys] {
            auto *d = new Dialog(L"这一页恢复默认？", L"这一页上改过的设置都会换回出厂的值。"); d->AddButton(L"取消", 0); d->AddButton(L"恢复默认", 1, ButtonStyle::Accent); d->enterTakesPrimary = false;
            d->onResult = [this, keys](int r) { if (r == 1) for (auto &k : keys) Set(k, g_ini.Default(k)); }; content->Add(d); content->InvalidateLayout(); }));
    }
    static void Start() { ShellExecuteW(nullptr, L"open", (Dir() + L"DesktopTilt.exe").c_str(), nullptr, Dir().c_str(), SW_SHOWNORMAL); }
    static std::wstring Folder() { std::wstring f = W(g_ini.Get("record_folder")); if (!f.empty()) return f; PWSTR v = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &v))) f = std::wstring(v) + L"\\DesktopTilt"; CoTaskMemFree(v); return f; }
    std::wstring Pick() {
        std::wstring out; IFileOpenDialog *d = nullptr; if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out; DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        IShellItem *at = nullptr; if (SUCCEEDED(SHCreateItemFromParsingName(Folder().c_str(), nullptr, IID_PPV_ARGS(&at)))) { d->SetFolder(at); at->Release(); }
        IShellItem *i = nullptr; if (SUCCEEDED(d->Show(hwnd)) && SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); } i->Release(); } d->Release(); return out;
    }

    // ---- pages
    void Build() {
        SetLayout(new RootLayout()); nav = Add(new NavigationView()); toast = Add(new Toast()); nav->pane->style = PaneStyle::Fixed; nav->pane->ownToggle = false; nav->pane->openW = 184.0f;
        { auto *s = Page(L"\uE765", L"按键"); Switch(s, "take_win_tab"); KeyRow(s, "hotkey"); KeyRow(s, "hotkey_spare");
          s->Add(new Heading(L"后退时")); for (const char *k : { "key_up", "key_down", "key_choose", "key_leave", "key_left", "key_right", "layout_key" }) KeyRow(s, k);
          s->Add(new Heading(L"按住 Win，松开就切过去")); KeyRow(s, "hold_next"); KeyRow(s, "hold_prev");
          Reset(s, { "take_win_tab", "hotkey", "hotkey_spare", "key_up", "key_down", "key_choose", "key_leave", "key_left", "key_right", "layout_key", "hold_next", "hold_prev" }); }
        auto group = [&](ScrollView *s, const wchar_t *h, std::vector<const char *> k, std::vector<std::string> &all) { if (h) s->Add(new Heading(h)); for (auto x : k) { Number(s, x); all.push_back(x); } };
        { auto *s = Page(glyph::kColor, L"外观"); std::vector<std::string> all; Try(s); group(s, L"大画面", { "a_scale", "a_x", "a_y", "a_tilt" }, all); group(s, L"右侧的窗口列", { "column_x", "column_width", "column_height", "column_gap", "column_tilt" }, all); group(s, L"固定的窗口", { "pin_x", "pin_width" }, all);
          group(s, L"底部的桌面", { "row_y", "row_tile_width", "row_gap", "row_tilt" }, all); group(s, L"细节", { "eye_distance", "corner_radius", "shadow", "backdrop", "card_opacity" }, all); group(s, L"布局 B 的大画面", { "b_scale", "b_x", "b_y", "b_tilt" }, all); Reset(s, all); }
        { auto *s = Page(glyph::kPlay, L"动画"); std::vector<std::string> all; Try(s); group(s, L"大画面", { "enter_ms", "exit_ms", "damping" }, all); group(s, L"卡片", { "card_ms", "stagger_ms", "card_slide" }, all); group(s, L"切换", { "desk_ms", "layout_ms" }, all); Reset(s, all); }
        { auto *s = Page(L"\uE714", L"录制"); KeyRow(s, "record_key"); Row *r = Line(s, L"帧率"); const int now = atoi(g_ini.Get("record_fps").c_str()); std::vector<int> f{ 30, 60, 120 }; if (std::find(f.begin(), f.end(), now) == f.end()) f.push_back(now); std::sort(f.begin(), f.end()); std::vector<std::wstring> n; for (int x : f) n.push_back(std::to_wstring(x));
          auto *g = r->Set(new Segmented(n, 0, [this, f](int i) { Set("record_fps", std::to_string(f[(size_t)i])); })); Bind([g, f] { const auto i = std::find(f.begin(), f.end(), atoi(g_ini.Get("record_fps").c_str())); if (i != f.end()) g->selected = (int)(i - f.begin()); }); Number(s, "record_mbps");
          Row *d = Line(s, L"存到哪里"); Bind([d] { d->detail = Folder(); }); d->Set(new Button(L"更改", ButtonStyle::Standard, [this, d] { const std::wstring p = Pick(); if (p.empty()) return; if (p.find_first_of(L"#;") != std::wstring::npos || U(p).size() > 400) { d->Say(L"文件夹的名字里不能有 # 或 ;"); return; } d->Quiet(); Set("record_folder", U(p)); }));
          d->Add(new Button(L"打开", ButtonStyle::Standard, [d] { if ((INT_PTR)ShellExecuteW(nullptr, L"open", Folder().c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) d->Say(L"还没有录过，文件夹还不存在"); }));
          s->Add(new Label(L"录下来的画面带鼠标，没有声音。", TextRole::Caption))->secondary = true; Reset(s, { "record_key", "record_fps", "record_mbps", "record_folder" }); }
        { auto *s = Page(glyph::kSettings, L"高级"); Switch(s, "live"); Row *r = Line(s, L"前台是全屏程序时", L"独占全屏的游戏盖不上去，只能不触发"); auto *w = r->Set(new DropDown({ L"总是触发", L"独占全屏时不触发", L"全屏时都不触发" }, 0, [this](int i) { Set("block_fullscreen", std::to_string(i)); })); Bind([w] { w->selected = std::clamp(atoi(g_ini.Get("block_fullscreen").c_str()), 0, 2); });
          Number(s, "idle_max_fps"); Number(s, "card_update_ms"); Number(s, "hdr_card_gain"); s->Add(new Heading(L"出问题时再动")); Switch(s, "own_pointer"); Switch(s, "block_injected"); Reset(s, { "live", "block_fullscreen", "idle_max_fps", "card_update_ms", "hdr_card_gain", "own_pointer", "block_injected" }); }
        { auto *s = Page(glyph::kInfo, L"关于"); Row *r = Line(s, L"DesktopTilt"); auto *b = r->Set(new Button(L"启动", ButtonStyle::Standard, [] { Start(); })); Bind([this, r, b] { r->detail = running ? L"正在运行" : L"没有在运行"; b->visible = !running; r->content = running ? nullptr : b; });
          auto file = [this, s](const wchar_t *t, const wchar_t *f) { Row *r = Line(s, t, L""); r->detail = Dir() + f; r->Set(new Button(L"打开", ButtonStyle::Standard, [this, r, f] { Save(); if (GetFileAttributesW((Dir() + f).c_str()) == INVALID_FILE_ATTRIBUTES) { r->Say(L"文件还不存在"); return; } ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + Dir() + f + L"\"").c_str(), nullptr, SW_SHOWNORMAL); })); };
          file(L"参数文件", L"DesktopTilt.ini"); file(L"日志", L"DesktopTilt.log"); s->Add(new Label(L"界面用 Micula " MICULA_VERSION_STRING L" 制作。", TextRole::Caption))->secondary = true; }
        nav->Select(0);
    }
    void Watch() { look.Start(this, 1000, [this] { const bool r = Program() != nullptr, f = !g_cap.box && !capture && g_ini.pending.empty() && g_ini.ChangedOutside(); if (f) g_ini.Load(); if (r != running || f) { running = r; Sync(); } }); }
    bool OnAppMessage(UINT m, WPARAM w, LPARAM l) override {
        if (m == WM_APP_KEY) { KeyBox::OnMessage(w, l); return true; }
        if (m == WM_APP_RAISE) { if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); return true; }
        if (m == WM_CLOSE || m == WM_QUERYENDSESSION) { Save(); if (m == WM_CLOSE && !g_ini.pending.empty() && MessageBoxW(hwnd, (L"写不了 " + g_ini.path + L"，刚才的改动没有保存。\n\n仍然关闭吗？").c_str(), Title(), MB_YESNO | MB_ICONWARNING) != IDYES) return true; }
        return false;
    }
    void OnTick(float) override { if (g_cap.box && GetForegroundWindow() != hwnd) g_cap.box->Stop(); }
    ~Settings() override { KeyBox::Unhook(); saveLater.Stop(); look.Stop(); if (toast) toast->wake.Stop(); }
};

// ---------------------------------------------------------------- start

static bool CanWrite() { const std::wstring t = Dir() + L"DesktopTilt.ini.new"; HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr); if (f == INVALID_HANDLE_VALUE) return false; CloseHandle(f); return true; }
static bool Elevated() { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }

// --check <file>: the tables above against the settings file that ships, the writing of keys, and the
// editing of the file. No window.
static int Check(const std::wstring &out) {
    FILE *o = nullptr; if (_wfopen_s(&o, out.c_str(), L"w, ccs=UTF-8") || !o) return 2; int bad = 0; auto check = [&](bool ok, const std::string &w) { if (!ok) { fwprintf(o, L"FAIL: %ls\n", W(w).c_str()); ++bad; } };
    std::set<std::string> known, ship; for (auto &k : kKeys) known.insert(k.key); for (auto &k : kNums) known.insert(k.key); for (auto &k : kSwitches) known.insert(k.key); for (auto k : kOther) known.insert(k); std::string a, b; for (auto &l : IniFile::Lines(g_ini.shipped)) if (IniFile::Split(l, a, b)) { check(ship.insert(a).second, "twice in the file: " + a); check(known.count(a) > 0, "not in the window: " + a); } for (auto &k : known) check(ship.count(k) > 0, "not in the file: " + k);
    for (auto &n : kNums) { const float v = (float)atof(g_ini.Default(n.key).c_str()); check(v >= n.lo && v <= n.hi, std::string("default out of range: ") + n.key); const float r = std::round(v / n.step) * n.step; check(std::fabs(r - v) < 1e-4f, std::string("default between two steps: ") + n.key); check(NumText(v, n.step) == NumText((float)atof(NumText(v, n.step).c_str()), n.step) && std::fabs(atof(NumText(v, n.step).c_str()) - v) < 1e-5, std::string("number: ") + n.key); }
    for (auto &k : kKeys) { UINT m = 0, v = 0; const std::string d = g_ini.Default(k.key); const bool ok = ParseKey(d, m, v); check(LoneMod(d) || (ok && KeyText(m, v) == d), std::string("key: ") + k.key + " " + d + " " + KeyText(m, v)); }
    for (UINT v = 1; v < 255; ++v) for (UINT m = 0; m < 16; ++m) { const std::string t = KeyText(m, v); UINT m2 = 0, v2 = 0; if (!t.empty()) check(ParseKey(t, m2, v2) && m2 == m && v2 == v, "round trip: " + t); }
    { IniFile f; f.shipped = g_ini.shipped; f.path = out + L".ini"; auto file = [&](const std::string &t) { HANDLE h = CreateFileW(f.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n; WriteFile(h, t.data(), (DWORD)t.size(), &n, nullptr); CloseHandle(h); f.pending.clear(); f.Load(); }; auto now = [&] { std::string t; IniFile::Read(f.path, t, nullptr); return t; };
      file("\xEF\xBB\xBF# x\r\nenter_ms = 520       # out\r\nkey_up=W\r\n; end"); f.Set("enter_ms", "1500"); f.Set("key_up", ""); check(f.Save() && now() == "\xEF\xBB\xBF# x\r\nenter_ms = 1500      # out\r\nkey_up=\r\n; end", "edit: " + now());
      file("a = 1\nenter_ms = 1 # c\n"); f.Set("enter_ms", "2"); { HANDLE h = CreateFileW(f.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n; const char t[] = "a = 9\nenter_ms = 1 # c\n"; WriteFile(h, t, sizeof t - 1, &n, nullptr); CloseHandle(h); } check(f.Save() && now() == "a = 9\nenter_ms = 2 # c\n", "change made elsewhere kept: " + now());
      file("a = 1\n"); f.Set("pin_x", "0.5"); f.Save(); check(f.Get("pin_x") == "0.5" && now().compare(0, 6, "a = 1\n") == 0, "a new entry: " + now());
      file("hotkey = Win+Tab, Win+Shift+Q, Ctrl+Alt+D  # old\n"); check(f.Get("hotkey") == "Win+Shift+Q" && f.Get("hotkey_spare") == "Ctrl+Alt+D", "old list"); f.Set("hotkey_spare", "Ctrl+Alt+E"); f.Save(); check(f.Get("hotkey") == "Win+Shift+Q" && f.Get("hotkey_spare") == "Ctrl+Alt+E", "old list, edited: " + now()); DeleteFileW(f.path.c_str());
      file("layout_key = Tab # x\n"); check(f.Get("layout_key") == "Shift", "old layout key"); f.Set("key_leave", "Tab"); f.Save(); check(f.Get("layout_key") == "Shift" && f.Get("key_leave") == "Tab", "old layout key, edited: " + now()); file("layout_key = Tab\nkey_leave = Q\n"); check(f.Get("layout_key") == "Tab", "Tab on purpose"); DeleteFileW(f.path.c_str());
      f.path = out + L".none\\x.ini"; f.pending.clear(); f.Load(); check(f.Get("enter_ms") == f.Default("enter_ms"), "no file: defaults"); f.Set("enter_ms", "1"); check(!f.Save() && !f.pending.empty(), "a failed save is reported and kept"); }
    fwprintf(o, L"%d failed, %zu settings\n", bad, known.size()); fclose(o); return bad ? 1 : 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, wchar_t *, int) {
    EnablePerMonitorDpi(); SetTextLocale(L"zh-CN"); int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc); std::wstring check; bool asked = false; int page = 0;
    for (int i = 1; i < argc; ++i) { if (!wcscmp(argv[i], L"--check") && i + 1 < argc) check = argv[++i]; else if (!wcscmp(argv[i], L"--asked")) asked = true; else if (!wcscmp(argv[i], L"--page") && i + 1 < argc) page = _wtoi(argv[++i]); }
    if (HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(1), RT_RCDATA)) g_ini.shipped.assign((const char *)LockResource(LoadResource(inst, r)), SizeofResource(inst, r));
    g_ini.path = Dir() + L"DesktopTilt.ini"; g_ini.Load(); if (!check.empty()) return Check(check);
    if (HWND h = FindWindowW(kClass, nullptr)) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); AllowSetForegroundWindow(pid); PostMessageW(h, WM_APP_RAISE, 0, 0); return 0; }
    // The installed copy: only an administrator may change what is in Program Files. From the tray this
    // is one already, because the program is.
    if (!CanWrite() && !Elevated() && !asked) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); if ((INT_PTR)ShellExecuteW(nullptr, L"runas", exe, (L"--asked --page " + std::to_wstring(page)).c_str(), Dir().c_str(), SW_SHOWNORMAL) > 32) return 0;
        MessageBoxW(nullptr, L"安装版的设置要管理员权限才能改。\n\n从 DesktopTilt 的托盘图标打开设置，就不用确认。", L"DesktopTilt 设置", MB_ICONINFORMATION); return 1;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); int code = 1;
    { for (auto &k : kKeys) if (k.role == Role::Global) g_ours.insert(g_ini.Get(k.key)); Settings w; w.running = Program() != nullptr; w.Build(); if (page) w.nav->Select(page); w.showCommand = SW_HIDE;
      if (w.Create(920, 700, true, nullptr)) { ChangeWindowMessageFilterEx(w.hwnd, WM_APP_RAISE, MSGFLT_ALLOW, nullptr); w.Watch(); ShowWindow(w.hwnd, SW_SHOW); SetForegroundWindow(w.hwnd); code = w.Run(); } }
    CoUninitialize(); return code;
}
