// DesktopTilt's settings window, made with micula. It edits DesktopTilt.ini and nothing else; the
// program notices that the file has changed. Every change saves itself: no OK, no Apply.
// One line of description per setting at most. Its words: 概览 is the stepped-back view, 桌面预览 the big
// picture in it, 窗口列表 the column on the right, 窗口卡片 one card, 固定窗口 the pinned column. In English:
// overview, desktop preview, window list, window card, pinned windows. The two layouts are 倾斜布局 and 阵列布局, tilt layout
// and grid layout; in the grid there are no cards, only 窗口, windows.
#include <micula/micula.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include "app.h"
#include "environment.h"
#include "inifile.h"
#include "keys.h"
#include "lang.h"
#include "launch.h"
#include "version.h"
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using namespace micula;

static constexpr UINT WM_APP_RAISE = WM_APP + 20, WM_APP_KEY = WM_APP + 21;
static IniFile g_ini;

static std::wstring W(const std::string &s) { std::wstring o((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &o[0], (int)o.size()); return o; }
static std::string U(const std::wstring &s) { std::string o((size_t)WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &o[0], (int)o.size(), nullptr, nullptr); return o; }
static std::wstring Dir() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); std::wstring s = p; return s.substr(0, s.find_last_of(L'\\') + 1); }
static HWND Program() { return FindWindowW(kOverlayClass, nullptr); }

// ---------------------------------------------------------------- a row of a page

// micula's card, which can also say in red why something was refused, in place of its second line, and
// which greys out with its control. Its texts are never cut off: what is too long for the room beside the control goes on in
// the next line, and the card gets higher, as in Windows Settings.
struct Row : Card {
    struct Lines : CardLayout {
        const Row &row() const { return *static_cast<const Row *>(host_); }
        float Slot(float inner) const { return std::clamp(inner * .37f, 180.0f, spec.cardSlotW); }   // of a slider
        float Wide(const Room &room, const Widget &c, float inner) const {
            if (const auto *d = dynamic_cast<const DropDown *>(&c)) { float w = Slot(inner); for (auto &o : d->options) w = (std::max)(w, std::ceil(room.fonts->Measure(room.fonts->body, o)) + 46.0f); return w; }   // as wide as its longest choice
            const micula::Want w = c.Measure(room); return w.w.how == Sizing::Fill ? Slot(inner) : w.w.size;
        }
        float Words(const Room &room, float width) const {   // what is left for the texts. The value keeps its room while it changes, or the lines would jump with the slider
            const float inner = width - 2 * spec.cardPad; float w = inner; int n = 0; for (auto &c : host_->children) if (c->visible) w -= Wide(room, *c, inner) + (n++ ? spec.rowGap : 12.0f);
            if (row().value) if (const std::wstring v = row().value(); !v.empty()) w -= (std::max)(72.0f, room.fonts->Measure(room.fonts->body, v)) + spec.cardGap;
            return (std::max)(w, 80.0f);
        }
        micula::Want Measure(const Room &room) const override { const micula::Want w = CardLayout::Measure(room); const Row &r = row(); const float words = Words(room, room.width); return micula::Want(Axis::Fill(), Axis::Content((std::max)(w.h.size, std::ceil(r.High(*room.fonts, spec, words)) + 24.0f))); }
        void Arrange(const Room &room, const D2D1_RECT_F &box) override {
            row().words = Words(room, Width(box)); const float inner = Width(box) - 2 * spec.cardPad, mid = (box.top + box.bottom) / 2; float x = box.right - spec.cardPad;
            for (auto i = host_->children.rbegin(); i != host_->children.rend(); ++i) if ((*i)->visible) { const float w = Wide(room, **i, inner), h = (*i)->Measure(room).h.size; (*i)->rect = { x - w, mid - h / 2, x, mid + h / 2 }; x -= w + spec.rowGap; }
        }
    };
    Row(std::wstring line, std::wstring under) : Card(std::move(line), std::move(under)) { SetLayout(new Lines()); }
    std::wstring note; Timer noteOff; mutable float words = 0;
    const std::wstring &Under() const { return note.empty() ? detail : note; }
    static float High(const Fonts &f, IDWriteTextFormat *t, const std::wstring &s, float w, float line) { return s.empty() ? 0 : f.Measure(t, s) <= w ? line : f.WrappedHeight(t, s, w) + 4; }   // one line has the height of micula's, and more of them as much room around them
    float High(const Fonts &f, const Spec &sp, float w) const { return High(f, f.body, text, w, sp.labelH) + High(f, f.caption, Under(), w, sp.labelH); }
    void Say(std::wstring s) { note = std::move(s); if (surface()) noteOff.Start(surface(), 6000, [this] { noteOff.Stop(); note.clear(); InvalidateLayout(); Invalidate(); }); InvalidateLayout(); Invalidate(); }
    void Quiet() { if (note.empty()) return; noteOff.Stop(); note.clear(); InvalidateLayout(); Invalidate(); }
    void Paint(const Painter &p) override {
        const Palette &c = *p.pal; const Spec &sp = layout->spec; const Fonts &f = *p.font;
        p.FillRound(rect, metric::kRadiusControl, c.cardBg); p.StrokeRound(rect, metric::kRadiusControl, c.cardStroke);
        const D2D1_COLOR_F ink = enabled ? c.textPrimary : c.textDisabled, dim = enabled ? c.textSecondary : c.textDisabled;
        const Text t = Wording(f, sp); if (t.hasValue) p.Text(t.said, t.value, f.body, dim);
        const float l = rect.left + sp.cardPad; float y = (rect.top + rect.bottom - High(f, sp, words)) / 2;
        auto say = [&](const std::wstring &s, IDWriteTextFormat *font, const D2D1_COLOR_F &color) { if (s.empty()) return; const float h = High(f, font, s, words, sp.labelH); const D2D1_RECT_F r = { l, y, l + words, y + h }; if (f.Measure(font, s) <= words) p.Text(s, r, font, color); else p.TextWrapped(s, { l, y + 2, l + words, y + h }, font, color); y += h; };
        say(text, f.body, ink); say(Under(), f.caption, note.empty() ? dim : c.bad);
    }
    void Enable(bool on) { enabled = on; for (auto &k : children) k->enabled = on; }
};

// ---------------------------------------------------------------- a key

