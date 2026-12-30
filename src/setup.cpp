// DesktopTiltSetup.exe: installs DesktopTilt for the person who starts it, updates it and removes it.
//
//   (nothing)                the window, not elevated; Install, Update, Reinstall or Uninstall
//   --uninstall              the window that removes it; "Installed apps" in Windows starts it so
//   --silent [--uninstall]   no window. Exit code 0: done; 1223: the prompt was declined; else a Windows error code
//       --no-start           do not start the program afterwards (one that was running is started again anyway)
//       --no-autostart, --autostart   whether signing in starts it; without either an update leaves it as it is
//       --user <SID>         for whom; without it, whoever is at the desktop
//       --dir <path>         where to install it; without it, where it is now (or Program Files\DesktopTilt)
//   --lang zh|en|auto        the language, of this program and in the settings
//   --preview <state>        the window as it looks in that state; nothing in it does anything
//   --do ...                 the part with administrator rights, started by the ones above
//
// The window waits for the elevated part and is told every step; what came of it is the exit code.
#include <micula/micula.h>
#include <micula/image_view.h>
#include <shellapi.h>
#include <thread>
#include "environment.h"
#include "install.h"
#ifdef DESKTOPTILT_RECORDING
#error The installer is for the build without recording.
#endif
using namespace micula;
using inst::Outcome; using inst::Request; using inst::Step;
static constexpr UINT WM_APP_STEP = WM_APP + 31, WM_APP_END = WM_APP + 32, WM_APP_RAISE = WM_APP + 20;

static std::vector<std::wstring> g_args;
static bool Has(const wchar_t *a) { for (auto &x : g_args) if (x == a) return true; return false; }
static std::wstring After(const wchar_t *a) { for (size_t i = 0; i + 1 < g_args.size(); ++i) if (g_args[i] == a) return g_args[i + 1]; return L""; }

static std::wstring Line(const Request &r, HWND tell) { return std::wstring(L"--do ") + (r.uninstall ? L"uninstall" : L"install") + L" --user " + r.sid + (r.logon ? L" --autostart" : L" --no-autostart") + (r.start ? L"" : L" --no-start") + (r.lang.empty() ? L"" : L" --lang " + r.lang) + (r.dir.empty() ? L"" : L" --dir \"" + r.dir + L"\"") + (tell ? L" --window " + std::to_wstring((ULONG_PTR)tell) : L""); }
// Asks for administrator rights and waits. False: it did not start; code says why.
static bool RunElevated(const Request &r, HWND owner, DWORD &code) {
    const std::wstring self = inst::Self(), line = Line(r, owner); SHELLEXECUTEINFOW i{ sizeof i }; i.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI; i.hwnd = owner; i.lpVerb = L"runas"; i.lpFile = self.c_str(); i.lpParameters = line.c_str(); i.nShow = SW_HIDE;
    if (!ShellExecuteExW(&i) || !i.hProcess) { code = GetLastError(); if (!code) code = ERROR_GEN_FAILURE; return false; } WaitForSingleObject(i.hProcess, INFINITE); GetExitCodeProcess(i.hProcess, &code); CloseHandle(i.hProcess); return true;
}
static Outcome Do(const Request &r, const inst::Progress &p) { return r.uninstall ? inst::Uninstall(p) : inst::Install(r, p); }
// ---------------------------------------------------------------- the window