// Shows a key; a click waits for a new one. While it waits, a keyboard hook takes everything typed, or
// Win+Tab and the like would do what they do now instead of being shown here.
struct KeyBox;
static struct Capture { KeyBox *box = nullptr; HHOOK hook = nullptr; UINT mod = 0; std::set<DWORD> down; bool done = false; int presses = 0; HWND wnd = nullptr; } g_cap;
struct KeyBox : Button {
    std::string value; std::function<void(Key)> onKey;
    KeyBox(std::string v, std::function<void(Key)> f) : Button(L"", ButtonStyle::Standard, nullptr), value(std::move(v)), onKey(std::move(f)) { onClick = [this] { if (g_cap.box == this) Stop(); else Begin(); }; }
    ~KeyBox() override { if (g_cap.box == this) Stop(); }
    static std::wstring Nice(const std::string &s) {
        std::wstring o; size_t i = 0; while (i < s.size()) { size_t e = s.find('+', i); if (e == std::string::npos) e = s.size(); std::string k = s.substr(i, e - i); i = e + 1; std::wstring n = k == "Space" ? TR(L"空格", L"Space") : k == "Up" ? L"↑" : k == "Down" ? L"↓" : k == "Left" ? L"←" : k == "Right" ? L"→" : W(k); o += (o.empty() ? L"" : L" + ") + n; } return o;
    }
    static std::wstring Mods(UINT m) { std::wstring o; if (m & MOD_WIN) o += L"Win + "; if (m & MOD_CONTROL) o += L"Ctrl + "; if (m & MOD_ALT) o += L"Alt + "; if (m & MOD_SHIFT) o += L"Shift + "; return o; }
    micula::Want Measure(const Room &room) const override { return micula::Want(Axis::Fixed(196.0f), Axis::Fixed(room.spec->controlH)); }
    const wchar_t *AccessibleName() const override { return nullptr; }
    bool AccessibleValue(std::wstring &out) const override { out = g_cap.box == this ? TR(L"等待按键", L"Waiting for a key") : value.empty() ? TR(L"未设置", L"Not set") : Nice(value); return true; }
    void OnBlur() override { if (g_cap.box == this) Stop(); }
    void Paint(const Painter &p) override {
        const bool on = g_cap.box == this; label = on ? (g_cap.mod ? Mods(g_cap.mod) + L"…" : std::wstring(TR(L"按下快捷键，Esc 取消", L"Press keys (Esc to cancel)"))) : value.empty() ? TR(L"未设置", L"Not set") : Nice(value);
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
struct KeyItem { const char *key; Txt title, detail; Role role; };
static const KeyItem kKeys[] = {
    { "hotkey", {L"打开或关闭概览", L"Open or close the overview"}, {L"全局快捷键", L"Global shortcut"}, Role::Global },
    { "hotkey_spare", {L"备用快捷键", L"Alternate shortcut"}, {L"上方快捷键被其他程序占用时启用", L"Used when another app has taken the shortcut above"}, Role::Global },
    { "key_up", {L"选择上一个窗口", L"Select the previous window"}, {L"阵列布局中选择上方的窗口", L"In the grid layout, the window above"}, Role::View },
    { "key_down", {L"选择下一个窗口", L"Select the next window"}, {L"阵列布局中选择下方的窗口", L"In the grid layout, the window below"}, Role::View },
    { "key_choose", {L"切换到所选窗口", L"Switch to the selected window"}, {L"", L""}, Role::View },
    { "key_leave", {L"切换到所选窗口或返回桌面", L"Switch to the selected window or go back"}, {L"未选择窗口时返回桌面", L"Returns to the desktop if no window is selected"}, Role::View },
    { "key_left", {L"向左", L"Left"}, {L"选择左侧的窗口，也用于在展开的一组窗口中移动", L"Selects the window on the left, also in an open group"}, Role::View },
    { "key_right", {L"向右", L"Right"}, {L"选择右侧的窗口，也用于在展开的一组窗口中移动", L"Selects the window on the right, also in an open group"}, Role::View },
    { "key_desk_left", {L"切换到左侧桌面", L"Switch to the desktop on the left"}, {L"", L""}, Role::View },
    { "key_desk_right", {L"切换到右侧桌面", L"Switch to the desktop on the right"}, {L"", L""}, Role::View },
    { "hold_next", {L"选择下一个窗口", L"Select the next window"}, {L"松开 Win 键后切换到所选窗口", L"Release Win to switch to the selected window"}, Role::Hold },
    { "hold_prev", {L"选择上一个窗口", L"Select the previous window"}, {L"", L""}, Role::Hold },
#ifdef DESKTOPTILT_RECORDING
    { "record_key", {L"开始或停止录制", L"Start or stop recording"}, {L"全局快捷键；也可通过托盘菜单操作", L"Global shortcut. Also available from the tray icon menu"}, Role::Global },
#endif
};
enum class Show { Percent, Ms, Px, Degree, Number, Bounce, Fps, FpsAuto, Mbps, Rate };
struct NumItem { const char *key; Txt title, detail; float lo, hi, step; Show show; };
static const NumItem kNums[] = {
    { "a_scale", {L"缩放比例", L"Size"}, {L"", L""}, .3f, 1, .01f, Show::Percent },
    { "a_x", {L"水平位置", L"Horizontal position"}, {L"预览中心的位置，0% 为屏幕左边缘", L"Center of the preview. 0% is the left edge of the screen"}, 0, 1, .005f, Show::Percent },
    { "a_y", {L"垂直位置", L"Vertical position"}, {L"预览中心的位置，0% 为屏幕上边缘", L"Center of the preview. 0% is the top edge of the screen"}, 0, 1, .005f, Show::Percent },
    { "a_tilt", {L"倾斜角度", L"Tilt"}, {L"", L""}, -45, 45, 1, Show::Degree },
    { "column_x", {L"水平位置", L"Horizontal position"}, {L"", L""}, 0, 1.2f, .001f, Show::Percent },
    { "column_width", {L"宽度", L"Width"}, {L"", L""}, 200, 800, 10, Show::Px },
    { "column_height", {L"最大高度", L"Maximum height"}, {L"超出部分可使用滚轮查看", L"Use the mouse wheel to see the rest"}, 400, 1440, 20, Show::Px },
    { "column_gap", {L"卡片间距", L"Space between cards"}, {L"", L""}, 0, 80, 1, Show::Px },
    { "column_tilt", {L"倾斜角度", L"Tilt"}, {L"", L""}, -45, 45, 1, Show::Degree },
    { "pin_x", {L"水平位置", L"Horizontal position"}, {L"", L""}, 0, 1.2f, .001f, Show::Percent },
    { "pin_width", {L"宽度", L"Width"}, {L"", L""}, 80, 400, 5, Show::Px },
    { "row_y", {L"垂直位置", L"Vertical position"}, {L"", L""}, 0, 1.2f, .005f, Show::Percent },
    { "row_tile_width", {L"缩略图宽度", L"Thumbnail width"}, {L"桌面数量较多时自动缩小", L"Shrinks automatically when there are many desktops"}, 80, 500, 4, Show::Px },
    { "row_gap", {L"缩略图间距", L"Space between thumbnails"}, {L"", L""}, 0, 120, 2, Show::Px },
    { "row_tilt", {L"倾斜角度", L"Tilt"}, {L"", L""}, -45, 45, 1, Show::Degree },
    { "grid_scale", {L"桌面缩放比例", L"Desktop size"}, {L"窗口后方的桌面缩小到多大", L"How small the desktop behind the windows gets"}, .5f, 1, .01f, Show::Percent },
    { "grid_dim", {L"桌面亮度", L"Desktop brightness"}, {L"", L""}, 0, 1, .02f, Show::Percent },
    { "grid_backdrop", {L"四周背景亮度", L"Background brightness"}, {L"桌面四周的背景，比桌面暗一些才分得开", L"The background around the desktop; darker than the desktop, so the two stand apart"}, 0, 1, .02f, Show::Percent },
    { "grid_blur", {L"桌面模糊程度", L"Desktop blur"}, {L"", L""}, 0, 2, .05f, Show::Percent },
    { "grid_gap", {L"窗口间距", L"Space between windows"}, {L"", L""}, 0, 120, 2, Show::Px },
    { "grid_min_height", {L"窗口最小高度", L"Smallest window height"}, {L"窗口多到排不下这个高度时，不再缩小，用滚轮上下翻看", L"With more windows than fit at this height, they stop shrinking and the wheel scrolls through them"}, 80, 600, 10, Show::Px },
    { "eye_distance", {L"透视距离", L"Perspective distance"}, {L"数值越小，透视效果越强", L"Lower values give a stronger perspective"}, .4f, 4, .05f, Show::Number },
    { "corner_radius", {L"圆角半径", L"Corner radius"}, {L"", L""}, 0, 60, 1, Show::Px },
    { "shadow", {L"阴影强度", L"Shadow strength"}, {L"", L""}, 0, 1, .02f, Show::Percent },
    { "backdrop", {L"背景亮度", L"Background brightness"}, {L"背景为模糊处理后的桌面", L"The background is a blurred picture of the desktop"}, 0, 1, .02f, Show::Percent },
    { "card_opacity", {L"卡片不透明度", L"Card opacity"}, {L"", L""}, .1f, 1, .02f, Show::Percent },
    { "enter_ms", {L"打开时长", L"Opening duration"}, {L"", L""}, 60, 1500, 20, Show::Ms },
    { "exit_ms", {L"关闭时长", L"Closing duration"}, {L"", L""}, 60, 1500, 20, Show::Ms },
    { "damping", {L"回弹幅度", L"Bounce"}, {L"仅应用于打开动画", L"Applies to the opening animation only"}, .4f, 1, .02f, Show::Bounce },
    { "card_ms", {L"进入时长", L"Entrance duration"}, {L"", L""}, 60, 1500, 20, Show::Ms },
    { "stagger_ms", {L"进入间隔", L"Entrance interval"}, {L"相邻卡片依次进入的时间间隔", L"Time between one card and the next"}, 0, 200, 2, Show::Ms },
    { "card_slide", {L"滑动距离", L"Slide distance"}, {L"", L""}, 0, 1000, 10, Show::Px },
    { "desk_ms", {L"切换时长", L"Switching duration"}, {L"", L""}, 60, 1500, 20, Show::Ms },
    { "anim_max_fps", {L"动画最高帧率", L"Maximum animation frame rate"}, {L"0 表示跟随显示器刷新率", L"0 follows the display's refresh rate"}, 0, 360, 1, Show::FpsAuto },
#ifdef DESKTOPTILT_RECORDING
    { "record_mbps", {L"视频码率", L"Video bit rate"}, {L"码率越高，画质越好，文件越大", L"Higher bit rates give better quality and larger files"}, 5, 150, 5, Show::Mbps },
#endif
    { "idle_max_fps", {L"静止时的最高帧率", L"Maximum frame rate when still"}, {L"动画结束后，仅在桌面内容变化时刷新", L"After an animation, updates only when the desktop changes"}, 10, 240, 5, Show::Fps },
    { "card_update_ms", {L"窗口卡片刷新间隔", L"Window card refresh interval"}, {L"间隔越短，画面越流畅，显卡占用越高", L"Shorter intervals look smoother and use more of the GPU"}, 0, 500, 1, Show::Ms },
    { "hdr_card_gain", {L"HDR 窗口卡片亮度", L"Window card brightness in HDR"}, {L"仅在显示器启用 HDR 时生效", L"Applies only when HDR is on for the display"}, .3f, 3, .05f, Show::Rate },
};
struct SwitchItem { const char *key; Txt title, detail; };
static const SwitchItem kSwitches[] = {
    { "take_alt_tab", {L"使用 Alt+Tab 切换窗口", L"Switch windows with Alt+Tab"}, {L"在当前桌面快速切换窗口；关闭后保留系统 Alt+Tab", L"Switch windows on the current desktop; turn off for the Windows switcher"} },
    { "alt_tab_entrance", {L"Alt+Tab 入场动画", L"Alt+Tab entrance animation"}, {L"关闭后，窗口直接显示；很快松开 Alt 时不显示界面", L"When this is off, the windows are there at once, and not at all if you let go of Alt quickly"} },
    { "alt_tab_backdrop", {L"Alt+Tab 背景模糊和变暗", L"Blur and dim the desktop behind Alt+Tab"}, {L"关闭后，后面的桌面保持原样", L"When this is off, the desktop stays as it is"} },
    { "take_win_tab", {L"使用 Win+Tab 打开概览", L"Open the overview with Win+Tab"}, {L"关闭后，Win+Tab 将打开系统任务视图", L"When this is off, Win+Tab opens Task View in Windows"} },
    { "pin_digits", {L"用数字键切换到固定窗口", L"Switch to pinned windows with the number keys"}, {L"在概览中按 1 到 9 和 0，按住 Win 键时也可以", L"Press 1 to 9 or 0 in the overview, with or without Win held down"} },
    { "group_windows", {L"聚合同一程序的窗口", L"Group windows of the same app"}, {L"倾斜布局中将鼠标移到卡片上展开，阵列布局中单击展开", L"Point at a group to spread it out in the tilt layout; select it in the grid layout"} },
    { "live", {L"实时预览", L"Live preview"}, {L"关闭后，仅显示打开概览时的静态画面", L"When this is off, the overview shows a still picture from when it opened"} },
    { "own_pointer", {L"由 DesktopTilt 绘制鼠标指针", L"Let DesktopTilt draw the mouse pointer"}, {L"避免桌面预览中出现重复的鼠标指针", L"Prevents a second pointer from appearing in the desktop preview"} },
    { "block_injected", {L"阻止第三方组件注入", L"Block third-party components"}, {L"避免 NVIDIA 等软件的叠加层干扰显示；更改后程序将自动重启", L"Keeps overlays such as NVIDIA's out. DesktopTilt restarts after a change"} },
};
static const char *kLanguages[] = { "auto", "zh", "en" };
static const char *kOther[] = { "language", "keyboard", "layout", "grid_arrange", IF_RECORDING("record_fps", "record_folder",) "block_fullscreen", "open_on", "vm_standby" };   // the last one is in the file only: it finds out by itself

static std::string NumText(float v, float step) {   // as short as the step allows: 0.66, 0.435, 520
    char b[32]; const int d = step >= 1 ? 0 : step >= .05f ? 2 : 3; sprintf_s(b, "%.*f", d, v); std::string s = b; if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); } return s == "-0" ? "0" : s;
}
static std::wstring Said(const NumItem &n, float v) {
    wchar_t b[32]; switch (n.show) {
    case Show::Percent: { const float p = v * 100; _snwprintf_s(b, _TRUNCATE, std::fabs(p - std::round(p)) < .02f ? L"%.0f%%" : L"%.1f%%", p); break; }
    case Show::Bounce: if (v > .995f) return TR(L"无", L"None"); _snwprintf_s(b, _TRUNCATE, L"%.0f%%", (1 - v) * 100); break;
    case Show::Ms: _snwprintf_s(b, _TRUNCATE, TR(L"%.0f 毫秒", L"%.0f ms"), v); break; case Show::Px: _snwprintf_s(b, _TRUNCATE, TR(L"%.0f 像素", L"%.0f px"), v); break; case Show::Degree: _snwprintf_s(b, _TRUNCATE, L"%.0f°", v); break;
    case Show::FpsAuto: if (v < .5f) return TR(L"跟随显示器", L"Follow display"); [[fallthrough]];
    case Show::Fps: _snwprintf_s(b, _TRUNCATE, TR(L"%.0f 帧/秒", L"%.0f fps"), v); break; case Show::Mbps: _snwprintf_s(b, _TRUNCATE, L"%.0f Mbps", v); break; case Show::Rate: _snwprintf_s(b, _TRUNCATE, TR(L"%.2f 倍", L"%.2f\u00D7"), v); break; default: _snwprintf_s(b, _TRUNCATE, L"%.2f", v); } return b;
}

// Why a key cannot be used here; empty when it can. `fits` is it as it goes into the file.
static std::set<std::string> g_ours;   // keys the program has or had a moment ago: taken, but by us
static std::wstring Refuse(const KeyItem &it, Key k, HWND wnd, std::string &fits) {
    if (it.role == Role::Hold) k.mod &= ~(UINT)MOD_WIN;   // it is down already
    if (!k.mod && (k.vk == VK_SHIFT || k.vk == VK_CONTROL || k.vk == VK_MENU || k.vk == VK_LWIN)) return TR(L"请与其他按键组合使用", L"Combine this key with another one");
    fits = KeyText(k.mod, k.vk); if (k.vk == VK_ESCAPE) return TR(L"Esc 为保留按键，用于返回桌面", L"Esc is reserved for returning to the desktop"); if (fits.empty()) return TR(L"不支持此按键", L"This key is not supported");
    if (it.role == Role::Hold && (k.mod & ~(UINT)MOD_SHIFT)) return TR(L"仅支持单个按键，或 Shift 与单个按键的组合", L"Use a single key, or Shift with a single key");
    if (it.role == Role::Global && !(k.mod & ~(UINT)MOD_SHIFT) && !(k.vk >= VK_F1 && k.vk <= VK_F24)) return TR(L"须包含 Ctrl、Alt 或 Win，以免在输入文字时误触发", L"Include Ctrl, Alt or Win, so that typing does not trigger it");
    if (it.role != Role::Hold && k.mod == MOD_WIN && k.vk == VK_TAB) return TR(L"Win+Tab 由上方的开关控制", L"Win+Tab is controlled by the switch above");
    for (auto &o : kKeys) { if (&o == &it || (o.role == Role::Hold) != (it.role == Role::Hold)) continue; UINT m, v; if (ParseKey(g_ini.Get(o.key), m, v) && m == k.mod && v == k.vk) return std::wstring(TR(L"已用于“", L"Already used for \u201C")) + o.title.get() + L"\u201D"; }
    if (it.role == Role::Global && !g_ours.count(fits)) { if (!RegisterHotKey(wnd, 99, k.mod | MOD_NOREPEAT, k.vk) || (k.mod == (MOD_CONTROL | MOD_ALT) && k.vk == 'J')) { UnregisterHotKey(wnd, 99); return KeyBox::Nice(fits) + TR(L" 已被系统或其他程序占用", L" is in use by Windows or another app"); } UnregisterHotKey(wnd, 99); }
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
    NavigationView *nav = nullptr; Toast *toast = nullptr; Tips tooltips{ *this }; Timer saveLater, look, relabel; std::vector<std::function<void()>> syncs; bool running = false;
    const wchar_t *ClassName() const override { return kSettingsClass; }
    const wchar_t *Title() const override { return TR(L"DesktopTilt 设置", L"DesktopTilt Settings"); }
    void MinSize(int *w, int *h) const override { *w = 760; *h = 480; }

    // ---- values
    void Set(const std::string &key, const std::string &v) { if (g_ini.Get(key) == v) return; g_ini.Set(key, v); saveLater.Start(this, 400, [this] { if (capture) return; Save(); }); Sync(); }
    void Save() { saveLater.Stop(); if (g_ini.pending.empty()) return; if (g_ini.Save()) toast->Say(TR(L"已保存", L"Saved")); else toast->Say(TR(L"保存失败，无法写入 ", L"Your changes could not be saved to ") + g_ini.path, true); }
    void Bind(std::function<void()> f) { f(); syncs.push_back(std::move(f)); }
    // Every text is made with its control, so another language is another set of controls: built again on
    // the same page, once the list that was just used has gone.
    void Language() { if (ZhFor(g_ini.Get("language")) != g_zh) relabel.Start(this, 400, [this] { if (capture || g_cap.box) return; relabel.Stop(); const bool zh = ZhFor(g_ini.Get("language")); if (zh == g_zh) return; const int page = nav->Selected(); toast->wake.Stop(); syncs.clear(); content->Remove(nav); content->Remove(toast); g_zh = zh; SetTextLocale(zh ? L"zh-CN" : L""); SetWindowTextW(hwnd, Title()); Build(); nav->Select(page); if (!g_ini.pending.empty()) Save(); content->InvalidateLayout(); Invalidate(); }); }
    void Sync() { Language(); for (auto &f : syncs) f(); if (content) content->InvalidateLayout(); Invalidate(); }
    static bool On(const char *key) { return atof(g_ini.Get(key).c_str()) != 0; }
    static bool Searching() { return g_ini.Get("keyboard") == "search"; }   // the keys for the open overview are fixed then

    // ---- rows
    ScrollView *Page(Glyph icon, const wchar_t *name) { auto *s = nav->AddPage({ icon, name }, new ScrollView()); s->Add(new PageTitle(name)); return s; }
    Row *Line(ScrollView *s, const wchar_t *title, const wchar_t *detail = L"") { return s->Add(new Row(title, detail)); }
    Row *Switch(ScrollView *s, const char *key) {
        const SwitchItem *it = nullptr; for (auto &k : kSwitches) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title.get(), it->detail.get());
        auto *w = r->Set(new ToggleSwitch(L"", On(key), nullptr));
        w->onChange = [this, key, r, w](bool on) {
            if (!strcmp(key, "take_win_tab") && !CanOpen(on, g_ini.Get("hotkey"), g_ini.Get("hotkey_spare"))) { w->on = true; r->Say(TR(L"请先设置下方的快捷键，否则将无法打开概览", L"Set a shortcut below first, or the overview cannot be opened")); return; }
            r->Quiet(); Set(key, on ? "1" : "0"); };
        Bind([w, key] { w->on = On(key); }); return r;
    }
    Row *Number(ScrollView *s, const char *key) {
        const NumItem *it = nullptr; for (auto &k : kNums) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title.get(), it->detail.get()); const bool flip = it->show == Show::Bounce;   // more to the right is more
        auto now = [it] { return (float)atof(g_ini.Get(it->key).c_str()); }; auto turn = [it, flip](float v) { return flip ? it->lo + it->hi - v : v; };
        auto *w = r->Set(new Slider(turn(std::clamp(now(), it->lo, it->hi)), it->lo, it->hi, it->step, nullptr)); r->value = [now, it, w, turn] { return Said(*it, w->dragging ? turn(w->value) : now()); };
        w->onChange = [this](float) { content->InvalidateLayout(); Invalidate(); }; w->onCommit = [this, it, turn](float v) { Set(it->key, NumText(turn(v), it->step)); };
        Bind([w, now, it, turn] { if (!w->dragging) w->value = turn(std::clamp(now(), it->lo, it->hi)); }); return r;
    }
    Row *KeyRow(ScrollView *s, const char *key) {
        const KeyItem *it = nullptr; for (auto &k : kKeys) if (!strcmp(k.key, key)) it = &k; Row *r = Line(s, it->title.get(), it->detail.get());
        auto *w = r->Set(new KeyBox(g_ini.Get(key), nullptr)); w->tips = TR(L"单击后按下新的快捷键", L"Select, then press the new shortcut");
        w->onKey = [this, it, r](Key k) { std::string t; const std::wstring no = Refuse(*it, k, hwnd, t); if (!no.empty()) { r->Say(no); return; } r->Quiet(); if (it->role == Role::Global) g_ours.insert(t); Set(it->key, t); };
        auto *x = r->Add(new Button(L"", ButtonStyle::Subtle, nullptr)); x->glyph = glyph::kCancel; x->accessibleName = std::wstring(TR(L"清除：", L"Clear: ")) + it->title.get(); x->tips = TR(L"清除快捷键", L"Clear shortcut");
        x->onClick = [this, key, r] { if ((!strcmp(key, "hotkey") && !CanOpen(On("take_win_tab"), "", g_ini.Get("hotkey_spare"))) || (!strcmp(key, "hotkey_spare") && !CanOpen(On("take_win_tab"), g_ini.Get("hotkey"), ""))) { r->Say(TR(L"请至少保留一种打开概览的方式", L"Keep at least one way to open the overview")); return; } r->Quiet(); Set(key, ""); };
        Bind([w, x, r, it] { w->value = g_ini.Get(it->key); r->Enable(it->role == Role::Hold ? On("take_win_tab") : it->role != Role::View || !Searching()); x->enabled = r->enabled && !w->value.empty(); }); return r;
    }
    void Try(ScrollView *s) {
        Row *r = Line(s, TR(L"预览效果", L"Try it out"), TR(L"打开概览以查看当前设置；单击桌面预览或按 Esc 返回", L"Opens the overview with these settings. Select the desktop preview or press Esc to return")); r->Set(new Button(TR(L"预览", L"Preview"), ButtonStyle::Accent, [this, r] { Save(); HWND h = Program(); if (!h) { Start(); r->Say(TR(L"DesktopTilt 未运行，正在启动，请稍后重试", L"DesktopTilt was not running and is starting now. Try again in a moment")); return; } PostMessageW(h, WM_APP_COMMAND, kCommandToggle, 0); }));
    }
    void Reset(ScrollView *s, std::vector<std::string> keys) {
        s->Add(new Label(L"", TextRole::Caption)); auto *line = s->Add(new View()); auto *l = new RowLayout(); line->SetLayout(l); s->Add(new Label(L"", TextRole::Caption));
        line->Add(new Button(TR(L"恢复默认设置", L"Restore defaults"), ButtonStyle::Standard, [this, keys] {
            auto *d = new Dialog(TR(L"恢复默认设置？", L"Restore defaults?"), TR(L"本页的所有设置将恢复为默认值。", L"All settings on this page will return to their default values.")); d->AddButton(TR(L"取消", L"Cancel"), 0); d->AddButton(TR(L"恢复", L"Restore"), 1, ButtonStyle::Accent); d->enterTakesPrimary = false;
            d->onResult = [this, keys](int r) { if (r == 1) for (auto &k : keys) Set(k, g_ini.Default(k)); }; content->Add(d); content->InvalidateLayout(); }));
    }
    static void Start() { Launch(Dir() + L"DesktopTilt.exe", L"", Dir()); }