enum class Phase { Ready, Working, Done, Declined, Failed };
struct Blank : Widget {   // zero across: all there is
    float w, h; explicit Blank(float x, float y = 1.0f) : w(x), h(y) {} void Paint(const Painter &) override {} bool Covers(float, float) const override { return false; }
    micula::Want Measure(const Room &) const override { return micula::Want(w > 0 ? Axis::Fixed(w) : Axis::Fill(), Axis::Fixed(h)); }
};
struct Mark : Widget {   // done, or not
    bool ok; std::wstring text; Mark(bool o, std::wstring t) : ok(o), text(std::move(t)) {}
    micula::Want Measure(const Room &r) const override { return micula::Want(Axis::Fill(), Axis::Content((std::max)(20.0f, r.fonts->WrappedHeight(r.fonts->body, text, r.width - 30)))); }
    const wchar_t *AccessibleName() const override { return text.c_str(); } int AccessibleType() const override { return UIA_TextControlTypeId; }
    void Paint(const Painter &p) override { p.Text(ok ? glyph::kCheck : glyph::kWarning, { rect.left, rect.top, rect.left + 20, rect.top + 20 }, p.font->icon, ok ? p.pal->ok : p.pal->bad); p.TextWrapped(text, { rect.left + 30, rect.top, rect.right, rect.bottom }, p.font->body, p.pal->textPrimary); }
};
struct Drives : DropDown {   // as wide as its longest choice, within reason
    using DropDown::DropDown; micula::Want Measure(const Room &r) const override { float w = 0; for (auto &o : options) w = (std::max)(w, std::ceil(r.fonts->Measure(r.fonts->body, o)) + 46.0f); return micula::Want(Axis::Fixed((std::min)(w, 180.0f)), Axis::Fixed(RowH())); }
};
struct Page : Layout {   // the body from the top, the buttons along the bottom
    Want Measure(const Room &) const override { return Want(Axis::Fill(), Axis::Fill()); }
    void Arrange(const Room &, const D2D1_RECT_F &b) override { int i = 0; for (auto &c : host_->children) { if (c->AsLayer()) continue; c->rect = i++ == 0 ? D2D1_RECT_F{ b.left + 28, b.top + 44, b.right - 28, b.bottom - 76 } : D2D1_RECT_F{ b.left + 28, b.bottom - 60, b.right - 28, b.bottom - 28 }; } }
};

struct Setup : Window {
    bool uninstall = false, logon = true, preview = false; Phase phase = Phase::Ready; std::wstring was, lang, sid, installed, folder, folderError; std::vector<inst::Drive> drives; Card *place = nullptr; Label *moves = nullptr; Mark *wrong = nullptr; Outcome out; Step step = Step::None; int steps = 0;
    View *body = nullptr, *foot = nullptr; std::function<void()> primary; std::shared_ptr<const ImagePixels> icon;
    const wchar_t *ClassName() const override { return kSetupClass; }
    const wchar_t *Title() const override { return uninstall ? TR(L"卸载 DesktopTilt", L"Uninstall DesktopTilt") : TR(L"安装 DesktopTilt", L"Install DesktopTilt"); }
    void OnDefaultAction() override { if (primary) primary(); }
    void OnCancel() override { Close(); }