#ifdef DESKTOPTILT_RECORDING
    static std::wstring Folder() { std::wstring f = W(g_ini.Get("record_folder")); if (!f.empty()) return f; PWSTR v = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &v))) f = std::wstring(v) + L"\\DesktopTilt"; CoTaskMemFree(v); return f; }
    std::wstring Pick() {
        std::wstring out; IFileOpenDialog *d = nullptr; if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out; DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        IShellItem *at = nullptr; if (SUCCEEDED(SHCreateItemFromParsingName(Folder().c_str(), nullptr, IID_PPV_ARGS(&at)))) { d->SetFolder(at); at->Release(); }
        IShellItem *i = nullptr; if (SUCCEEDED(d->Show(hwnd)) && SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); } i->Release(); } d->Release(); return out;
    }
#endif

    // ---- pages
    void Build() {
        SetLayout(new RootLayout()); nav = Add(new NavigationView()); toast = Add(new Toast()); nav->pane->style = PaneStyle::Fixed; nav->pane->ownToggle = false; nav->pane->openW = 184.0f;
        { auto *s = Page(Glyph(L"\uE765"), TR(L"快捷键", L"Shortcuts")); Switch(s, "take_win_tab"); Switch(s, "take_alt_tab"); Switch(s, "alt_tab_entrance"); Switch(s, "alt_tab_backdrop"); KeyRow(s, "hotkey"); KeyRow(s, "hotkey_spare");
          s->Add(new Heading(TR(L"概览中的操作", L"In the overview")));
          { Row *r = Line(s, TR(L"键盘操作方式", L"Keyboard"), L""); auto *w = r->Set(new Segmented({ TR(L"导航优先", L"Navigate"), TR(L"搜索优先", L"Search") }, 0, [this](int i) { Set("keyboard", i ? "search" : "navigate"); }));   // a setting of its own: the keys below stay as they are, for when it is changed back
            Bind([w, r] { const bool q = Searching(); w->selected = q ? 1 : 0; r->detail = q ? TR(L"输入以查找窗口，方向键选择，[ 和 ] 切换桌面", L"Type to find a window; [ and ] change the desktop") : TR(L"使用下方的快捷键；选择“搜索优先”后可直接输入以查找窗口", L"Uses the shortcuts below; with Search, you type to find"); }); }
          for (const char *k : { "key_up", "key_down", "key_left", "key_right", "key_choose", "key_leave", "key_desk_left", "key_desk_right" }) KeyRow(s, k);
          Line(s, TR(L"打开窗口菜单", L"Open the window menu"), TR(L"按住 Shift 并右键单击窗口卡片", L"Hold Shift and right-click a window card"));
          { Row *r = Switch(s, "pin_digits"); Bind([r] { r->detail = Searching() ? TR(L"在概览中按住 Win 键，再按 1 到 9 和 0", L"Hold down Win in the overview and press 1 to 9 or 0") : TR(L"在概览中按 1 到 9 和 0，按住 Win 键时也可以", L"Press 1 to 9 or 0 in the overview, with or without Win held down"); }); }
          s->Add(new Heading(TR(L"按住 Win 键切换窗口", L"Switch windows while holding Win"))); KeyRow(s, "hold_next"); KeyRow(s, "hold_prev");
          Reset(s, { "take_win_tab", "take_alt_tab", "alt_tab_entrance", "alt_tab_backdrop", "keyboard", "pin_digits", "hotkey", "hotkey_spare", "key_up", "key_down", "key_choose", "key_leave", "key_left", "key_right", "key_desk_left", "key_desk_right", "hold_next", "hold_prev" }); }
        auto group = [&](ScrollView *s, const wchar_t *h, std::vector<const char *> k, std::vector<std::string> &all) { if (h) s->Add(new Heading(h)); for (auto x : k) { Number(s, x); all.push_back(x); } };
        { auto *s = Page(glyph::kColor, TR(L"外观", L"Appearance")); std::vector<std::string> all; Try(s);
          { Row *r = Line(s, TR(L"布局", L"Layout"), TR(L"在概览中单独按一下 Win+Shift 也可切换", L"Pressing Win+Shift by itself in the overview changes it, too")); auto *w = r->Set(new DropDown({ TR(L"倾斜：桌面退到一侧", L"Tilt: the desktop steps aside"), TR(L"阵列：窗口排到前面", L"Grid: the windows come forward") }, 0, [this](int i) { Set("layout", i ? "grid" : "tilt"); })); Bind([w] { w->selected = g_ini.Get("layout") == "grid" ? 1 : 0; }); all.push_back("layout"); }
          { Row *r = Line(s, TR(L"阵列布局的排列方式", L"Arrangement in the grid layout"), TR(L"按位置：窗口散开，大致留在桌面上原来的地方", L"By place: the windows spread out, each about where it is on the desktop")); auto *w = r->Set(new Segmented({ TR(L"按行", L"Rows"), TR(L"按位置", L"By place") }, 0, [this](int i) { Set("grid_arrange", i ? "place" : "rows"); })); Bind([w] { w->selected = g_ini.Get("grid_arrange") == "place" ? 1 : 0; }); all.push_back("grid_arrange"); } Switch(s, "group_windows"); all.push_back("group_windows");
          group(s, TR(L"桌面预览", L"Desktop preview"), { "a_scale", "a_x", "a_y", "a_tilt" }, all); group(s, TR(L"窗口列表", L"Window list"), { "column_x", "column_width", "column_height", "column_gap", "column_tilt" }, all); group(s, TR(L"固定窗口", L"Pinned windows"), { "pin_x", "pin_width" }, all);
          group(s, TR(L"虚拟桌面", L"Virtual desktops"), { "row_y", "row_tile_width", "row_gap", "row_tilt" }, all); group(s, TR(L"阵列布局", L"Grid layout"), { "grid_scale", "grid_dim", "grid_backdrop", "grid_blur", "grid_gap", "grid_min_height" }, all); group(s, TR(L"显示效果", L"Effects"), { "eye_distance", "corner_radius", "shadow", "backdrop", "card_opacity" }, all); Reset(s, all); }
        { auto *s = Page(glyph::kPlay, TR(L"动画", L"Animation")); std::vector<std::string> all; Try(s); group(s, TR(L"帧率", L"Frame rate"), { "anim_max_fps" }, all); group(s, TR(L"打开和关闭", L"Opening and closing"), { "enter_ms", "exit_ms", "damping" }, all); group(s, TR(L"窗口卡片", L"Window cards"), { "card_ms", "stagger_ms", "card_slide" }, all); group(s, TR(L"虚拟桌面", L"Virtual desktops"), { "desk_ms" }, all); Reset(s, all); }
#ifdef DESKTOPTILT_RECORDING
        { auto *s = Page(Glyph(L"\uE714"), TR(L"录制", L"Recording")); KeyRow(s, "record_key"); Row *r = Line(s, TR(L"帧率", L"Frame rate")); const int now = atoi(g_ini.Get("record_fps").c_str()); std::vector<int> f{ 30, 60, 120 }; if (std::find(f.begin(), f.end(), now) == f.end()) f.push_back(now); std::sort(f.begin(), f.end()); std::vector<std::wstring> n; for (int x : f) n.push_back(std::to_wstring(x));
          auto *g = r->Set(new Segmented(n, 0, [this, f](int i) { Set("record_fps", std::to_string(f[(size_t)i])); })); Bind([g, f] { const auto i = std::find(f.begin(), f.end(), atoi(g_ini.Get("record_fps").c_str())); if (i != f.end()) g->selected = (int)(i - f.begin()); }); Number(s, "record_mbps");
          Row *d = Line(s, TR(L"保存位置", L"Save to")); Bind([d] { d->detail = Folder(); }); d->Set(new Button(TR(L"更改", L"Change"), ButtonStyle::Standard, [this, d] { const std::wstring p = Pick(); if (p.empty()) return; if (p.find_first_of(L"#;") != std::wstring::npos) { d->Say(TR(L"文件夹路径不能包含 # 或 ;", L"The folder path cannot contain # or ;")); return; } if (U(p).size() > 400) { d->Say(TR(L"文件夹路径过长", L"The folder path is too long")); return; } d->Quiet(); Set("record_folder", U(p)); }));
          d->Add(new Button(TR(L"打开", L"Open"), ButtonStyle::Standard, [d] { if (!OpenFolder(Folder())) d->Say(TR(L"文件夹尚未创建，首次录制时将自动创建", L"The folder does not exist yet. It is created with the first recording")); }));
          s->Add(new Label(TR(L"录制内容包含鼠标指针，不包含声音。", L"Recordings include the mouse pointer but no sound."), TextRole::Caption))->secondary = true; Reset(s, { "record_key", "record_fps", "record_mbps", "record_folder" }); }
#endif
        { auto *s = Page(glyph::kSettings, TR(L"高级", L"Advanced")); Switch(s, "live");
          { Row *r = Line(s, TR(L"概览显示在", L"Show the overview on"), TR(L"只列出这块屏幕上的窗口，固定的窗口始终列出", L"It lists the windows of that display, and the pinned ones of all")); auto *w = r->Set(new DropDown({ TR(L"鼠标所在的屏幕", L"The display with the pointer"), TR(L"主屏幕", L"The main display") }, 0, [this](int i) { Set("open_on", i ? "primary" : "pointer"); })); Bind([w] { w->selected = g_ini.Get("open_on") == "primary" ? 1 : 0; }); } Row *r = Line(s, TR(L"全屏程序运行时", L"When a full-screen app is in front"), TR(L"概览无法显示在独占全屏的程序上方", L"The overview cannot appear over apps in exclusive full screen")); auto *w = r->Set(new DropDown({ TR(L"始终允许打开", L"Always open"), TR(L"独占全屏时不打开", L"Not in exclusive full screen"), TR(L"任何全屏时不打开", L"Not in any full screen") }, 0, [this](int i) { Set("block_fullscreen", std::to_string(i)); })); Bind([w] { w->selected = std::clamp(atoi(g_ini.Get("block_fullscreen").c_str()), 0, 2); });
          Number(s, "idle_max_fps"); Number(s, "card_update_ms"); Number(s, "hdr_card_gain"); s->Add(new Heading(TR(L"疑难解答", L"Troubleshooting"))); Switch(s, "own_pointer"); Switch(s, "block_injected"); Reset(s, { "live", "open_on", "block_fullscreen", "idle_max_fps", "card_update_ms", "hdr_card_gain", "own_pointer", "block_injected" }); }
        { auto *s = Page(glyph::kInfo, TR(L"关于", L"About"));
          Row *g = Line(s, TR(L"语言", L"Language"), TR(L"Language", L"\u8BED\u8A00")); auto *w = g->Set(new DropDown({ TR(L"跟随系统", L"Use Windows language"), L"\u7B80\u4F53\u4E2D\u6587", L"English" }, 0, [this](int i) { Set("language", kLanguages[i]); })); Bind([w] { const std::string l = g_ini.Get("language"); w->selected = l == "zh" ? 1 : l == "en" ? 2 : 0; });
          Row *r = Line(s, L"DesktopTilt"); auto *b = r->Set(new Button(TR(L"启动", L"Start"), ButtonStyle::Standard, [] { Start(); })); Bind([this, r, b] { r->detail = (running ? TR(L"正在运行", L"Running") : TR(L"未运行", L"Not running")) + std::wstring(L"  ·  " L"" DT_VERSION); b->visible = !running; r->content = running ? nullptr : b; });
          auto file = [this, s](const wchar_t *t, const wchar_t *f) { Row *r = Line(s, t, L""); r->detail = Dir() + f; r->Set(new Button(TR(L"打开", L"Open"), ButtonStyle::Standard, [this, r, f] { Save(); if (GetFileAttributesW((Dir() + f).c_str()) == INVALID_FILE_ATTRIBUTES) { r->Say(TR(L"文件不存在", L"The file does not exist")); return; } Launch(SystemFolder() + L"notepad.exe", L"\"" + Dir() + f + L"\""); })); };
          file(TR(L"配置文件", L"Settings file"), L"DesktopTilt.ini"); file(TR(L"日志文件", L"Log file"), L"DesktopTilt.log"); file(TR(L"第三方许可", L"Third-party licenses"), L"licenses.txt"); s->Add(new Label(TR(L"界面基于 Micula " MICULA_VERSION_STRING L" 构建", L"Interface built with Micula " MICULA_VERSION_STRING), TextRole::Caption))->secondary = true; }
        nav->Select(0);
    }
    void Watch() { look.Start(this, 1000, [this] { const bool r = Program() != nullptr, f = !g_cap.box && !capture && g_ini.pending.empty() && g_ini.ChangedOutside(); if (f) g_ini.Load(); if (r != running || f) { running = r; Sync(); } }); }
    bool OnAppMessage(UINT m, WPARAM w, LPARAM l) override {
        if (m == WM_APP_KEY) { KeyBox::OnMessage(w, l); return true; }
        if (m == WM_APP_RAISE) { if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); return true; }
        if (m == WM_CLOSE || m == WM_QUERYENDSESSION) { Save(); if (m == WM_CLOSE && !g_ini.pending.empty() && MessageBoxW(hwnd, (TR(L"无法写入 ", L"Your latest changes could not be saved to ") + g_ini.path + TR(L"，最近的更改尚未保存。\n\n是否仍要关闭？", L".\n\nClose anyway?")).c_str(), Title(), MB_YESNO | MB_ICONWARNING) != IDYES) return true; }
        return false;
    }
    void OnTick(float) override { if (g_cap.box && GetForegroundWindow() != hwnd) g_cap.box->Stop(); }
    ~Settings() override { KeyBox::Unhook(); saveLater.Stop(); look.Stop(); relabel.Stop(); if (toast) toast->wake.Stop(); }
};