    static const wchar_t *Doing(Step s, bool un) {
        switch (s) {
        case Step::Close: return TR(L"正在关闭 DesktopTilt…", L"Closing DesktopTilt…"); case Step::Files: return TR(L"正在复制文件…", L"Copying files…"); case Step::Task: return un ? TR(L"正在删除计划任务…", L"Removing the scheduled task…") : TR(L"正在创建计划任务…", L"Creating the scheduled task…");
        case Step::Menu: return TR(L"正在更新“开始”菜单…", L"Updating the Start menu…"); case Step::Entry: return TR(L"正在更新已安装的应用列表…", L"Updating the list of installed apps…"); case Step::Start: return TR(L"正在启动 DesktopTilt…", L"Starting DesktopTilt…"); case Step::Remove: return TR(L"正在删除文件…", L"Removing files…");
        default: return TR(L"正在等待管理员确认…", L"Waiting for administrator approval…"); }
    }
    Label *Say(const std::wstring &t, TextRole role = TextRole::Body, bool dim = false) { auto *l = body->Add(new Label(t, role)); l->wrap = true; l->secondary = dim; return l; }
    void Main(const wchar_t *t, std::function<void()> f) { primary = f; foot->Add(new Button(t, ButtonStyle::Accent, std::move(f))); }
    void Other(const wchar_t *t, std::function<void()> f) { foot->Add(new Button(t, ButtonStyle::Standard, std::move(f))); }
    void Show() {
        if (body) content->Remove(body); if (foot) content->Remove(foot); primary = nullptr; place = nullptr; moves = nullptr; wrong = nullptr; body = Add(new View()); foot = Add(new View()); auto *st = new StackLayout(); st->padX = 0; body->SetLayout(st); foot->SetLayout(new RowLayout());
        const bool same = was == L"" DT_VERSION, busy = phase == Phase::Working, done = phase == Phase::Done;
        auto *head = body->Add(new View()); head->SetLayout(new RowLayout()); auto *pic = head->Add(new ImageView(L"", 56, 56)); pic->SetPixels(icon); head->Add(new Blank(6)); auto *names = head->Add(new View()); auto *ns = new StackLayout(); ns->padX = 0; ns->gaps = false; names->SetLayout(ns); names->Add(new Label(L"DesktopTilt", TextRole::Subtitle)); names->Add(new Label(std::wstring(TR(L"版本 ", L"Version ")) + (uninstall && was.size() > 1 ? was : L"" DT_VERSION), TextRole::Caption))->secondary = true;
        body->Add(new Blank(0, 6));
        if (done) {
            body->Add(new Mark(true, uninstall ? TR(L"DesktopTilt 已卸载。", L"DesktopTilt has been uninstalled.") : !was.empty() && !same ? TR(L"DesktopTilt 已更新。", L"DesktopTilt has been updated.") : TR(L"DesktopTilt 已安装。", L"DesktopTilt has been installed.")));
            std::string ini, tab = "1"; if (IniFile::Read(inst::Folder() + L"\\" + inst::kIni, ini, nullptr)) IniFile::Find(IniFile::Lines(ini), "take_win_tab", tab); const bool key = tab != "0";   // not told to somebody who left Win+Tab to Windows
            if (!uninstall && out.byHand) Say(TR(L"计划任务不可用。DesktopTilt 以标准用户权限运行，可从“开始”菜单启动。", L"The scheduled task is unavailable. DesktopTilt runs with standard user permissions and can be started from the Start menu."), TextRole::Body, true);
            else if (!uninstall) Say(out.restarted ? key ? TR(L"程序已重新启动。按 Win+Tab 打开概览；右键单击托盘图标可打开设置。", L"It is running again. Press Win+Tab to open the overview. Right-click the tray icon for settings.") : TR(L"程序已重新启动。右键单击托盘图标可打开设置。", L"It is running again. Right-click the tray icon for settings.") : key ? TR(L"启动后，按 Win+Tab 打开概览；右键单击托盘图标可打开设置。", L"Once started, press Win+Tab to open the overview. Right-click the tray icon for settings.") : TR(L"启动后，右键单击托盘图标可打开设置。", L"Once started, right-click the tray icon for settings."), TextRole::Body, true);
        } else if (uninstall) Say(TR(L"程序和设置将从此电脑中删除。", L"The program and its settings will be removed from this PC."), TextRole::Body, true);
        else Say(was.empty() ? TR(L"按 Win+Tab，桌面后退一步，所有窗口和虚拟桌面一目了然。", L"Press Win+Tab and the desktop steps back to show all your windows and virtual desktops.") : same ? TR(L"已安装此版本。重新安装将保留现有设置。", L"This version is already installed. Reinstalling keeps your settings.") : was == L"?" ? TR(L"将更新已安装的版本，并保留现有设置。", L"The installed version will be updated. Your settings are kept.") : g_zh ? (L"将从 " + was + L" 更新到 " DT_VERSION L"，并保留现有设置。").c_str() : (L"Version " + was + L" will be updated to " DT_VERSION L". Your settings are kept.").c_str(), TextRole::Body, true);
        body->Add(new Blank(0, 4));
        if (!done && !uninstall) { auto *c = body->Add(new Card(TR(L"登录时启动", L"Start at sign-in"), TR(L"以管理员权限运行，无需每次确认", L"Runs as administrator without asking each time"))); auto *t = c->Set(new ToggleSwitch(L"", logon, [this](bool on) { logon = on; })); t->enabled = !busy; }
        if (!done && !uninstall) {   // where: one of the drives, the folder on it is ours to choose
            place = body->Add(new Card(TR(L"安装位置", L"Install location"), folder)); std::vector<std::wstring> names; int at = 0; for (size_t i = 0; i < drives.size(); ++i) { names.push_back(drives[i].name); if (inst::Same(drives[i].place, folder)) at = (int)i; }
            if (drives.size() > 1) { auto *d = place->Set(new Drives(names, at, [this](int i) { folder = drives[i].place; folderError = inst::SameFolder(folder, installed) ? std::wstring() : inst::Refused(folder).why; place->detail = folder; About(); })); d->enabled = !busy; }
        }
        if (phase == Phase::Ready && !uninstall) {
            moves = Say(TR(L"程序和设置将移动到此位置，并从原位置删除。", L"The program and its settings will be moved to this location and removed from the previous one."), TextRole::Caption, true); wrong = body->Add(new Mark(false, folderError)); About();
        }
        if (busy) { body->Add(new Blank(0, 2)); auto *b = body->Add(new ProgressBar()); b->indeterminate = steps == 0; b->value = (std::min)(1.0f, steps / (uninstall ? 5.0f : 7.0f)); Say(Doing(step, uninstall), TextRole::Caption, true); }
        if (phase == Phase::Declined) body->Add(new Mark(false, TR(L"需要管理员权限才能继续。未进行任何更改。", L"Administrator permission is needed to continue. Nothing has been changed.")));
        if (phase == Phase::Failed) body->Add(new Mark(false, inst::Problem(out, uninstall) + (!uninstall && logon && out.failed == Step::Task && (preview || inst::TaskMissing()) ? TR(L"关闭“登录时启动”后可继续安装。", L" To install without the task, turn off Start at sign-in.") : L"")));
        if (!done && !busy && !uninstall && !was.empty()) foot->Add(new Button(TR(L"卸载", L"Uninstall"), ButtonStyle::Standard, [this] { uninstall = true; phase = Phase::Ready; SetWindowTextW(hwnd, Title()); Show(); }));
        foot->Add(new Blank(0));
        if (done) { if (uninstall || out.restarted) Main(TR(L"完成", L"Done"), [this] { Close(); }); else { Main(TR(L"启动 DesktopTilt", L"Start DesktopTilt"), [this] { if (preview) return; const HRESULT hr = inst::StartProgram(); if (SUCCEEDED(hr)) { Close(); return; } out.failed = Step::Start; out.error = hr; phase = Phase::Failed; Show(); }); Other(TR(L"关闭", L"Close"), [this] { Close(); }); } }
        else if (phase == Phase::Failed && out.failed == Step::Start) Main(TR(L"关闭", L"Close"), [this] { Close(); });
        else { Main(busy ? (uninstall ? TR(L"正在卸载", L"Uninstalling") : TR(L"正在安装", L"Installing")) : phase == Phase::Failed || phase == Phase::Declined ? TR(L"重试", L"Try again") : uninstall ? TR(L"卸载", L"Uninstall") : was.empty() ? TR(L"安装", L"Install") : same ? TR(L"重新安装", L"Reinstall") : TR(L"更新", L"Update"), [this] { Go(); }); foot->children.back()->enabled = !busy; if (busy) primary = nullptr; Other(TR(L"取消", L"Cancel"), [this] { Close(); }); foot->children.back()->enabled = !busy; }
        content->InvalidateLayout(); Invalidate();
    }
    void About() {   // under the place: what is wrong with it, or that this moves the program
        if (!moves || !wrong) return; wrong->visible = !folderError.empty(); moves->visible = !wrong->visible && !was.empty() && !inst::Same(inst::CleanFolder(folder), installed); content->InvalidateLayout(); Invalidate();
    }
    void Go() {
        if (preview || phase == Phase::Working) return;
        if (uninstall) { const std::wstring at = inst::RegistryFolder(); inst::SetFolder(at.empty() ? installed : at); }
        else {
            std::wstring p = inst::CleanFolder(folder); inst::Refusal no = inst::Refused(p);   // the part with administrator rights asks again
            if (!no) { p = inst::Canonical(p); no = inst::Refused(p); }
            if (no) { folderError = no.why; Show(); return; }
            folder = p; folderError.clear(); inst::SetFolder(folder);
        }
        phase = Phase::Working; step = Step::None; steps = 0; Show(); Request r; r.uninstall = uninstall; r.logon = logon; r.sid = sid; r.lang = lang; r.dir = inst::Folder();
        const HWND h = hwnd; std::thread([r, h] { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); DWORD code = 0; const bool ran = RunElevated(r, h, code); CoUninitialize(); PostMessageW(h, WM_APP_END, ran, code); }).detach();   // the prompt is waited for elsewhere, so that the window keeps drawing
    }
    bool OnAppMessage(UINT m, WPARAM w, LPARAM l) override {
        if (m == WM_APP_STEP && phase == Phase::Working && w < (WPARAM)Step::Other) { step = (Step)w; ++steps; Show(); return true; }
        if (m == WM_APP_END && phase == Phase::Working) { SetForegroundWindow(hwnd); if (!w && l == ERROR_CANCELLED) phase = Phase::Declined; else { if (w) out = inst::FromCode((DWORD)l); else out = { Step::Other, HRESULT_FROM_WIN32((DWORD)l) }; phase = out.Ok() ? Phase::Done : Phase::Failed; } Show(); return true; }
        if (m == WM_APP_RAISE) { if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); return true; }
        if (m == WM_CLOSE && phase == Phase::Working && !preview) return true;
        return false;
    }
    bool Open() {
        // The largest picture of the icon is a PNG, drawn for this size and larger.
        if (const HRSRC g = FindResourceW(nullptr, MAKEINTRESOURCEW(kAppIcon), RT_GROUP_ICON)) { const int id = LookupIconIdFromDirectoryEx((PBYTE)LockResource(LoadResource(nullptr, g)), TRUE, 256, 256, LR_DEFAULTCOLOR); if (const HRSRC i = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_ICON)) icon = DecodeImageFromMemory(LockResource(LoadResource(nullptr, i)), SizeofResource(nullptr, i)); }
        SetLayout(new Page()); auto b = DefaultCaptionButtons(); b.erase(b.begin() + 1); SetCaptionButtons(b); Show(); if (!Create(480, 464, false, nullptr)) return false; WindowIcon(hwnd); return true;
    }
};

static bool Stage(Setup &s, const std::wstring &n) {   // --preview
    s.preview = true; s.was = L""; const std::wstring now = L"" DT_VERSION; if (n == L"fresh") return true; if (n == L"update") { s.was = L"0.9.0"; return true; } if (n == L"update-old") { s.was = L"?"; return true; } if (n == L"same") { s.was = now; return true; }
    if (n == L"asking") { s.phase = Phase::Working; return true; } if (n == L"working") { s.phase = Phase::Working; s.step = Step::Files; s.steps = 3; return true; } if (n == L"done") { s.phase = Phase::Done; return true; } if (n == L"updated") { s.was = L"0.9.0"; s.phase = Phase::Done; s.out.restarted = true; return true; } if (n == L"by-hand") { s.phase = Phase::Done; s.out.byHand = true; return true; } if (n == L"declined") { s.phase = Phase::Declined; return true; }
    if (n == L"failed") { s.phase = Phase::Failed; s.out = { Step::Files, HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED) }; return true; } if (n == L"failed-task") { s.phase = Phase::Failed; s.out = { Step::Task, E_FAIL }; return true; } if (n == L"failed-start") { s.phase = Phase::Failed; s.out = { Step::Start, HRESULT_FROM_WIN32(ERROR_TIMEOUT) }; return true; }
    s.uninstall = true; s.was = now; if (n == L"uninstall") return true; if (n == L"uninstalling") { s.phase = Phase::Working; s.step = Step::Remove; s.steps = 4; return true; } if (n == L"uninstalled") { s.phase = Phase::Done; return true; } return false;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    TrueEnvironment();   // before anything is looked up: environment.h
    // It runs elevated from wherever it was downloaded to: nothing is ever loaded from there, and the
    // folder that is removed is not the one this stands in.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32); SetCurrentDirectoryW(inst::SystemDir().c_str()); EnablePerMonitorDpi(); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int n = 0; wchar_t **v = CommandLineToArgvW(GetCommandLineW(), &n); for (int i = 1; i < n; ++i) g_args.push_back(v[i]); LocalFree(v);
    // Where: --dir says so; otherwise the place in the uninstall entry, so that an update or the uninstaller
    // finds a copy that was put somewhere else; otherwise Program Files. The uninstaller never takes a folder from
    // the command line: it removes the installed copy.
    { const bool uninstalling = After(L"--do") == L"uninstall" || Has(L"--uninstall"); const std::wstring d = uninstalling ? std::wstring() : After(L"--dir");
      if (!d.empty()) inst::SetFolder(inst::CleanFolder(d)); else if (const std::wstring at = inst::RegistryFolder(); !at.empty()) inst::SetFolder(inst::CleanFolder(at)); }
    std::wstring lang = After(L"--lang"); if (lang != L"zh" && lang != L"en" && lang != L"auto") lang.clear(); { std::string t, l = "auto"; if (IniFile::Read(inst::Folder() + L"\\" + inst::kIni, t, nullptr)) IniFile::Find(IniFile::Lines(t), "language", l); if (!lang.empty()) l = lang == L"zh" ? "zh" : lang == L"en" ? "en" : "auto"; g_zh = ZhFor(l); }
    Request r; r.lang = lang; r.sid = After(L"--user"); if (!inst::IsSid(r.sid)) r.sid = inst::Person(); r.start = !Has(L"--no-start"); r.logon = Has(L"--autostart") || (!Has(L"--no-autostart") && inst::AtLogon()); const std::wstring what = After(L"--do"); r.uninstall = what == L"uninstall" || Has(L"--uninstall"); r.dir = inst::Folder();
    if (!what.empty()) { HWND w = (HWND)(ULONG_PTR)_wcstoui64(After(L"--window").c_str(), nullptr, 10); wchar_t cls[64] = L""; if (w && (!GetClassNameW(w, cls, 64) || wcscmp(cls, kSetupClass))) w = nullptr;   // told to the installer's window only: this part has administrator rights, and whoever started it chose the number
        return (int)inst::Code(!inst::Elevated() ? Outcome{ Step::Files, E_ACCESSDENIED } : Do(r, [w](Step s) { if (w) PostMessageW(w, WM_APP_STEP, (WPARAM)s, 0); })); }
    if (Has(L"--silent")) {
        Outcome o; DWORD code = 0; if (inst::Elevated()) o = Do(r, [](Step) {}); else if (RunElevated(r, nullptr, code)) o = inst::FromCode(code); else o = { Step::Other, HRESULT_FROM_WIN32(code) }; const bool no = !o.Ok() && o.failed == Step::Other && code == ERROR_CANCELLED;
        if (AttachConsole(ATTACH_PARENT_PROCESS)) { const std::wstring t = (no ? std::wstring(TR(L"未获得管理员确认，未进行任何更改。", L"Administrator approval was not given. Nothing has been changed.")) : !o.Ok() ? inst::Problem(o, r.uninstall) : r.uninstall ? std::wstring(TR(L"DesktopTilt 已卸载。", L"DesktopTilt has been uninstalled.")) : std::wstring(TR(L"DesktopTilt 已安装到 ", L"DesktopTilt has been installed to ")) + inst::Folder() + (o.byHand ? TR(L"。计划任务不可用，程序以标准用户权限运行", L". The scheduled task is unavailable; it runs with standard user permissions") : L"")) + L"\r\n"; const HANDLE c = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); DWORD k; WriteConsoleW(c, t.c_str(), (DWORD)t.size(), &k, nullptr); CloseHandle(c); }
        return o.Ok() ? 0 : HRESULT_FACILITY(o.error) == FACILITY_WIN32 && HRESULT_CODE(o.error) ? HRESULT_CODE(o.error) : 1;
    }
    if (HWND h = FindWindowW(kSetupClass, nullptr); h && !Has(L"--preview")) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); AllowSetForegroundWindow(pid); PostMessageW(h, WM_APP_RAISE, 0, 0); return 0; }
    if (g_zh) SetTextLocale(L"zh-CN"); int code = 1; { Setup w; w.was = inst::Installed(); w.uninstall = r.uninstall; w.logon = r.logon; w.sid = r.sid; w.lang = lang; w.folder = inst::Folder(); w.installed = inst::RegistryFolder(); if (w.installed.empty()) w.installed = w.folder; w.drives = inst::Drives({ w.folder, w.installed }); if (Has(L"--preview") && !Stage(w, After(L"--preview"))) return 2; if (w.Open()) { ChangeWindowMessageFilterEx(w.hwnd, WM_APP_RAISE, MSGFLT_ALLOW, nullptr); SetForegroundWindow(w.hwnd); code = w.Run(); } } CoUninitialize(); return code;
}