// ---------------------------------------------------------------- start

static bool CanWrite() { const std::wstring t = Dir() + L"DesktopTilt.ini.new"; HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr); if (f == INVALID_HANDLE_VALUE) return false; CloseHandle(f); return true; }
static bool Elevated() { HANDLE t; TOKEN_ELEVATION e{}; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevation, &e, sizeof e, &n); CloseHandle(t); return e.TokenIsElevated != 0; }

// --check <file>: the tables above against the settings file that ships, the writing of keys, and the
// editing of the file. No window.
static int Check(const std::wstring &out, HINSTANCE inst) {
    FILE *o = nullptr; if (_wfopen_s(&o, out.c_str(), L"w, ccs=UTF-8") || !o) return 2; int bad = 0; auto check = [&](bool ok, const std::string &w) { if (!ok) { fwprintf(o, L"FAIL: %ls\n", W(w).c_str()); ++bad; } };
    std::set<std::string> known, ship; for (auto &k : kKeys) known.insert(k.key); for (auto &k : kNums) known.insert(k.key); for (auto &k : kSwitches) known.insert(k.key); for (auto k : kOther) known.insert(k); std::string a, b; for (auto &l : IniFile::Lines(g_ini.shipped)) if (IniFile::Split(l, a, b)) { check(ship.insert(a).second, "twice in the file: " + a); check(known.count(a) > 0, "not in the window: " + a); } for (auto &k : known) check(ship.count(k) > 0, "not in the file: " + k);
    // Both files that ship: the same settings with the same values in the same order, both with their comments. Both languages of every text.
    { std::string en; if (HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(2), RT_RCDATA)) en.assign((const char *)LockResource(LoadResource(inst, r)), SizeofResource(inst, r)); auto plain = [&](const std::string &t, int &notes) { std::string o; for (auto &l : IniFile::Lines(t)) { if (l.find('#') != std::string::npos) ++notes; if (IniFile::Split(l, a, b)) o += a + "=" + b + "\n"; } return o; }; int nz = 0, ne = 0; check(!en.empty() && plain(g_ini.shipped, nz) == plain(en, ne), "the English file has other settings"); check(nz == ne, "the English file has other comments: " + std::to_string(ne) + ", not " + std::to_string(nz)); check(en.size() == (size_t)std::count_if(en.begin(), en.end(), [](char c) { return (unsigned char)c < 128; }), "the English file has other letters"); }
    { auto pair = [&](const char *k, const Txt &t, bool must) { auto han = [](const wchar_t *x) { for (; *x; ++x) if (*x >= 0x4E00 && *x < 0xA000) return true; return false; }; check(!*t.zh == !*t.en && (!must || *t.en) && !han(t.en), std::string("text: ") + k); }; for (auto &k : kKeys) pair(k.key, k.title, true), pair(k.key, k.detail, false); for (auto &k : kNums) pair(k.key, k.title, true), pair(k.key, k.detail, false); for (auto &k : kSwitches) pair(k.key, k.title, true), pair(k.key, k.detail, false); }
    for (const wchar_t *l : { L"zh-CN", L"zh-TW", L"zh-Hans-HK", L"zh" }) check(ZhName(l), "Chinese: " + U(l)); for (const wchar_t *l : { L"en-US", L"ja-JP", L"zha", L"" }) check(!ZhName(l), "not Chinese: " + U(l)); check(ZhFor("zh") && !ZhFor("en") && ZhFor("auto") == SystemZh() && ZhFor("nonsense") == SystemZh(), "language setting");
    // An update keeps what was set, by the rules for older files.
    { auto merged = [&](const std::string &old) { return IniFile::Lines(IniFile::Merge(old, g_ini.shipped)); }; auto val = [&](const std::vector<std::string> &v, const char *k) { std::string x = "(none)"; IniFile::Find(v, k, x); return x; };
      auto m = merged("enter_ms = 333 # x\nkey_up = I\nnot_ours = 1\nb_x = 0.2\n"); check(val(m, "enter_ms") == "333" && val(m, "key_up") == "I" && val(m, "not_ours") == "(none)" && val(m, "b_x") == "(none)" && val(m, "hotkey") == "Win+Shift+Q" && val(m, "language") == "auto" && m.size() == IniFile::Lines(g_ini.shipped).size(), "merge: values kept, unknown ones gone");
      m = merged("hotkey = Win+Tab, Win+Shift+Q, Ctrl+Alt+D\n"); check(val(m, "take_win_tab") == "1" && val(m, "hotkey") == "Win+Shift+Q" && val(m, "hotkey_spare") == "Ctrl+Alt+D", "merge: the old list"); m = merged("hotkey = Ctrl+Alt+K, Ctrl+Alt+D\n"); check(val(m, "take_win_tab") == "0" && val(m, "hotkey") == "Ctrl+Alt+K", "merge: the old list without Win+Tab");
      m = merged("hotkey = \nkey_leave = X\n"); check(val(m, "hotkey").empty() && val(m, "key_leave") == "X", "merge: one switched off stays so"); check(IniFile::Merge("\xEF\xBB\xBF" + g_ini.shipped, g_ini.shipped) == g_ini.shipped, "merge: nothing to change"); }
    for (auto &n : kNums) { const float v = (float)atof(g_ini.Default(n.key).c_str()); check(v >= n.lo && v <= n.hi, std::string("default out of range: ") + n.key); const float r = std::round(v / n.step) * n.step; check(std::fabs(r - v) < 1e-4f, std::string("default between two steps: ") + n.key); check(NumText(v, n.step) == NumText((float)atof(NumText(v, n.step).c_str()), n.step) && std::fabs(atof(NumText(v, n.step).c_str()) - v) < 1e-5, std::string("number: ") + n.key); }
    for (auto &k : kKeys) { UINT m = 0, v = 0; const std::string d = g_ini.Default(k.key); const bool ok = ParseKey(d, m, v); check(d.empty() || (ok && KeyText(m, v) == d), std::string("key: ") + k.key + " " + d + " " + KeyText(m, v)); }
    for (UINT v = 1; v < 255; ++v) for (UINT m = 0; m < 16; ++m) { const std::string t = KeyText(m, v); UINT m2 = 0, v2 = 0; if (!t.empty()) check(ParseKey(t, m2, v2) && m2 == m && v2 == v, "round trip: " + t); }
    { IniFile f; f.shipped = g_ini.shipped; f.path = out + L".ini"; auto file = [&](const std::string &t) { HANDLE h = CreateFileW(f.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n; WriteFile(h, t.data(), (DWORD)t.size(), &n, nullptr); CloseHandle(h); f.pending.clear(); f.Load(); }; auto now = [&] { std::string t; IniFile::Read(f.path, t, nullptr); return t; };
      file("\xEF\xBB\xBF# x\r\nenter_ms = 520       # out\r\nkey_up=W\r\n; end"); f.Set("enter_ms", "1500"); f.Set("key_up", ""); check(f.Save() && now() == "\xEF\xBB\xBF# x\r\nenter_ms = 1500      # out\r\nkey_up=\r\n; end", "edit: " + now());
      file("a = 1\nenter_ms = 1 # c\n"); f.Set("enter_ms", "2"); { HANDLE h = CreateFileW(f.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n; const char t[] = "a = 9\nenter_ms = 1 # c\n"; WriteFile(h, t, sizeof t - 1, &n, nullptr); CloseHandle(h); } check(f.Save() && now() == "a = 9\nenter_ms = 2 # c\n", "change made elsewhere kept: " + now());
      file("a = 1\n"); f.Set("pin_x", "0.5"); f.Save(); check(f.Get("pin_x") == "0.5" && now().compare(0, 6, "a = 1\n") == 0, "a new entry: " + now());
      file("hotkey = Win+Tab, Win+Shift+Q, Ctrl+Alt+D  # old\n"); check(f.Get("hotkey") == "Win+Shift+Q" && f.Get("hotkey_spare") == "Ctrl+Alt+D", "old list"); f.Set("hotkey_spare", "Ctrl+Alt+E"); f.Save(); check(f.Get("hotkey") == "Win+Shift+Q" && f.Get("hotkey_spare") == "Ctrl+Alt+E", "old list, edited: " + now()); DeleteFileW(f.path.c_str());
      f.path = out + L".none\\x.ini"; f.pending.clear(); f.Load(); check(f.Get("enter_ms") == f.Default("enter_ms"), "no file: defaults"); f.Set("enter_ms", "1"); check(!f.Save() && !f.pending.empty(), "a failed save is reported and kept"); }
    // Every row in the smallest window and in wider ones, in both languages: the texts, the value and the controls beside one another, and all lines inside.
    { IDWriteFactory *dw = nullptr; Fonts f; int rows = 0; const bool zh = g_zh; if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&dw)) || !f.Create(dw)) check(false, "no fonts"); else for (const bool l : { true, false }) { g_zh = l; Settings w; w.Build();
        std::function<void(Widget &)> each = [&](Widget &v) { if (auto *r = dynamic_cast<Row *>(&v)) for (const float width : { 520.0f, 560.0f, 688.0f, 900.0f }) { Room room; room.fonts = &f; room.spec = &r->layout->spec; room.width = width; const float h = r->layout->Measure(room).h.size; r->rect = { 0, 0, width, h }; r->layout->Arrange(room, r->rect); ++rows;
                const Spec &sp = r->layout->spec; const Card::Text t = r->Wording(f, sp); float left = width - sp.cardPad + sp.cardGap; for (auto &c : r->children) if (c->visible) left = (std::min)(left, c->rect.left); const float end = sp.cardPad + r->words; const std::string who = U(r->text) + ", " + std::to_string((int)width) + " wide: ";
                check(r->words >= 100, who + "no room for the text"); check(end <= (t.hasValue ? t.value.left : left - 11), who + "the text runs into the value or the control"); check(r->High(f, sp, r->words) <= h - 20, who + "a line is cut off"); }
            for (auto &c : v.children) each(*c); };
        each(*w.content); } check(rows > 300, "only " + std::to_string(rows) + " rows looked at"); g_zh = zh; }
    fwprintf(o, L"%d failed, %zu settings\n", bad, known.size()); fclose(o); return bad ? 1 : 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, wchar_t *, int) {
    TrueEnvironment();   // before anything is looked up: environment.h
    EnablePerMonitorDpi(); int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc); std::wstring check; bool asked = false; int page = 0;
    for (int i = 1; i < argc; ++i) { if (!wcscmp(argv[i], L"--check") && i + 1 < argc) check = argv[++i]; else if (!wcscmp(argv[i], L"--asked")) asked = true; else if (!wcscmp(argv[i], L"--page") && i + 1 < argc) page = _wtoi(argv[++i]); }
    if (HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(1), RT_RCDATA)) g_ini.shipped.assign((const char *)LockResource(LoadResource(inst, r)), SizeofResource(inst, r));
    g_ini.path = Dir() + L"DesktopTilt.ini"; g_ini.Load(); if (!check.empty()) return Check(check, inst); g_zh = ZhFor(g_ini.Get("language")); if (g_zh) SetTextLocale(L"zh-CN");
    if (HWND h = FindWindowW(kSettingsClass, nullptr)) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); AllowSetForegroundWindow(pid); PostMessageW(h, WM_APP_RAISE, 0, 0); return 0; }
    // The installed copy: only an administrator may change what is in Program Files. From the tray this
    // is one already, because the program is.
    if (!CanWrite() && !Elevated() && !asked) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); if ((INT_PTR)ShellExecuteW(nullptr, L"runas", exe, (L"--asked --page " + std::to_wstring(page)).c_str(), Dir().c_str(), SW_SHOWNORMAL) > 32) return 0;
        MessageBoxW(nullptr, TR(L"更改设置需要管理员权限。\n\n从 DesktopTilt 的托盘图标打开设置时，无需确认。", L"Administrator permission is needed to change settings.\n\nNo confirmation is needed when you open Settings from the DesktopTilt tray icon."), TR(L"DesktopTilt 设置", L"DesktopTilt Settings"), MB_ICONINFORMATION); return 1;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); int code = 1;
    { for (auto &k : kKeys) if (k.role == Role::Global) g_ours.insert(g_ini.Get(k.key)); Settings w; w.running = Program() != nullptr; w.Build(); if (page) w.nav->Select(page); w.showCommand = SW_HIDE;
      if (w.Create(920, 700, true, nullptr)) { WindowIcon(w.hwnd); ChangeWindowMessageFilterEx(w.hwnd, WM_APP_RAISE, MSGFLT_ALLOW, nullptr); w.Watch(); ShowWindow(w.hwnd, SW_SHOW); SetForegroundWindow(w.hwnd); code = w.Run(); } }
    CoUninitialize(); return code;
}
