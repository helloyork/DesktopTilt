// DesktopTilt - the whole desktop steps back into the scene and returns. See docs\development.md.
//
// Threads: UI (window, hotkeys, tray), render (capture, animation, drawing), worker (window
// list, card textures, window captures), desks (virtual desktops), watchdog (kills the process if the overlay is up and
// something stopped moving).
#include "app.h"
#include "cards.h"
#include "find.h"
#include "lang.h"
#include "shaders.h"
#include "spread.h"
#include <array>
#include <avrt.h>
#include <condition_variable>
#include <d3dcompiler.h>
#include <DirectXPackedVector.h>
#include <deque>
#include <functional>
#include <intrin.h>
#include <magnification.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <shellscalingapi.h>
#include <thread>
#include <utility>
#include <windowsx.h>
#pragma comment(lib, "avrt.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "magnification.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "windowscodecs.lib")

enum { WM_APP_STATE = WM_APP + 1, WM_APP_TRAY, WM_APP_CMD, WM_APP_ESC, WM_APP_PTR, WM_APP_NAV, WM_APP_HOLD, WM_APP_ALT, WM_APP_MENU IF_RECORDING(, WM_APP_REC) };
// The layout chosen in the view, to be kept in the settings file by the UI thread: 0 tilt, 1 grid, -1 nothing to keep. Not a
// window message, which any program could send.
static std::atomic<int> g_layoutSave{-1};
enum { HK_TOGGLE = 1, HK_ESC, HK_LAYOUT, HK_NAV /* and the next seven */ IF_RECORDING(, HK_REC = HK_NAV + 8) };
enum { CMD_TOGGLE = 1, CMD_CLOSE, CMD_LAYOUT, CMD_CLICK, CMD_WHEEL, CMD_ABORT, CMD_DESK, CMD_QUIT, CMD_DESKS, CMD_DESKSYNC, CMD_NAV, CMD_PICK, CMD_STEP, CMD_DESKADD, CMD_DESKDEL, CMD_SIDE, CMD_BACK, CMD_PIN, CMD_DOWN, CMD_DRAGEND, CMD_ALT, CMD_FIND, CMD_MENU, CMD_MENUKEY IF_RECORDING(, CMD_REC), CMD_PARK };
static_assert(WM_APP_CMD == WM_APP_COMMAND && CMD_TOGGLE == kCommandToggle && CMD_QUIT == kCommandQuit);   // the other programs send these
static constexpr bool kWidgets = false;   // the second layout, with cards for a clock, music and volume: only placeholders so far, so not in the first version
static const int kMaxDesks = 16, kSetB = kMaxDesks, kSetPin = kMaxDesks + 1, kSetGone = kMaxDesks + 2, kSets = kMaxDesks + 3;   // card sets: one a desktop, layout B, the pinned column, cards on their way out

static HWND g_hwnd; static HANDLE g_wake; static UINT g_hkMod, g_hkKey;
static std::atomic<bool> g_quit{false}, g_visible{false}, g_closing{false}, g_altView{false}, g_slideKeys{false};
static std::atomic<double> g_renderBeat{0}, g_uiBeat{0}, g_openedAt{0}, g_escUsed{0};   // g_escUsed: when Esc last did something other than close the view
static std::atomic<int> g_mx{-1}, g_my{-1}; static std::atomic<bool> g_hand{false};
static std::atomic<bool> g_over{false}, g_ownPtr{false};   // the mouse is over the view; the view draws the pointer itself
static std::atomic<bool> g_ours{false}, g_held{false};   // the view has been asked for the pointer since it was last taken from another program; a button was pressed on the view and is still down
static std::atomic<int> g_testHangRender{0}, g_testHangUi{0}; static int g_testHold = 0, g_testLose = 0;   // g_testHold: frames held back as Windows does it, 1 until the view is in front, 2 always, 3 now and then. g_testLose: new desktop duplications are lost before their first picture, 1 all of them, n all but every nth
static std::atomic<double> g_injectAt{0}; static bool g_testPlain = false;   // --align: nothing but the desktop
// Which monitor the view opens on: the one with the mouse pointer, or always the primary one (open_on).
static std::atomic<bool> g_atPointer{true};
static POINT OpenAt() { POINT p{}; if (!g_atPointer || !GetCursorPos(&p)) p = {}; return p; }   // the corner of the primary one is 0, 0
static std::atomic<int> g_hold{0};   // tests: 1 stay on the first frame, 2 stay on the last one
struct Cmd { int id; int a, b; double t; };
static std::mutex g_cmdM; static std::deque<Cmd> g_cmds;
static void Post(int id, int a = 0, int b = 0) { { std::lock_guard<std::mutex> l(g_cmdM); g_cmds.push_back({id, a, b, NowMs()}); } SetEvent(g_wake); }
// Windows in the order they were last used, the latest first. The order on screen is not the same: a
// window that is always on top is always first there. Filled by the UI thread.
struct Recent {
    std::mutex m; std::deque<HWND> w; static HWND Root(HWND h) { return h ? GetAncestor(h, GA_ROOTOWNER) : nullptr; }
    void Used(HWND h) { if (!(h = Root(h))) return; std::lock_guard<std::mutex> l(m); w.erase(std::remove(w.begin(), w.end(), h), w.end()); w.push_front(h); if (w.size() > 64) w.pop_back(); }
    void Look() { Used(GetForegroundWindow()); }
    std::deque<HWND> Get() { std::lock_guard<std::mutex> l(m); return w; }
    void Sort(std::vector<WinInfo>& ws) { const auto recent = Get(); auto rank = [&](HWND h) { return std::find(recent.begin(), recent.end(), Root(h)) - recent.begin(); }; std::stable_sort(ws.begin(), ws.end(), [&](const WinInfo& a, const WinInfo& b) { return rank(a.h) < rank(b.h); }); }
};
static Recent g_recent;
#include "desks.h"
#include "alt_switch.h"
#include "narrow.h"
#ifdef DESKTOPTILT_RECORDING
#include "record.h"
static Recorder g_rec;
// What became of a recording, for the notice. It waits here and WM_APP_REC only says "look": any program
// can send a message, so none carries a pointer.
static struct { std::mutex m; std::deque<std::pair<bool, std::wstring>> q; } g_recEnd;
static void RecordingEnded(bool ok, const std::wstring& file) { { std::lock_guard<std::mutex> l(g_recEnd.m); g_recEnd.q.push_back({ok, file}); } PostMessageW(g_hwnd, WM_APP_REC, 0, 0); }
#endif

// ---------------------------------------------------------------- virtual machine
// Whether this is one. It decides nothing by itself: only whether a desktop duplication that is lost at once is taken for the fault of the
// display drivers of some virtual machines (Renderer::Lost). The processor names the hypervisor, at the second place when it passes for
// Hyper-V as well, as KVM does for Windows. Hyper-V itself is no sign: Windows runs on it on real PCs, too. So the names of the maker and of the computer count as well.
static bool InVM() {
    static const bool vm = [] {
        int r[4]{}; __cpuid(r, 1);
        if (r[2] < 0) for (const int leaf : {0x40000000, 0x40000100}) {   // the top bit: there is a hypervisor
            __cpuid(r, leaf); char v[13]{}; memcpy(v, r + 1, 12);
            for (const char* s : {"KVMKVMKVM", "VMwareVMware", "VBoxVBoxVBox", "XenVMMXenVMM", "TCGTCGTCGTCG", "bhyve bhyve", "prl hyperv"}) if (!strncmp(v, s, strlen(s))) return true;
        }
        std::vector<BYTE> b(GetSystemFirmwareTable('RSMB', 0, nullptr, 0)); if (b.size() < 8 || GetSystemFirmwareTable('RSMB', 0, b.data(), (DWORD)b.size()) != b.size()) return false;
        for (size_t i = 8; i + 4 < b.size() && b[i + 1] >= 4;) {   // SMBIOS: a structure of so many bytes, then its texts, each ended by a zero and all of them by another
            const size_t at = i; std::vector<std::string> text; i += b[i + 1]; while (i < b.size() && b[i]) { std::string s; while (i < b.size() && b[i]) s += (char)b[i++]; text.push_back(s); ++i; } i += text.empty() ? 2 : 1;
            if (b[at] == 1 && b[at + 1] > 5) for (const int k : {4, 5}) if (const size_t n = at + k < b.size() ? b[at + k] : 0; n && n <= text.size())   // the computer: its maker and its name
                for (const char* s : {"QEMU", "KVM", "VMware", "VirtualBox", "innotek", "Bochs", "Xen", "HVM domU", "Parallels", "Virtual Machine"}) if (!text[n - 1].compare(0, strlen(s), s)) return true;
        }
        return false;
    }();
    return vm;
}

// ---------------------------------------------------------------- tunables (defaults = DesktopTilt.ini as shipped)
static constexpr float kPlusHalf = 28;   // the button that adds a desktop, half its size
struct Tune {
    float enter, exit, damping, stagger, card, slide, desk, layout;
    float eye, aS, aX, aY, aYaw, bS, bX, bY, bYaw;
    float pinX, pinW, colX, colW, colH, colGap, colYaw, rowY, rowW, rowGap, rowPitch, fakeN;
    float radius, shadow, back, cardAlpha, hdrGain; bool live, exclude; int idleFps, animFps, cardMs, blockFs; bool ownPtr;
    int standby;   // vm_standby: 0 never, 1 once it is needed, 2 always (Renderer::Standby)
    float gScale, gDim, gBlur, gGap, gMin, gBack; bool group, pinDigits, gridDef, placeDef, altIn, altBack, search;   // the grid layout; gridDef: the view opens in it; placeDef: arranged by place
    void Load(const Config& c) {
        enter = c.F("enter_ms", 520, 60, 5000); exit = c.F("exit_ms", 420, 60, 5000); damping = c.F("damping", 1, .4f, 1);
        stagger = c.F("stagger_ms", 38, 0, 500); card = c.F("card_ms", 460, 60, 5000); slide = c.F("card_slide", 200, -2000, 2000);
        desk = c.F("desk_ms", 480, 60, 5000); layout = c.F("layout_ms", 480, 60, 5000);
        eye = c.F("eye_distance", 1.15f, .4f, 10);
        aS = c.F("a_scale", .66f, .2f, 1); aX = c.F("a_x", .39f, 0, 1); aY = c.F("a_y", .435f, 0, 1); aYaw = c.F("a_tilt", 12, -60, 60);
        bS = c.F("b_scale", .70f, .2f, 1); bX = c.F("b_x", .395f, 0, 1); bY = c.F("b_y", .5f, 0, 1); bYaw = c.F("b_tilt", 12, -60, 60);
        pinX = c.F("pin_x", .743f, 0, 1.2f); pinW = c.F("pin_width", 180, 80, 600);
        colX = c.F("column_x", .872f, 0, 1.2f); colW = c.F("column_width", 440, 100, 1200); colH = c.F("column_height", 1200, 200, 1440); colGap = c.F("column_gap", 22, 0, 200); colYaw = c.F("column_tilt", 20, -60, 60);
        rowY = c.F("row_y", .885f, 0, 1.2f); rowW = c.F("row_tile_width", 224, 60, 600); rowGap = c.F("row_gap", 28, 0, 200); rowPitch = c.F("row_tilt", 14, -60, 60);
        radius = c.F("corner_radius", 18, 0, 200); shadow = c.F("shadow", .5f, 0, 1); back = c.F("backdrop", .30f, 0, 1); cardAlpha = c.F("card_opacity", .96f, .1f, 1);
        hdrGain = c.F("hdr_card_gain", 1, .1f, 10); live = c.F("live", 1) != 0; exclude = c.F("exclude_from_capture", 1) != 0;
        gMin = c.F("grid_min_height", 200, 60, 1000); gBack = c.F("grid_backdrop", .04f, 0, 1); gScale = c.F("grid_scale", .8f, .5f, 1); gDim = c.F("grid_dim", .14f, 0, 1); gBlur = c.F("grid_blur", 1, 0, 2); gGap = c.F("grid_gap", 44, 0, 200); gridDef = c.S("layout", "tilt") == "grid"; placeDef = c.S("grid_arrange", "rows") == "place"; altIn = c.F("alt_tab_entrance", 1) != 0; altBack = c.F("alt_tab_backdrop", 1) != 0;
        g_atPointer = c.S("open_on", "pointer") != "primary"; group = c.F("group_windows", 1) != 0; pinDigits = c.F("pin_digits", 1) != 0; search = c.S("keyboard", "navigate") == "search";
        idleFps = (int)c.F("idle_max_fps", 60, 1, 1000); animFps = (int)c.F("anim_max_fps", 0, 0, 360); cardMs = (int)c.F("card_update_ms", 33, 0, 5000); blockFs = (int)c.F("block_fullscreen", 1, 0, 2); ownPtr = c.F("own_pointer", 1) != 0;
        const std::string vm = c.S("vm_standby", "auto"); standby = vm == "1" ? 2 : vm != "0" && InVM() ? 1 : 0;
    }
    // Many desktops: smaller tiles, one row. It keeps room for the button with the plus, which would otherwise reach
    // under the window cards; the desktops are centred, so the same is free on the left.
    Places At(float U, float roof = 0) const { Places p{eye, aS, aX, aYaw, colW, colX, colH, colYaw, pinW, pinX, rowY, rowW}; p.Fit(U, roof); return p; }   // U: how wide the screen is, at a height of 1440
    static_assert(Places::kPlus == 4 * kPlusHalf);
    float TileW(int n, float U) const { return At(U).Tile(U, n, n < kMaxDesks, rowGap); }
    float RowGap(int n, float U) const { return At(U).Gap(U, n, n < kMaxDesks, rowGap); }
    float NameW(int n, float U) const { return At(U).Name(U, n, n < kMaxDesks, rowGap); }
};

// ---------------------------------------------------------------- per-frame statistics
struct FrameRec { double start, cpu, present; float p; UINT id; bool anim, gap; };   // gap: the scene was at rest before this frame
struct StatRec { UINT id, refresh; double sync; };
struct Session {   // one open..hide cycle
    double hotkey = 0, inject = 0, dupReady = 0, captured = 0, firstPresent = 0, shown = 0, winAt = 0, picAt = 0; UINT firstId = 0;   // winAt, picAt: the windows were known; there was a picture of each
    struct Switch { int desk; double start, shell, ready; size_t frame; };
    std::vector<Switch> switches; std::vector<double> grabs;   // tests only, written out after the view is hidden
    std::vector<FrameRec> f; std::vector<StatRec> s; std::vector<float> gpu;
};
static std::mutex g_sessM; static std::vector<Session> g_sessions; static bool g_keepSessions = false, g_bench = false;

// Picture of a desktop that is not on screen: put together from its wallpaper and windows, or, once
// it has been left during this visit, the last thing the screen showed (frozen).
struct Pic { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> srv; ComPtr<ID3D11RenderTargetView> rtv; bool valid = false, frozen = false, stale = false; double t = 0; };
static void Stack(CardSet& v, bool on); static void LayoutSet(CardSet& v, float S, float colH, float gap); static constexpr float kPinGap = 16;   // worker.h; between the cards of the pinned column
struct Menu;   // menu.h
struct CB { float A[4], B[4], D[4], rect[4], uvx[4], col[4], prm[4], scr[4], clip[4], clr[4], work[4]; };

// The screen through GDI, in 8 bits as it looks in SDR. Like a duplication it does not see a window that is hidden from captures.
static bool ScreenBits(const RECT& r, std::vector<uint32_t>& px) {
    const int w = r.right - r.left, h = r.bottom - r.top; if (w <= 0 || h <= 0) return false; BITMAPINFO bi{}; bi.bmiHeader = {sizeof bi.bmiHeader, w, -h, 1, 32, BI_RGB}; void* bits = nullptr;
    const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen); const HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); const HGDIOBJ old = bmp ? SelectObject(dc, bmp) : nullptr;
    const bool ok = bmp && BitBlt(dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY); GdiFlush(); if (ok) { px.assign((uint32_t*)bits, (uint32_t*)bits + size_t(w) * h); for (auto& p : px) p |= 0xFF000000; }
    if (old) SelectObject(dc, old); if (bmp) DeleteObject(bmp); DeleteDC(dc); ReleaseDC(nullptr, screen); return ok;
}

struct Renderer {
    Config cfg; Tune t{};
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGIAdapter1> adapter; ComPtr<IDXGIOutput5> out; DXGI_OUTPUT_DESC1 od{}; LUID devOn{};   // devOn: the adapter the device was made on. dev changes under setM: the worker reads it
    ComPtr<ID3D11VertexShader> vs, vsFull; ComPtr<ID3D11PixelShader> psMain, psExact, psBlur, psBack, psCopy, psTurn IF_RECORDING(, psRec); ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11SamplerState> smp; ComPtr<ID3D11BlendState> blend; ComPtr<ID3D11RasterizerState> rast;
    ComPtr<IDXGISwapChain3> swap; HANDLE frameWait = nullptr; bool mustWait = false; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; int W = 0, H = 0; float D = 1, S = 1;
    ComPtr<IDXGIOutputDuplication> dup; double dupRetry = 0; int echo = 0; double echoT = 0; bool fed = false, fragile = false; int lost = 0, made = 0, swaps = 0; double keepAt = 0;   // fed: dup has given a picture. fragile, lost: see Lost. swaps: how many swap chains there have been
    ComPtr<ID3D11Texture2D> desk; ComPtr<ID3D11ShaderResourceView> deskSrv;
    ComPtr<ID3D11Texture2D> blurT[2]; ComPtr<ID3D11ShaderResourceView> blurS[2]; ComPtr<ID3D11RenderTargetView> blurR[2];
    ComPtr<ID3D11Texture2D> softT[2]; ComPtr<ID3D11ShaderResourceView> softS[2]; ComPtr<ID3D11RenderTargetView> softR[2]; int softW = 1, softH = 1;   // the desktop behind the grid, a quarter of its size
    ComPtr<ID3D11Query> qd[8], q0[8], q1[8]; int qn = 0; bool qbusy[8] = {};
    float white = 1; bool hdr = false, linear = false, fakeLinear = false; double period = 1000.0 / 60; float opacityAll = 1;
    ComPtr<ID3D11Texture2D> bb; ComPtr<ID3D11RenderTargetView> rtv; Pointer ptr[2]; POINT ptrAt{-1, -1}; double ptrMoved = 0;   // arrow, hand; where it was last drawn

    // scene
    Spring main, layoutS, deskS; int layout = 0; bool open = false, closing = false;
    // The two layouts. Tilt: the desktop steps aside, the windows are cards in a column beside it. Grid: the windows themselves
    // leave the desktop and line up in front of it, and it stands behind them out of focus. gridS: how much of the grid there is,
    // 0..1; bareS: the picture behind may lose its windows, they all have cards to be seen as. work: the screen without the taskbar.
    std::atomic<bool> grid{false}; Spring gridS, bareS; RECT work{};
    // joinS: the windows are known, so they can leave the desktop and it can go out of focus behind them: until then it stays
    // as it is, or they would blur with it first. gscroll: more rows than there is room for, and how far down the view is in
    // them (0..gMax); gTop, gBot: the room, screen px from the centre.
    Spring joinS, gscroll; bool joined = false, altShow = false; float gMax = 0, gTop = 0, gBot = 0;
    // The grid is arranged in one of two ways, chosen in the settings: in rows, or by place, each window about where it is on the
    // desktop (spread.h). That is worked out only when something about the windows has changed: spotKey is what it was
    // worked out for, spots what came of it, empty if they had to go in rows after all; spotted: the windows are arranged by it now.
    std::atomic<bool> place{false};
    struct Spot { HWND h; bool pin, home, many; RECT r; float ga; bool operator==(const Spot& o) const { return h == o.h && pin == o.pin && home == o.home && many == o.many && EqualRect(&r, &o.r) && ga == o.ga; } };
    std::vector<Spot> spotKey; std::vector<SpreadBox> spots; int spotDesk = -1; bool spotted = false;
    // Stacks: the windows of one program lie on one another (Card::gn, si). In the column the stack under the mouse, or with the
    // chosen window in it, is spread out towards the middle of the screen: fan is its program, fanNext and fanAt the next one and
    // since when. In the grid a click on a stack opens the second level: level is its program, lv how far that is there, lscroll
    // and lMax its rows, and under is the picture of all that lies behind it, out of focus.
    std::wstring fan, fanNext, level; double fanAt = 0, levelAt = 0, backAt = -1e9; int backN[2] = {}, backDone = 0; int levelDesk = -1; Spring lv, lscroll; float lMax = 0; Pic under;
    // The desktop under the windows, wallpaper and icons, as Windows draws it: what is left where a window has gone. iconAt: where
    // that picture lies on this screen. Until there is one, or if it cannot be had, the wallpaper alone stands in. setM
    std::shared_ptr<WinCap> iconCap; bool iconTried = false; RECT iconAt{}; Spring iconS;
    std::shared_ptr<WinCap> screen; std::atomic<bool> wantScreen{false};   // the whole monitor, captured by the helper: from the first slide on in place of dup (Windows 11). wantScreen: the worker is to start it
    struct Pin { HWND h; DWORD pid; }; std::vector<Pin> pins; int openGen = 0; std::atomic<bool> poke{false};   // setM; poke: the worker changed something on show
    Tex icon[4], num[11];   // close, pin, unpin, add; the digits and a multiplication sign
    HWND navWin = nullptr; bool navPin = false, pickPend = false, pickKey = false; int navAt = -1, pinPend = 0; struct NavKey { int d, kind; }; std::deque<NavKey> navQ; bool byKey = false, holdNav = false, took = false; POINT keyAt{};   // byKey: see Hover. kind: 0 up and down, 1 Tab with Win kept down, 2 left and right
    HWND chosen = nullptr; double chosenAt = -1e9; bool pickLeave = false; int hotBtn = 0;   // chosen with the keyboard
    // The search: query is what has been typed, needle what is looked for of it (setM; the worker reads it). findNew: the best window for it
    // is still to be chosen. findS: the field is there, findA: something is in it. barDirty: it has to be drawn again.
    std::wstring query, needle; bool findNew = false; Spring findS, findA; Tex findBar; Painter barP; int barHits = 0, barAll = 0; bool barDirty = true;
    std::mutex setM; CardSet sets[kSets]; bool setReady[kSets] = {}; int setGen[kSets] = {}; Spring scroll[kSets];
    Tex label[kMaxDesks], wall[kMaxDesks]; Pic pic[kMaxDesks]; Spring tile[kMaxDesks], tileHover[kMaxDesks], tileShade[kMaxDesks], tileHot[kMaxDesks], tileX[kMaxDesks]; float tileDelay[kMaxDesks] = {};   // tileShade: the darkened top while the mouse is on it. tileHot: its cross. tileX: where it is drawn, on its way to its place
    // Dragging a window onto another desktop: drag.h, with the rest of what is said here. press: where the button went down on a card.
    // upDone: letting go of it means nothing any more. drag: the one that is with the mouse now; carries: it, and those that still fly.
    // over: the desktop it would go to. tileDrop: the ring around that one, the last is the plus's. dragAt: where it was last drawn.
    struct Press { HWND h = nullptr; bool pin = false; int x = 0, y = 0; } press; bool upDone = false; std::shared_ptr<Carry> drag; std::vector<std::shared_ptr<Carry>> carries; int over = -1; Spring tileDrop[kMaxDesks + 1]; POINT dragAt{};
    struct Held { Plane pl; float x, y, g, a, fly, lab; };   // g: its size against that in its place; a: how much of it is to be seen; fly: how far it has landed; lab: what is left of its title
    POINT MouseAt() const; bool OnTop(const Card&) const; bool Flying(const Card&) const; Held Hold(const Card&, const Pose& rest, float x, float y, float pw, float py) const; float CarrySize(const Carry&) const; void PressAt(int x, int y); void DragMaybe(int x, int y); int DropAt(const Carry&); void PutBack(const std::shared_ptr<Carry>&, bool reopen);
    void DragEnd(); void DragLog(const char*); bool DropHere(int x, int y); void AimCarry(Carry&) const; void SendMoves(bool all); void DragDue(); void Landing(const std::shared_ptr<Carry>&, double now); bool DragMoving() const; bool StepDrag(float dt); void DragHover(); void DropDrag() { press = {}; upDone = false; drag = nullptr; carries.clear(); over = -1; for (auto& s : tileDrop) s = Spring{}; }
    // The menu of a window: menu.h. Set under setM, the worker fills it. menuGone: since when one is no longer there, after a click. menuEat: the
    // button is down, and what follows is no click on the view.
    std::shared_ptr<Menu> menu; double menuGone = -1e9; bool menuEat = false;
    void MenuOpen(POINT from, POINT to); void MenuClose(); void MenuDue(); void MenuStep(int by); void MenuDo(int row); bool MenuCommand(const Cmd&); void MenuHover(); bool StepMenu(float dt); void MenuDraw();
    // Adding and removing desktops: a button with a plus after the last desktop, and a cross on each tile. What was asked
    // for waits until nothing slides (rmPend, addPend), then goes to the shell (rmSent, until the new list is there).
    // instGen: the list of desktops the scene was last laid out for.
    Spring plus, plusHover, plusX; bool canEdit = false; int hotTile = -1, addPend = 0; std::vector<GUID> rmPend, rmSent; double rmAt = 0; std::atomic<int> instGen{0};
    // curDesk: where the view is going. live: the desktop the captured picture shows, -1 while a
    // switch is under way and it could be either.
    std::vector<DeskInfo> desks; int deskN = 1, curDesk = 0, backDesk = 0, swSeq = 0; std::atomic<int> live{0}; double swT = 0; HWND selected = nullptr; std::shared_ptr<Card> selCard;
    double last = 0, carry = 0, lastRender = 0; Session sess; bool dirty = false; std::wstring dumpNext;
    double animNext = 0; HANDLE paceTimer = nullptr;   // anim_max_fps: when the next animated frame is to be seen, 0 when nothing holds it back

    // ---- setup
    // What Windows composes the desktop of this monitor in. linear: advanced color is on, that is FP16 scRGB; with HDR, and also
    // without it when Windows manages colors by itself ("Automatically manage color for apps"), which DXGI reports as plain SDR.
    // white: what SDR white is there with HDR on.
    struct Color { bool linear = false; float white = 1; };
    static Color ColorOf(const wchar_t* name) {
        UINT32 np = 0, nm = 0; if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return {};
        std::vector<DISPLAYCONFIG_PATH_INFO> p(np); std::vector<DISPLAYCONFIG_MODE_INFO> m(nm);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p.data(), &nm, m.data(), nullptr)) return {};
        for (UINT32 i = 0; i < np; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME s{}; s.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof s, p[i].sourceInfo.adapterId, p[i].sourceInfo.id};
            if (DisplayConfigGetDeviceInfo(&s.header) || _wcsicmp(s.viewGdiDeviceName, name)) continue;
            Color c; DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO a{}; a.header = {DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof a, p[i].targetInfo.adapterId, p[i].targetInfo.id};
            if (!DisplayConfigGetDeviceInfo(&a.header)) c.linear = a.advancedColorEnabled;
            DISPLAYCONFIG_SDR_WHITE_LEVEL w{}; w.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof w, p[i].targetInfo.adapterId, p[i].targetInfo.id};
            if (!DisplayConfigGetDeviceInfo(&w.header) && w.SDRWhiteLevel) c.white = w.SDRWhiteLevel / 1000.f;
            return c;
        }
        return {};
    }
    // The view is on one monitor, and stays there while it is up. at: a point on it. mon: where it lies, as of the last opening; the worker
    // reads it (setM), and what it tells of the windows is counted from its corner, as everything in the scene.
    POINT at{}; RECT mon{}; UINT ptrDpi = 0; int ptrSize = 0; std::wstring ptrFile[2], onLast;
    bool FindOutput() { return FindOutput(at) || FindOutput(POINT{}); }   // it may have gone since: the primary one
    bool FindOutput(POINT p) {
        ComPtr<IDXGIFactory1> f; if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return false; ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; ++i) { ComPtr<IDXGIOutput> o;
            for (UINT j = 0; a->EnumOutputs(j, &o) == S_OK; ++j) { ComPtr<IDXGIOutput6> o6; if (FAILED(o.As(&o6))) continue; DXGI_OUTPUT_DESC1 d; o6->GetDesc1(&d);
                if (d.AttachedToDesktop && PtInRect(&d.DesktopCoordinates, p)) { adapter = a; o.As(&out); od = d; return true; } } }
        return false;
    }
    bool Init() {
        if (!dev) at = OpenAt(); if (!FindOutput()) { Log(L"no output"); return false; } mon = od.DesktopCoordinates;
        HRESULT hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
        if (FAILED(hr)) { Log(L"D3D11CreateDevice 0x%08X", hr); return false; }
        { DXGI_ADAPTER_DESC1 ad{}; adapter->GetDesc1(&ad); devOn = ad.AdapterLuid; Log(L"device on %ls", ad.Description); }
        ComPtr<ID3D11Multithread> mt; if (SUCCEEDED(ctx.As(&mt))) mt->SetMultithreadProtected(TRUE);   // capture pools share the device
        ComPtr<IDXGIDevice1> d1; dev.As(&d1); d1->SetGPUThreadPriority(5);
        auto comp = [&](const char* e, const char* p) { ComPtr<ID3DBlob> b, m; if (FAILED(D3DCompile(kShader, sizeof kShader - 1, "DesktopTilt", nullptr, nullptr, e, p, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &m))) Log(L"shader %hs: %hs", e, m ? (char*)m->GetBufferPointer() : "?"); return b; };
        auto V = [&](const char* e, ComPtr<ID3D11VertexShader>& o) { auto b = comp(e, "vs_5_0"); return b && SUCCEEDED(dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o)); };
        auto P = [&](const char* e, ComPtr<ID3D11PixelShader>& o) { auto b = comp(e, "ps_5_0"); return b && SUCCEEDED(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o)); };
        if (!V("vs", vs) || !V("vsFull", vsFull) || !P("ps", psMain) || !P("psExact", psExact) || !P("psBlur", psBlur) || !P("psBack", psBack) || !P("psCopy", psCopy) || !P("psTurn", psTurn) IF_RECORDING(|| !P("psRec", psRec))) return false;
        CD3D11_BUFFER_DESC bd(sizeof(CB), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE); dev->CreateBuffer(&bd, nullptr, &cb);
        CD3D11_SAMPLER_DESC s(D3D11_DEFAULT); s.Filter = D3D11_FILTER_ANISOTROPIC; s.MaxAnisotropy = 8; dev->CreateSamplerState(&s, &smp);
        CD3D11_BLEND_DESC b(D3D11_DEFAULT); auto& r = b.RenderTarget[0]; r.BlendEnable = TRUE; r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; dev->CreateBlendState(&b, &blend);
        CD3D11_RASTERIZER_DESC rd(D3D11_DEFAULT); rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE; dev->CreateRasterizerState(&rd, &rast);
        for (int i = 0; i < 8; ++i) { D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT}; dev->CreateQuery(&q, &qd[i]); q.Query = D3D11_QUERY_TIMESTAMP; dev->CreateQuery(&q, &q0[i]); dev->CreateQuery(&q, &q1[i]); }
        for (int i = 0; i < 2; ++i) { CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_R16G16B16A16_FLOAT, 160, 90, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); dev->CreateTexture2D(&td, nullptr, &blurT[i]); dev->CreateShaderResourceView(blurT[i].Get(), nullptr, &blurS[i]); dev->CreateRenderTargetView(blurT[i].Get(), nullptr, &blurR[i]); }
        Pointers(); return true;
    }
    void Pointers() {   // as large as the system draws it on this monitor
        UINT dpi = 96, y = 96; GetDpiForMonitor(od.Monitor, MDT_EFFECTIVE_DPI, &dpi, &y); ptrDpi = dpi;
        const int size = PointerSize(dpi); std::wstring a = PointerFile(L"Arrow"), b = PointerFile(L"Hand"); if (ptr[0].srv && size == ptrSize && a == ptrFile[0] && b == ptrFile[1]) return;   // it may have been changed in Settings since the last time
        ptrSize = size; ptrFile[0] = std::move(a); ptrFile[1] = std::move(b); ptr[0] = ptr[1] = Pointer{}; if (!LoadPointer(dev.Get(), ptrFile[0], IDC_ARROW, size, ptr[0]) || !LoadPointer(dev.Get(), ptrFile[1], IDC_HAND, size, ptr[1])) { Log(L"pointer pictures unavailable: using the system pointer"); ptr[0] = Pointer{}; }
    }
    // ---- another graphics adapter. A monitor can only be captured with a device on the adapter it is plugged
    // into, and that changes while the program runs: the view opens on another monitor, a laptop hands its screen from one
    // adapter to the other, a dock comes or goes. Everything made with the old device goes
    // with it. The worker sees the new one on its next round and draws its part again (worker.h).
    bool OnAdapter() const { DXGI_ADAPTER_DESC1 d{}; return SUCCEEDED(adapter->GetDesc1(&d)) && d.AdapterLuid.LowPart == devOn.LowPart && d.AdapterLuid.HighPart == devOn.HighPart; }
    void DropDevice() {   // setM held
        dup.Reset(); rtv.Reset(); bb.Reset(); swap.Reset(); if (frameWait) CloseHandle(frameWait); frameWait = nullptr; mustWait = false; desk.Reset(); deskSrv.Reset(); under = Pic{}; for (auto& p : pic) p = Pic{};
        for (int i = 0; i < 2; ++i) { blurT[i].Reset(); blurS[i].Reset(); blurR[i].Reset(); softT[i].Reset(); softS[i].Reset(); softR[i].Reset(); ptr[i] = Pointer{}; } theirs = Pointer{}; theirsIs = nullptr; psCopy.Reset(); for (int i = 0; i < 8; ++i) { qd[i].Reset(); q0[i].Reset(); q1[i].Reset(); qbusy[i] = false; }
        vs.Reset(); vsFull.Reset(); psMain.Reset(); psExact.Reset(); psBlur.Reset(); psBack.Reset(); psTurn.Reset(); cb.Reset(); smp.Reset(); blend.Reset(); rast.Reset(); IF_RECORDING(psRec.Reset(); recT.Reset(); recR.Reset(); sysPtr.clear();)
        DropSets(true); selCard = nullptr; menu = nullptr; for (auto& i : icon) i = Tex{}; for (auto& i : num) i = Tex{}; for (int i = 0; i < kMaxDesks; ++i) label[i] = wall[i] = Tex{};
        findBar = Tex{}; barDirty = true;
        if (ctx) { ctx->ClearState(); ctx->Flush(); } ctx.Reset(); dev.Reset();   // the window can have one swap chain only: the old one has to be gone before the next is made
    }
    bool NewDevice() {   // render thread, the view not up
        Log(L"making the device again: %ls", !dev ? L"there is none" : OnAdapter() ? L"asked for by a test" : L"this monitor is on another graphics adapter"); bool ok;
        { std::lock_guard<std::mutex> l(setM); DropDevice(); ok = Init(); if (!ok) DropDevice(); }   // without one, the next opening tries again
        if (dropWindows) dropWindows(); return ok;
    }
    bool EnsureSwap(DXGI_FORMAT f, int w, int h) {   // f: what the desktop is composed in
        if (rtv && f == fmt && w == W && h == H) return true;
        rtv.Reset(); bb.Reset(); IF_RECORDING(recT.Reset(); recR.Reset();) under = Pic{}; for (auto& p : pic) p = Pic{}; if (frameWait) CloseHandle(frameWait); frameWait = nullptr; swap.Reset(); ctx->ClearState(); ctx->Flush();
        fmt = f; W = w; H = h; S = H / 1440.f; const bool f16 = f == DXGI_FORMAT_R16G16B16A16_FLOAT;
        ComPtr<IDXGIFactory2> fac; adapter->GetParent(IID_PPV_ARGS(&fac)); DXGI_SWAP_CHAIN_DESC1 sd{}; sd.Width = W; sd.Height = H; sd.Format = f16 ? f : DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
        // Two frames may be queued while the compositor still owns the previous buffer.
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT; sd.BufferCount = 4; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE; sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        ComPtr<IDXGISwapChain1> s1; HRESULT hr = fac->CreateSwapChainForHwnd(dev.Get(), g_hwnd, &sd, nullptr, nullptr, &s1); if (FAILED(hr)) { Log(L"swap chain 0x%08X", hr); return false; }
        fac->MakeWindowAssociation(g_hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); s1.As(&swap); ++swaps;
        CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
        if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&bb))) || FAILED(dev->CreateRenderTargetView(bb.Get(), &rd, &rtv))) return false;
        swap->SetColorSpace1(f16 ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
        swap->SetMaximumFrameLatency(queued = 1); frameWait = swap->GetFrameLatencyWaitableObject(); mustWait = true;
        CD3D11_TEXTURE2D_DESC td(f16 ? f : DXGI_FORMAT_B8G8R8A8_TYPELESS, W, H, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        desk.Reset(); deskSrv.Reset(); dev->CreateTexture2D(&td, nullptr, &desk);
        CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? f : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1); hr = dev->CreateShaderResourceView(desk.Get(), &vd, &deskSrv);
        softW = std::max(1, W / 4); softH = std::max(1, H / 4); for (int i = 0; i < 2; ++i) { softT[i].Reset(); softS[i].Reset(); softR[i].Reset(); CD3D11_TEXTURE2D_DESC st(DXGI_FORMAT_R16G16B16A16_FLOAT, softW, softH, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); dev->CreateTexture2D(&st, nullptr, &softT[i]); dev->CreateShaderResourceView(softT[i].Get(), nullptr, &softS[i]); dev->CreateRenderTargetView(softT[i].Get(), nullptr, &softR[i]); }
        Log(L"output %dx%d desktop format %d hdr %d", W, H, (int)f, od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020); return SUCCEEDED(hr);
    }
    // How many frames may wait to be seen: two while the shell is busy with a switch or a restore, so that one late frame is not noticed.
    // One otherwise, or everything, the mouse pointer too, would be seen a refresh later.
    // Asking for one more lets one more wait begin at once; asking for less does not take that back, so it is waited for here. If not, every
    // time would add a frame, for as long as the program runs.
    UINT queued = 1;
    void Queue(UINT n) {
        if (n == queued || !swap) return; if (n < queued && frameWait && WaitForSingleObject(frameWait, 100) != WAIT_OBJECT_0) return;   // the next time
        swap->SetMaximumFrameLatency(queued = n);
    }
    // ---- capture
    bool OpenDup() {
        // Not while the view is up or a recording runs: both stay on their monitor, and end if that needs another device; the next opening makes it.
        const bool busy = open IF_RECORDING(|| g_rec.Busy()); if (!busy) at = OpenAt();
        dup.Reset(); ComPtr<IDXGIFactory1> f; adapter->GetParent(IID_PPV_ARGS(&f)); if (!f->IsCurrent() || !PtInRect(&od.DesktopCoordinates, at)) FindOutput();
        if (!dev || !OnAdapter() || (!busy && cfg.F("test_new_device", 0) != 0)) {   // tests: a new device on every opening
            if (busy) { Log(L"this monitor is on another graphics adapter"); IF_RECORDING(g_rec.Stop();) if (open) Post(CMD_ABORT); return false; }
            if (!NewDevice()) return false;
        }
        ComPtr<IDXGIOutput6> o6; out.As(&o6); if (o6) o6->GetDesc1(&od);
        const DXGI_FORMAT fm[] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM}; const int force = (int)cfg.F("force_format", 0);   // tests: 8 or 16
        // Windows converts the format and never the encoding. A desktop composed in FP16 is linear, and asked for in 8 bits it stays
        // that: far too dark. One composed in 8 bits is gamma encoded, and in FP16 it stays that: so 8 bits only.
        const Color c = ColorOf(od.DeviceName); const bool isHdr = od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020, sdr = force ? force == 8 : !isHdr && !c.linear; fakeLinear = force == 16 && !isHdr && !c.linear;
        // Turned on or off while the view is up: what is drawn already was made for the other state.
        const float wh = isHdr ? c.white : 1.f; if (isHdr != hdr || c.linear != linear || wh != white) { Log(L"color: hdr %d, linear %d, SDR white %.2f", isHdr, c.linear, wh); if (open) Post(CMD_ABORT); }
        hdr = isHdr; linear = c.linear; white = wh;
        HRESULT hr = out->DuplicateOutput1(dev.Get(), 0, sdr || force ? 1 : 2, sdr ? fm + 1 : fm, &dup);
        if (FAILED(hr)) { if (hr != noDup) Log(L"DuplicateOutput1 0x%08X", hr); if (Standby()) noDup = hr; return false; } noDup = S_OK;
        DXGI_OUTDUPL_DESC d; dup->GetDesc(&d); dupW = (int)d.ModeDesc.Width; dupH = (int)d.ModeDesc.Height; const auto r = d.ModeDesc.RefreshRate; if (r.Numerator && r.Denominator) period = 1000.0 * r.Denominator / r.Numerator;
        echo = 0; fed = false; ++made; return true;
    }
    int dupW = 0, dupH = 0; HRESULT noDup = S_OK;   // noDup: why there was none the last time; on standby it is tried again and again, and logged once
    enum { CAP_NONE, CAP_ECHO, CAP_NEW, CAP_LOST };
    std::shared_ptr<WinCap> Monitor() { std::lock_guard<std::mutex> l(setM); return screen; }
    int Capture(DWORD timeout, bool first, double after = 0) {
        // After a slide, get the composited desktop without forcing duplication on each Present.
        if (!dup && open IF_RECORDING(&& !g_rec.Busy())) {
            auto cap = Monitor();
            if (cap && cap->MonitorActive(g_wake, timeout, rested)) {
                if (cap->Update(dev.Get(), ctx.Get(), after)) {
                    if (g_keepSessions) sess.grabs.push_back(NowMs());
                    return CAP_NEW;
                }
                if (!after || deskS.x != curDesk || NowMs() - after < 160) return CAP_NONE;   // the first monitor frame can arrive after a short slide
            }
            if (cap) cap->Pause();   // let duplication take over
        }
        if (!dup) { if (NowMs() < dupRetry) return CAP_LOST; if (!OpenDup()) { dupRetry = NowMs() + 200; return CAP_LOST; } }
        DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> r; HRESULT hr = dup->AcquireNextFrame(timeout, &fi, &r);
        if (g_testLose && !fed && hr == S_OK && fi.LastPresentTime.QuadPart && (g_testLose == 1 || made % g_testLose)) { dup->ReleaseFrame(); hr = DXGI_ERROR_ACCESS_LOST; }
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return CAP_NONE; if (FAILED(hr)) { if (lost < 10) Log(L"desktop duplication lost 0x%08X", hr); dup.Reset(); dupRetry = NowMs() + (t.standby && !fed ? Lost() : 50); return CAP_LOST; }
        int res = CAP_NONE; if (fi.LastMouseUpdateTime.QuadPart) ++(fi.PointerPosition.Visible ? ptrApart : ptrBaked);
        // The very first frame may carry news of the mouse only. Its picture is black; the desktop follows.
        if (fi.LastPresentTime.QuadPart) {
            ComPtr<ID3D11Texture2D> src; r.As(&src); D3D11_TEXTURE2D_DESC sd; src->GetDesc(&sd); const int pw = (int)sd.Width, ph = (int)sd.Height; const bool turned = od.Rotation > DXGI_MODE_ROTATION_IDENTITY; if (od.Rotation == DXGI_MODE_ROTATION_ROTATE90 || od.Rotation == DXGI_MODE_ROTATION_ROTATE270) std::swap(sd.Width, sd.Height);   // pw, ph: as the panel has it; from here on, as one looks at it
            if (first) { if (!EnsureSwap(sd.Format, sd.Width, sd.Height)) { dup->ReleaseFrame(); return CAP_LOST; } }
            else if (sd.Format != fmt || (int)sd.Width != W || (int)sd.Height != H) { dup->ReleaseFrame(); if (open) Post(CMD_ABORT); else { dup.Reset(); IF_RECORDING(g_rec.Stop();) } return CAP_LOST; }
            // Every Present of ours makes DWM recompose and hands us a frame marked dirty all over.
            // Counting those as news would keep the scene rendering forever, so they are matched
            // against our own presents.
            bool full = true; if (fi.TotalMetadataBufferSize) { RECT rc[16]; UINT n = 0; if (SUCCEEDED(dup->GetFrameDirtyRects(sizeof rc, rc, &n))) full = n >= sizeof(RECT) && rc[0].left <= 0 && rc[0].top <= 0 && rc[0].right >= pw && rc[0].bottom >= ph; else full = false; }
            if (echo && NowMs() - echoT > 4 * period + 20) echo = 0;
            res = full && echo > 0 && fi.AccumulatedFrames <= 1 ? CAP_ECHO : CAP_NEW; if (full && echo > 0) --echo;
            if (g_keepSessions) sess.grabs.push_back(NowMs());
            if (turned) Turn(src.Get()); else ctx->CopySubresourceRegion(desk.Get(), 0, 0, 0, 0, src.Get(), 0, nullptr); ctx->GenerateMips(deskSrv.Get()); if (lost) Log(L"a desktop duplication lasts, after %d that were lost", lost); fed = true; lost = 0;
        }
        dup->ReleaseFrame(); return res;
    }
    // Copies the captured picture upright. As plain numbers, so nothing of it changes.
    void Turn(ID3D11Texture2D* src) {
        const bool f16 = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT; CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM); ComPtr<ID3D11RenderTargetView> r; ComPtr<ID3D11ShaderResourceView> s; HRESULT hr = dev->CreateRenderTargetView(desk.Get(), &rd, &r); if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(src, nullptr, &s); if (FAILED(hr)) { Log(L"cannot turn the desktop picture 0x%08X", hr); return; }
        ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView* o = r.Get(); ctx->OMSetRenderTargets(1, &o, nullptr); D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(nullptr, nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); CB k{}; k.prm[0] = (float)od.Rotation; SetCB(k); Bind(vsFull.Get(), psTurn.Get(), s.Get()); ctx->Draw(3, 0); ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(0, nullptr, nullptr);
    }
    // The first frame is about the mouse only, and the picture comes with the next one.
    int FirstPicture() { int r = CAP_NONE; for (int i = 0; i < 10 && r != CAP_NEW && r != CAP_ECHO; ++i) if ((r = Capture(50, true)) == CAP_LOST) break; return r; }
    // ---- on standby. The display drivers of some virtual machines lose most new duplications before they give a picture, and those that do give one
    // last (#24). Where that is seen, the one that lasts is kept while the view is not up; without one the view opens on a still picture and
    // goes live when one lasts. Nobody else pays for it: it takes graphics memory, and a look every half second.
    bool Standby() const { return t.live && (t.standby == 2 || (t.standby == 1 && fragile)); }
    // One more lost before its first picture; how long to wait before the next. Not one after the other: the system pointer blinks with each of them.
    bool Scarce() const { return Standby() || (t.standby && lost && !dup); }   // a slide gives the duplication up for the capture of the monitor (SwitchTo): not where the next one may be lost
    double Lost() {
        if (++lost == 3 && !fragile) { fragile = true; if (t.standby == 1) Log(L"new desktop duplications are lost: one that lasts is kept on standby from now on"); } else if (lost == 10) Log(L"10 in a row: trying once a minute, and at every opening");
        return lost < 4 ? 250 : lost < 10 || open ? 2000 : 60000;
    }
    // Whether the one on standby still shows what the view is to open on: the display with the pointer, in the colors it has now.
    bool Fits(bool colors) {
        const bool busy = open IF_RECORDING(|| g_rec.Busy()); if (!busy) at = OpenAt(); ComPtr<IDXGIFactory1> f; adapter->GetParent(IID_PPV_ARGS(&f)); if (!f->IsCurrent() || !PtInRect(&od.DesktopCoordinates, at)) return false; if (!colors) return true;
        ComPtr<IDXGIOutput6> o6; DXGI_OUTPUT_DESC1 d = od; out.As(&o6); if (o6) o6->GetDesc1(&d); const Color c = ColorOf(od.DeviceName); const bool isHdr = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
        return isHdr == hdr && c.linear == linear && (isHdr ? c.white : 1.f) == white && (busy || cfg.F("test_new_device", 0) == 0);
    }
    // Its frames are taken now and then, and their pictures kept: on a still desktop no other comes, and the next opening needs the last one.
    void Keep() {
        if (dup && !Fits(false)) dup.Reset(); if (dup) Capture(0, true); else if (NowMs() >= dupRetry) Warm();
        keepAt = dup ? NowMs() + 500 : std::max(dupRetry, NowMs() + 15);
    }
    // The desktop through GDI, which works all the same: for an opening without a duplication, and when another desktop has come since. It is put
    // in what Windows composes the desktop in, so that the pictures of a duplication fit in later.
    bool Still() {
        if (!dev) return false; const RECT rc = od.DesktopCoordinates; const int w = rc.right - rc.left, h = rc.bottom - rc.top; const bool f16 = hdr || linear || fakeLinear; const DXGI_FORMAT f = f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
        if (w <= 0 || h <= 0 || (open && (!swap || f != fmt || w != W || h != H)) || !EnsureSwap(f, w, h)) return false;
        std::vector<uint32_t> bits; if (!ScreenBits(rc, bits)) return false;
        if (!f16) ctx->UpdateSubresource(desk.Get(), 0, nullptr, bits.data(), w * 4, 0);
        else {
            using namespace DirectX::PackedVector; HALF v[256]; for (int i = 0; i < 256; ++i) { const float x = i / 255.f; v[i] = XMConvertFloatToHalf(fakeLinear ? x : (x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f)) * white); }
            std::vector<HALF> px(bits.size() * 4); HALF* o = px.data(); for (const uint32_t p : bits) { *o++ = v[p >> 16 & 255]; *o++ = v[p >> 8 & 255]; *o++ = v[p & 255]; *o++ = 0x3C00; } ctx->UpdateSubresource(desk.Get(), 0, nullptr, px.data(), w * 8, 0);
        }
        ctx->GenerateMips(deskSrv.Get()); return true;
    }
    void Restill() { if (t.standby && t.live && !dup && !Monitor()) Still(); }   // another desktop is on the screen, and there is no live picture of it
    // ---- drawing
    void Bind(ID3D11VertexShader* v, ID3D11PixelShader* p, ID3D11ShaderResourceView* s) { ctx->VSSetShader(v, nullptr, 0); ctx->PSSetShader(p, nullptr, 0); ctx->PSSetShaderResources(0, 1, &s); }
    void SetCB(const CB& k) { D3D11_MAPPED_SUBRESOURCE m; if (SUCCEEDED(ctx->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &k, sizeof k); ctx->Unmap(cb.Get(), 0); } }
    float roof = 0;   // while the cards are drawn: how much of the field of the search is there. As much of what reaches up to it is gone
    CB Base(const Plane& p, float x, float y, float hw, float hh, float r, float pad, int mode) {
        CB k{}; memcpy(k.A, p.a, 16); memcpy(k.B, p.b, 16); memcpy(k.D, p.c, 16); k.rect[0] = x; k.rect[1] = y; k.rect[2] = hw; k.rect[3] = hh; k.uvx[0] = k.uvx[1] = 1;
        k.col[0] = k.col[1] = k.col[2] = k.col[3] = 1; k.prm[0] = r; k.prm[1] = pad; k.prm[2] = (float)mode; k.scr[0] = white; k.scr[1] = (float)W; k.scr[2] = (float)H; k.clr[1] = roof; k.clr[2] = (kRoof - 14) * S; k.clr[3] = kRoof * S; return k;
    }
    void Quad(const CB& k, ID3D11ShaderResourceView* s) { if (k.col[3] <= .001f) return; SetCB(k); ctx->PSSetShaderResources(0, 1, &s); ctx->Draw(4, 0); }
    void Shadow(const Plane& p, float x, float y, float hw, float hh, float r, float blur, float dy, float a) { CB k = Base(p, x, y + dy, hw, hh, std::min(r + blur * .5f, std::min(hw, hh)), blur, 2); k.prm[3] = blur; k.col[3] = a; Quad(k, nullptr); }
    void Picture(const Plane& p, float x, float y, float hw, float hh, float r, float a, ID3D11ShaderResourceView* s, bool ui, float hi = 0, float gain = 1) { CB k = Base(p, x, y, hw, hh, r, 2, ui ? 1 : 0); k.col[0] = k.col[1] = k.col[2] = gain; k.col[3] = a; k.prm[3] = hi; Quad(k, s); }
    void Ring(const Plane& p, float x, float y, float hw, float hh, float r, float wd, float a, float cr = .30f, float cg = .62f, float cbv = 1.f) { CB k = Base(p, x, y, hw, hh, r, wd + 3, 3); k.prm[3] = wd; k.col[0] = cr; k.col[1] = cg; k.col[2] = cbv; k.col[3] = a; Quad(k, nullptr); }
    // Every button of the view looks like this: only its icon, and once the mouse is on it (hot, 0..1) a ground
    // behind it, red for what closes something. h, ih: half the size of the button and of the icon.
    void Face(const Plane& p, float x, float y, float h, float ih, float r, int ic, float hot, float a, float rest = .8f) {   // rest: how strong the icon is without the mouse
        if (hot > .001f) { CB k = Base(p, x, y, h, h, r, 2, 5); if (ic == 0) { k.col[0] = .55f; k.col[1] = .03f; k.col[2] = .02f; } k.col[3] = a * hot * (ic == 0 ? 1 : .15f); Quad(k, nullptr); }
        if (auto* s = icon[ic].srv.Get()) { CB k = Base(p, x, y, ih, ih, 0, 0, 4); k.col[3] = a * (rest + (1 - rest) * hot); Quad(k, s); }
    }
    // What is to be seen of the others in a closed stack: a plain card without a picture or a line around it. back: 1 next to the front one, 2 behind that.
    void Plate(const Plane& p, float x, float y, float hw, float hh, float r, int back, float a) { CB k = Base(p, x, y, hw, hh, r, 2, 5); const float l = back < 2 ? .046f : .026f; k.col[0] = l * .92f; k.col[1] = l; k.col[2] = l * 1.22f; k.col[3] = a; Quad(k, nullptr); }
    // A small label on a card, x, y its centre: the key of a pinned window, or how many windows a stack has ("x4").
    void Badge(const Plane& p, float x, float y, int n, bool many, float a) {
        if (a <= .01f) return; int c[4], k = 0; if (many) { c[k++] = 10; if (n > 9) c[k++] = std::min(n, 99) / 10; } c[k++] = n % 10; const float step = 9.5f * S, hw = std::max(12.f, 6.5f + 4.75f * k) * S, hh = 12 * S;
        { CB b = Base(p, x, y, hw, hh, many ? hh : 6 * S, 2, 5); b.col[0] = b.col[1] = b.col[2] = .012f; b.col[3] = .82f * a; Quad(b, nullptr); } Ring(p, x, y, hw, hh, many ? hh : 6 * S, 1 * S, .16f * a, 1, 1, 1);
        for (int i = 0; i < k; ++i) if (auto* s = num[c[i]].srv.Get()) { CB b = Base(p, x + (i - (k - 1) * .5f) * step, y, 9 * S, 12 * S, 0, 0, 4); b.col[3] = .96f * a; Quad(b, s); }
    }
    // The second level of the grid: what has been drawn so far, out of focus and darker, over itself. a: how much, 0..1.
    void Veil(ID3D11Texture2D* bb, ID3D11RenderTargetView* r, float a) {
        if (!EnsurePic(under)) return; ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(0, nullptr, nullptr); ctx->CopySubresourceRegion(under.tex.Get(), 0, 0, 0, 0, bb, 0, nullptr); ctx->GenerateMips(under.srv.Get());
        ctx->OMSetBlendState(nullptr, nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); const float sw = (float)softW, sh = (float)softH; D3D11_VIEWPORT vp{0, 0, sw, sh, 0, 1}; ctx->RSSetViewports(1, &vp);
        ID3D11RenderTargetView* o = softR[0].Get(); ctx->OMSetRenderTargets(1, &o, nullptr); { CB k{}; k.uvx[0] = k.uvx[1] = 1; k.col[0] = k.col[1] = k.col[2] = k.col[3] = 1; k.prm[0] = 2; SetCB(k); Bind(vsFull.Get(), psCopy.Get(), under.srv.Get()); ctx->Draw(3, 0); }
        for (int i = 0; i < 6; ++i) { CB k{}; const float st = i < 2 ? 1.f : i < 4 ? 2.f : 3.f; k.uvx[i & 1] = st / (i & 1 ? sh : sw); k.scr[0] = 1e9f; SetCB(k);
            ctx->PSSetShaderResources(0, 1, &none); o = softR[(i & 1) ? 0 : 1].Get(); ctx->OMSetRenderTargets(1, &o, nullptr); Bind(vsFull.Get(), psBlur.Get(), softS[(i & 1) ? 1 : 0].Get()); ctx->Draw(3, 0); }
        ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(1, &r, nullptr); vp = {0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);
        CB k = Base(MakePlane(Pose{}, (float)W, (float)H, D), 0, 0, W * .5f, H * .5f, 0, 2, 0); k.col[0] = k.col[1] = k.col[2] = .5f; k.col[3] = a; Quad(k, softS[0].Get());
    }
    void Backdrop() {
        ctx->OMSetBlendState(nullptr, nullptr, ~0u); D3D11_VIEWPORT vp{0, 0, 160, 90, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s); ID3D11ShaderResourceView* none = nullptr;
        for (int i = 0; i < 4; ++i) { CB k{}; const float st = i < 2 ? 1.f : 2.2f; k.uvx[i & 1] = st / (i & 1 ? 90.f : 160.f); k.prm[0] = i ? 0 : std::log2(W / 160.f); k.scr[0] = white; SetCB(k);
            ctx->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView* r = blurR[(i & 1) ? 0 : 1].Get(); ctx->OMSetRenderTargets(1, &r, nullptr); Bind(vsFull.Get(), psBlur.Get(), i ? blurS[(i & 1) ? 1 : 0].Get() : deskSrv.Get()); ctx->Draw(3, 0); }
    }
    // Where everything is on this screen: as set, but fitted in where it is too narrow for that (narrow.h).
    Places At() const { return t.At(W / S, Seeking() ? kRoof : 0); }
    Pose PoseA() const {
        const Places at = At(); Pose p = MakePose(at.aX, t.aY, at.aS, t.aYaw, 0, (float)W, (float)H, D); if (!Seeking()) return p;
        const Plane pl = MakePlane(p, (float)W, (float)H, D); float down = 0; for (const float x : {-W * .5f, W * .5f}) { const float w = pl.a[3] + pl.b[3] * x; down = std::max(down, (kRoof * S - H * .5f) * w - p.y + H * .5f); } p.y += down; return p;   // one that is set to be large or high up stays clear of the field of the search
    }
    Pose PoseB() const { return MakePose(t.bX, t.bY, t.bS, t.bYaw, 0, (float)W, (float)H, D); }
    Pose ColPose() const { const Places at = At(); return MakePose(at.colX, at.colY, 1, -t.colYaw, 0, (float)W, (float)H, D); }
    Pose PinPose() const { const Places at = At(); return MakePose(at.pinX, at.colY, 1, -t.colYaw, 0, (float)W, (float)H, D); }
    Plane ColPlane() const { return MakePlane(ColPose(), (float)W, (float)H, D); }
    Plane PinPlane() const { return MakePlane(PinPose(), (float)W, (float)H, D); }
    Pose PoseG() const { return MakePose(.5f, .5f, GridScale(), 0, 0, (float)W, (float)H, D); }   // the grid layout: straight back
    float GridScale() const { return g_altView ? 1.f : Seeking() ? std::min(t.gScale, 1 - 2 * kRoof / 1440) : t.gScale; }
    Pose DeskPose() const { return Lerp(Lerp(PoseA(), PoseB(), layoutS.x), PoseG(), gridS.x); }   // where the desktop stands while the view is up
    Pose RowPose() const { return Lerp(MakePose(At().rowX, t.rowY, 1, 0, t.rowPitch, (float)W, (float)H, D), MakePose(.5f, t.rowY, 1, 0, 0, (float)W, (float)H, D), gridS.x); }
    Plane RowPlane() const { return MakePlane(RowPose(), (float)W, (float)H, D); }   // under the desktop; in the grid layout in the middle and upright
    float TileW() const { return t.TileW(deskN, W / S); }
    float RowGap() const { return t.RowGap(deskN, W / S); }
    float TileX(int i) const { return (i - (deskN - 1) * .5f) * (TileW() + RowGap()) * S; }
    float TileH() const { return TileW() * S * .5f * H / W; }   // half the height of a tile
    float PlusH() const { return std::min(kPlusHalf * S, TileH() * .8f); }
    float PlusX() const { return TileX(deskN - 1) + (TileW() * .5f + RowGap()) * S + PlusH(); }
    bool CanAdd() const { return canEdit && deskN < kMaxDesks; }
    void AimRow() { for (int i = 0; i < kMaxDesks; ++i) tileX[i].target = TileX(i); plusX.target = PlusX(); }
    void SnapRow() { AimRow(); for (auto& s : tileX) s.Snap(); plusX.Snap(); }
    bool Going(int i) const { if (i < 0 || i >= (int)desks.size()) return false; auto in = [&](const std::vector<GUID>& v) { return std::find(v.begin(), v.end(), desks[i].id) != v.end(); }; return in(rmPend) || in(rmSent); }
    bool Landed() const { return main.x == 0 && deskS.x == curDesk && live == curDesk; }   // what is drawn is what the screen shows
    static float Smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

    // ---- the grid layout
    // The desktop behind the windows: without them, and out of focus. Its picture is put together at a quarter of the size:
    // every desktop in view (they slide past when another is chosen), over each its wallpaper where windows can be (bare: how
    // much of it, so the windows fade from the picture as their cards leave it), then blurred, the more the further back it is (back_).
    void Soften(float back_, float bare) {
        ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView* r = softR[0].Get(); ctx->OMSetRenderTargets(1, &r, nullptr); const float bg[4] = {0, 0, 0, 1}; ctx->ClearRenderTargetView(r, bg);
        ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const float sw = (float)softW, sh = (float)softH, wx = work.left / (float)W, wy = work.top / (float)H, ww = (work.right - work.left) / (float)W, wh = (work.bottom - work.top) / (float)H;
        for (int i = 0; i < deskN; ++i) {
            const float off = (i - deskS.x) * 1.012f; if (std::fabs(off) >= 1) continue; ID3D11ShaderResourceView* sv = DeskPic(i); ComPtr<ID3D11ShaderResourceView> wl, ic; RECT ia{};
            if (bare > .001f || !sv) { std::lock_guard<std::mutex> l(setM); wl = wall[i].srv; if (i == live && sv && iconCap && iconS.x > .001f) { ic = iconCap->srv; ia = iconAt; } }
            CB k{}; k.uvx[0] = k.uvx[1] = 1; k.col[0] = k.col[1] = k.col[2] = k.col[3] = 1; k.prm[0] = 2;
            if (sv) { D3D11_VIEWPORT vp{off * sw, 0, sw, sh, 0, 1}; ctx->RSSetViewports(1, &vp); CB part = k; BlendTaskbar(i, part); SetCB(part); Bind(vsFull.Get(), psCopy.Get(), sv); ctx->Draw(3, 0); }
            if (wl && ww > 0 && wh > 0) { D3D11_VIEWPORT vp{(off + wx) * sw, wy * sh, ww * sw, wh * sh, 0, 1}; ctx->RSSetViewports(1, &vp); k.uvx[0] = ww; k.uvx[1] = wh; k.uvx[2] = wx; k.uvx[3] = wy; k.col[0] = k.col[1] = k.col[2] = white; k.col[3] = sv ? bare : 1; SetCB(k); Bind(vsFull.Get(), psCopy.Get(), wl.Get()); ctx->Draw(3, 0); }
            if (ic && ww > 0 && wh > 0 && ia.right > ia.left && ia.bottom > ia.top) { const float iw = (float)(ia.right - ia.left), ih = (float)(ia.bottom - ia.top), g = hdr ? t.hdrGain : 1;
                D3D11_VIEWPORT vp{(off + wx) * sw, wy * sh, ww * sw, wh * sh, 0, 1}; ctx->RSSetViewports(1, &vp); k.uvx[0] = (work.right - work.left) / iw; k.uvx[1] = (work.bottom - work.top) / ih; k.uvx[2] = (work.left - ia.left) / iw; k.uvx[3] = (work.top - ia.top) / ih;
                k.col[0] = k.col[1] = k.col[2] = g; k.col[3] = bare * iconS.x; SetCB(k); Bind(vsFull.Get(), psCopy.Get(), ic.Get()); ctx->Draw(3, 0); }
        }
        ctx->OMSetBlendState(nullptr, nullptr, ~0u); D3D11_VIEWPORT vp{0, 0, sw, sh, 0, 1}; ctx->RSSetViewports(1, &vp); const float st = t.gBlur * back_;
        if (st > .02f) for (int i = 0; i < 4; ++i) { CB k{}; k.uvx[i & 1] = (i < 2 ? 1.f : 2.2f) * st / (i & 1 ? sh : sw); k.scr[0] = 1e9f; SetCB(k);
            ctx->PSSetShaderResources(0, 1, &none); r = softR[(i & 1) ? 0 : 1].Get(); ctx->OMSetRenderTargets(1, &r, nullptr); Bind(vsFull.Get(), psBlur.Get(), softS[(i & 1) ? 1 : 0].Get()); ctx->Draw(3, 0); }
        ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(0, nullptr, nullptr);
    }
    // A window has a place on the desktop to leave from, and to go back to, if it is to be seen there.
    bool Homed(const Card& c, int q) const { const RECT& r = c.rect; return !g_altView && !c.minimized && (q == curDesk || (q == kSetPin && (c.desk < 0 || c.desk == curDesk))) && r.right > r.left && r.bottom > r.top && r.left < W && r.top < H && r.right > 0 && r.bottom > 0; }
    float Shape(const Card& c) const { const RECT& r = c.rect; return !c.minimized && r.right - r.left > 40 && r.bottom - r.top > 40 ? std::clamp(float(r.right - r.left) / float(r.bottom - r.top), .3f, 3.5f) : c.ga; }   // width over height
    // Windows 11 is the first to know this attribute of windows, and the first to round their corners on the desktop.
    static bool Windows11() { static const bool b = [] { DWORD v = 0; return SUCCEEDED(DwmGetWindowAttribute(g_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &v, sizeof v)); }(); return b; }
    float WinR() const { return Windows11() ? 8 * S : 0; }   // the corners of a window that is not maximized
    float LabH() const { return 38 * S; }   // the room for a title above a window
    // How far a window is from its place on the desktop, 0, to its place in the grid, 1, when the grid is out by u. The later ones in
    // the grid set off a little later. One that has a place on the desktop leaves as what the screen shows of it there (rdy: it
    // is known), so there is nothing to wait for; only where that picture shows another desktop it waits for a picture of its own.
    float In(const Card& c) const { return c.in.target > .5f && !c.sought ? 1.f : std::clamp(c.in.x * 1.5f, 0.f, 1.f); }   // such a window is there whole from the first moment, it does not fade in; one that a search had taken away does
    float Lift(const Card& c, float u, bool home) const { return std::pow(u, 1 + .09f * std::min(c.gi, 12)) * (home ? c.rdy.x : 1.f); }
    // The sharp picture of the desktop still has the windows in their places. Where one has left its place, the wallpaper is drawn
    // there instead, or it would be seen twice: there and on its way. With the icons that lie there, if there is a picture of them;
    // not under the taskbar, and not past the rounded corners of the desktop (rad).
    void Unpaint(const Plane& pl, float u, float lum, float rad) {   // setM held
        auto* w = wall[curDesk].srv.Get(); if (!w) return; auto* ic = iconCap && iconCap->srv && iconS.x > .001f ? iconCap->srv.Get() : nullptr; const RECT ia = iconAt; const float iw = (float)(ia.right - ia.left), ih = (float)(ia.bottom - ia.top);
        for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) { if (!c->hwnd || c->pinned || !c->gplaced || !Homed(*c, q)) continue; const float a = Lift(*c, u, true) > 1e-5f ? In(*c) : 0; if (a <= .001f) continue;
            RECT r; if (!IntersectRect(&r, &c->rect, &work)) continue; const bool cut = !EqualRect(&r, &c->rect); const float bw = (r.right - r.left) * .5f + 1, bh = (r.bottom - r.top) * .5f + 1; CB k = Base(pl, (r.left + r.right) * .5f - W * .5f, (r.top + r.bottom) * .5f - H * .5f, bw, bh, c->maximized || cut ? 0 : WinR(), 2, 1);
            k.clip[2] = W * .5f; k.clip[3] = H * .5f; k.clr[0] = rad; k.uvx[0] = 2 * bw / W; k.uvx[1] = 2 * bh / H; k.uvx[2] = (r.left - 1) / (float)W; k.uvx[3] = (r.top - 1) / (float)H; k.col[0] = k.col[1] = k.col[2] = lum; k.col[3] = a; Quad(k, w);
            if (ic && iw > 0 && ih > 0) { k.prm[2] = 0; k.uvx[0] = 2 * bw / iw; k.uvx[1] = 2 * bh / ih; k.uvx[2] = (r.left - 1 - ia.left) / iw; k.uvx[3] = (r.top - 1 - ia.top) / ih; k.col[0] = k.col[1] = k.col[2] = lum * (hdr ? t.hdrGain : 1); k.col[3] = a * iconS.x; Quad(k, ic); } }
    }
    // Rows of windows, all of one height and as large as fits (never larger than the window is), in the order of NavList: the
    // pinned ones, then those of this desktop. The windows of other desktops keep the places they had. If that would make them
    // smaller than gMin, the rows are that high instead, as many as it takes, and the wheel moves through them (gscroll).
    // A stack has one place among them, in the shape of its first window. The second level is rows of its own, over all that.
    void LayoutGrid() {   // setM held
        if (levelDesk != curDesk) level.clear(); if (!level.empty() && std::none_of(sets[curDesk].begin(), sets[curDesk].end(), [&](const std::shared_ptr<Card>& c) { return !c->pinned && c->app == level; })) level.clear();
        for (auto& c : sets[curDesk]) { const bool up = !level.empty() && c->hwnd && !c->pinned && c->app == level; if (up != c->up) { c->gy.x += up ? lscroll.x - gscroll.x : gscroll.x - lscroll.x; c->up = up; if (up) c->high = true; } }   // each level scrolls by itself: it stays where it is seen
        { const auto v = Cells(true); spotted = !g_altView && place && Spots(v); if (!spotted) Rows(v, gMax, gscroll, true); }
        for (auto& l : sets[curDesk]) {
            if (!l->hwnd || l->pinned || l->gn < 2 || l->si) continue; const auto f = FrontOf(l->app); if (!f) continue; const float cw = l->gw.target, ch = cw / Shape(*l), cx = l->gx.target, cy = l->gy.target;
            auto fit = [&](const Card& c, float w, float h) { const float real = c.minimized ? 300 * S * Shape(c) : std::max(60.f * S, float(c.rect.right - c.rect.left)); return std::min({w, h * Shape(c), real}); }; const float fw = fit(*f, cw, ch), fh = fw / Shape(*f); int k = 0;
            for (auto& c : sets[curDesk]) { if (!c->hwnd || c->pinned || c->loose || c->app != l->app) continue; c->gs = c == f ? 0 : ++k; c->gi = l->gi; if (c->up) continue;
                if (!c->gs) { c->gx.target = cx; c->gy.target = cy; c->gw.target = fw; } else {   // the others show their lower edge, each a little narrower; never higher than the front one, whatever their shape (ghm)
                    const int e = std::min(c->gs, 2); const float w = fw - 2 * std::min(16 * S, fw * .05f) * e; c->ghm = fh * .5f; c->gw.target = w; c->gx.target = cx; c->gy.target = cy + fh * .5f + 9 * S * e - w / Shape(*c) * .5f; }
                if (!c->gplaced) { c->gx.Snap(); c->gy.Snap(); c->gw.Snap(); c->gplaced = true; } }
        }
        for (auto& c : sets[curDesk]) if (c->loose) if (const auto f = FrontOf(c->app)) { c->gx.target = f->gx.target; c->gy.target = f->gy.target; c->gw.target = f->gw.target; }   // on its way by the mouse: its place is in its stack
        if (level.empty()) lMax = 0; else Rows(Cells(), lMax, lscroll, false);
    }
    // Arranged by place. False: that is not to be had for these windows. While the view is up the windows on show stay about where they are
    // when one comes or goes, and on the way back nothing is moved any more: the chosen one may just be getting its size back.
    bool Spots(const std::vector<std::shared_ptr<Card>>& v) {   // setM held
        const int n = (int)v.size(); if (!n) return false; std::vector<Spot> key(n); for (int i = 0; i < n; ++i) { const Card& c = *v[i]; key[i] = {c.hwnd, c.pin, Homed(c, c.pin ? (int)kSetPin : curDesk), c.gn > 1 && !c.pin, c.rect, Shape(c)}; }
        const bool here = spotDesk == curDesk, known = here && key.size() == spotKey.size() && std::equal(key.begin(), key.end(), spotKey.begin(), [&](const Spot& a, const Spot& b) { return closing ? a.h == b.h && a.pin == b.pin : a == b; });
        // A window that was taken out of a stack by the mouse is not among these, and the next one of the stack is where it was: all stay where they are until it is let go of.
        std::vector<int> at(n); bool taken = false; for (int i = 0; i < n; ++i) at[i] = i;
        if (here && !known && key.size() == spotKey.size()) for (auto& c : sets[curDesk]) taken |= c->loose;
        if (taken) { std::vector<bool> had(n); int left = -1, more = 0; for (int i = 0; i < n; ++i) { at[i] = -1; for (int j = 0; j < n; ++j) if (!had[j] && spotKey[j].h == key[i].h && spotKey[j].pin == key[i].pin) { at[i] = j; had[j] = true; break; } if (at[i] < 0) { left = i; ++more; } } if (more > 1) taken = false; else if (left >= 0) at[left] = int(std::find(had.begin(), had.end(), false) - had.begin()); }
        if (!known && !taken) {
            for (int i = 0; i < n; ++i) at[i] = i; const Room k = GridRoom(); const float side = 44 * S; const SpreadRoom room{side - W * .5f, k.top, W - 2 * side, k.h, t.gGap * .6f * S, t.gGap * .3f * S, LabH(), S}; std::vector<SpreadWin> w(n);
            for (int i = 0; i < n; ++i) { const RECT& r = key[i].r; const float a = key[i].ga; const bool home = key[i].home; SpreadWin& o = w[i]; o = SpreadWin{.5f, .5f, home ? std::max(60.f * S, float(r.right - r.left)) : 300 * S * a, 0, key[i].many ? 18 * S : 0, home, false, 0, 0, 1}; o.h = o.w / a;
                if (home) { o.fx = std::clamp((r.left + r.right) * .5f / W, 0.f, 1.f); o.fy = std::clamp((r.top + r.bottom) * .5f / std::max(1L, work.bottom), 0.f, 1.f); }
                if (here && home && !spots.empty()) for (size_t j = 0; j < spotKey.size(); ++j) if (spotKey[j].h == key[i].h && spotKey[j].home) { o.held = true; o.x = spots[j].x; o.y = spots[j].y; o.k = spots[j].w / std::max(1.f, o.w); } }
            std::vector<SpreadBox> o; const double t0 = NowMs(); if (!Spread(w, room, o)) o.clear(); Log(L"grid by place: %d windows, %ls, %.2f ms", n, o.empty() ? L"in rows instead" : L"placed", NowMs() - t0); spots = std::move(o); spotKey = std::move(key); spotDesk = curDesk;
        }
        if (spots.empty()) return false; gMax = 0; gscroll.target = 0; const Room k = GridRoom(); gTop = k.top; gBot = k.top + k.h;
        for (int i = 0; i < n; ++i) { Card& c = *v[i]; c.gi = i; const SpreadBox& o = spots[at[i]]; c.gx.target = o.x; c.gy.target = o.y; c.gw.target = o.w; if (!c.gplaced) { c.gx.Snap(); c.gy.Snap(); c.gw.Snap(); c.gplaced = true; } }
        return true;
    }
    struct Room { float w, top, h; }; Room GridRoom() const { const float top = -H * .5f + (Seeking() ? kRoof : 56) * S, bot = std::min(H * .5f - 60 * S, (t.rowY - .5f) * H - TileH() - 44 * S); return {W - 180 * S, top, std::max(bot - top, 200 * S)}; }   // between the top of the screen, or the field of the search, and the desktops
    void Rows(const std::vector<std::shared_ptr<Card>>& v, float& gMax, Spring& gscroll, bool first) {   // setM held. gMax, gscroll: of these rows
        const int n = (int)v.size(); if (!n) { gMax = 0; gscroll.target = 0; return; } std::vector<float> a(n); float sum = 0; for (int i = 0; i < n; ++i) sum += a[i] = Shape(*v[i]);
        const float lh = LabH(), gx = t.gGap * S, gy = t.gGap * .6f * S; const Room room = g_altView ? Room{W * .8f, -H * .34f, std::max(H * .68f, 200 * S)} : GridRoom(); const float aw = room.w, top = room.top, ah = room.h, bot = top + ah;
        auto rowOf = [&](int R, int i, float before) { return std::min(R - 1, (int)(R * (before + a[i] * .5f) / sum)); };
        auto wide = [&](int k) { std::vector<float> w(k, 0.f); std::vector<int> m(k, 0); float cum = 0, x = .5f * H; for (int i = 0; i < n; ++i) { const int r = rowOf(k, i, cum); w[r] += a[i]; ++m[r]; cum += a[i]; }   // the height at which k rows are as wide as the screen
            for (int r = 0; r < k; ++r) if (m[r]) x = std::min(x, (aw - (m[r] - 1) * gx) / w[r]); return x; };
        int R = 1; float h = 0; for (int k = 1; k <= std::min(n, 8); ++k) { const float x = std::min((ah - (k - 1) * gy) / k - lh, wide(k)); if (x > h * 1.02f) { h = x; R = k; } }
        if (const float least = t.gMin * S; h < least) for (int k = R; k <= n; ++k) { const float x = wide(k); if (x >= least || k == n) { h = std::min(x, least * 1.15f); R = k; break; } }
        h = std::max(h, 40 * S); std::vector<float> rw(R, 0.f), wd(n); std::vector<int> row(n); float cum = 0; int used = 0;
        for (int i = 0; i < n; ++i) { row[i] = rowOf(R, i, cum); cum += a[i]; const RECT& r = v[i]->rect; wd[i] = a[i] * std::min(h, v[i]->minimized ? 300 * S : std::max(60.f * S, float(r.bottom - r.top))); if (rw[row[i]] == 0) ++used; rw[row[i]] += wd[i] + gx; }
        const float all = used * (lh + h) + (used - 1) * gy, y0 = all > ah + 1 ? top : (top + bot) * .5f - all * .5f; gMax = std::max(0.f, all - ah); if (gMax <= 1) gMax = 0; gscroll.target = std::clamp(gscroll.target, 0.f, gMax); gTop = top; gBot = top + ah; std::vector<float> x(R); for (int r = 0; r < R; ++r) x[r] = -(rw[r] - gx) * .5f; int line = -1, last = -1;
        for (int i = 0; i < n; ++i) { if (row[i] != last) { last = row[i]; ++line; } Card& c = *v[i]; if (first) c.gi = i; c.gw.target = wd[i]; c.gx.target = x[row[i]] + wd[i] * .5f; x[row[i]] += wd[i] + gx; c.gy.target = y0 + line * (lh + h + gy) + lh + h * .5f;
            if (!c.gplaced) { c.gx.Snap(); c.gy.Snap(); c.gw.Snap(); c.gplaced = true; } }
    }
    // The windows of the grid. Each is on a plane of its own, between the desktop's, where it lies in its place (so it leaves
    // from there and lands there whichever way the desktop stands), and the screen's, where it has its place in the grid.
    // u: how far out the grid is, 0..1.
    // pass: 0 what lies under the blur of the second level, 1 what is over it, 2 all; 3 only what is with the mouse, over everything.
    void DrawGrid(const Pose& desk, float u, int pass) {   // setM held
        struct G { Card* c; int q, z; }; std::vector<G> v; const HWND top = closing ? chosen : nullptr;
        for (int q = 0; q < kSets; ++q) { if (q == kSetB) continue; for (auto& c : sets[q]) { if (!c->hwnd || !c->gplaced || c->pinned) continue;
            int z = c->z; if (q == kSetPin) { z = 0; for (auto& o : sets[curDesk]) if (o->hwnd == c->hwnd) z = o->z; } if (top && c->hwnd == top) z = -1; v.push_back({c.get(), q, z}); } }
        if (!closing) for (auto& l : sets[curDesk]) {   // the chosen window of a stack is in front of it: the places in depth change hands within the stack only
            if (l->gn < 2 || l->si || l->pinned) continue; std::vector<int> z; for (G& g : v) if (g.q == curDesk && g.c->app == l->app) z.push_back(g.z); std::sort(z.begin(), z.end()); for (G& g : v) if (g.q == curDesk && g.c->app == l->app && !g.c->loose && g.c->gs < (int)z.size()) g.z = z[g.c->gs]; }
        std::stable_sort(v.begin(), v.end(), [](const G& a, const G& b) { return a.z > b.z; });   // back to front, as they lie on the desktop
        const Plane flat = MakePlane(Pose{}, (float)W, (float)H, D); const float lh = LabH(), gain = hdr ? t.hdrGain : 1; const bool shot = live == curDesk;   // shot: the picture of the screen shows these windows
        for (const G& g : v) {
            if (OnTop(*g.c) != (pass == 3) || (pass < 2 && g.c->high != (pass == 1))) continue; const float gMax = g.c->up ? lMax : this->gMax;
            Card& c = *g.c; const bool home = Homed(c, g.q); const float L = Lift(c, u, home), side = g.q < kMaxDesks ? g.q - deskS.x : 0;   // side: of a desktop that is being left, or come to
            const float under = c.gs ? c.stk.x * (c.carry ? 1 - std::clamp(c.carry->land.x, 0.f, 1.f) : 1) : 0, hs = 1 + .022f * c.hover.x * (1 - c.stk.x), sw = c.gw.x * .5f * hs, own = sw / Shape(c), sh = own + (std::min(own, c.ghm) - own) * under, sx = c.gx.x + side * W * .3f, sy = c.gy.x + own - sh - Scr(c); float x = sx, y = sy, hw = sw, hh = sh, rr = kGridR * S, bw = 0, bh = 0; Plane pl = flat; const RECT& r = c.rect;
            float band = 1; if (gMax > 0 && !c.carry) { const float full = 2 * sh + lh, out = std::max({gTop - (sy - sh - lh), sy + sh - gBot, 0.f}); band = 1 - Smooth(.2f * full, .85f * full, out); }   // in a row that is out of the room, or partly
            float a = (home ? (L > 1e-5f ? In(c) : 0.f) * (1 - (1 - band) * Smooth(.3f, .9f, L)) : std::clamp(c.in.x * 1.5f, 0.f, 1.f) * Smooth(.1f, .6f, L) * band) * (1 - .6f * c.dim.x) * std::clamp(1 - std::fabs(side), 0.f, 1.f) * (c.gs > 2 ? 1 - c.stk.x * Smooth(.6f, 1, L) : 1); if (a <= .001f) continue;   // of a stack three are to be seen
            if (home) { bw = (r.right - r.left) * .5f; bh = (r.bottom - r.top) * .5f; const float bx = r.left + bw - W * .5f + side * 1.012f * W, by = r.top + bh - H * .5f;
                x = bx + (sx - bx) * L; y = by + (sy - by) * L; hw = bw + (sw - bw) * L; hh = bh + (sh - bh) * L; rr = (c.maximized ? 0 : WinR()) * (1 - L) + kGridR * S * L; pl = MakePlane(Lerp(desk, Pose{}, L), (float)W, (float)H, D); }
            else { const float k = .86f + .14f * L; hw *= k; hh *= k; y += (1 - L) * 150 * S; }   // nowhere to come from: it rises into its place
            float name = 1, fly = 0; if (c.carry) { const Held p = Hold(c, home ? Lerp(desk, Pose{}, L) : Pose{}, x, y, 2 * hw, 0); pl = p.pl; x = p.x; y = p.y; hw *= p.g; hh *= p.g; rr *= p.g; a *= p.a; name = p.lab; fly = p.fly; if (c.gs) y += 7 * S * std::min(c.gs, 2) * (1 - p.g) * (1 - fly); }   // the edges of the others stay to be seen however small the stack is
            const float up = home ? Smooth(0, .5f, L) : 1, f = c.cap && c.cap->srv ? c.fade.x : 0;
            Shadow(pl, x, y, hw, hh, rr, 46 * S, 14 * S * up, .42f * a * up * (1 - .5f * under) * (1 - fly));
            if (g_altView && !t.altBack) { const float m = 9 * S; CB k = Base(pl, x, y - lh * .5f, hw + m, hh + lh * .5f + m, rr + m, 2, 5); k.col[0] = .0137f; k.col[1] = .0152f; k.col[2] = .0194f; k.col[3] = .94f * a; Quad(k, nullptr); }   // the desktop stays as bright as it is: the name and the ring, both white, need something dark behind them
            // Where it lies on the desktop, it is what the screen shows there (with the shadows of the windows above it and all else),
            // so it leaves and lands without a seam; away from there it is its own picture, once there is one (fe). Until then, where
            // another window lies over it (o), the screen shows that one: there it is out of focus instead, and dark where it
            // reaches off the screen.
            const float away = Smooth(0, .03f, L), fe = home && shot ? f * away : f;
            if (home && shot && fe < .999f) {
                if (c.gbody.srv && (r.left < 0 || r.top < 0 || r.right > W || r.bottom > H)) Picture(pl, x, y, hw, hh, rr, a, c.gbody.srv.Get(), true);
                { CB k = Base(pl, x, y, hw, hh, rr, 2, 0); k.uvx[0] = 2 * bw / W; k.uvx[1] = 2 * bh / H; k.uvx[2] = r.left / (float)W; k.uvx[3] = r.top / (float)H; k.col[3] = a; Quad(k, deskSrv.Get()); }
                if (f < .999f && away > .001f) for (const G& o : v) { RECT i; if (o.z >= g.z || o.c == &c || !Homed(*o.c, o.q) || !IntersectRect(&i, &r, &o.c->rect)) continue;
                    const float kx = hw / bw, ky = hh / bh, iw = (i.right - i.left) * .5f, ih = (i.bottom - i.top) * .5f; CB k = Base(pl, x + (i.left + iw - r.left - bw) * kx, y + (i.top + ih - r.top - bh) * ky, iw * kx, ih * ky, 0, 1, 0);
                    k.clip[0] = x; k.clip[1] = y; k.clip[2] = hw; k.clip[3] = hh; k.clr[0] = rr; k.uvx[0] = 2 * iw / W; k.uvx[1] = 2 * ih / H; k.uvx[2] = i.left / (float)W; k.uvx[3] = i.top / (float)H; k.col[3] = a * away; Quad(k, blurS[0].Get()); }
            }
            else if (fe < .999f && c.gbody.srv) Picture(pl, x, y, hw, hh, rr, a * (home ? Smooth(.15f, .5f, L) : 1), c.gbody.srv.Get(), true, c.hover.x);
            if (fe > .001f) {   // in its place without the thin line that Windows draws around a window: there is one of ours
                CB k = Base(pl, x, y, hw, hh, rr, 2, 0); const float in = c.maximized || c.minimized ? 0 : 1.5f * S * Smooth(.3f, .9f, L), iu = std::min(.02f, in / std::max<float>(1, (float)(r.right - r.left))), iv = std::min(.02f, in / std::max<float>(1, (float)(r.bottom - r.top)));
                k.uvx[0] = 1 - 2 * iu; k.uvx[1] = 1 - 2 * iv; k.uvx[2] = iu; k.uvx[3] = iv; k.col[0] = k.col[1] = k.col[2] = gain; k.col[3] = a * fe; k.prm[3] = c.hover.x; Quad(k, c.cap->srv.Get()); }
            if (under > .001f) Plate(pl, x, y, hw, hh, rr, c.gs, a * under * (home ? Smooth(.45f, .95f, L) : 1));
            const float edge = a * Smooth(.4f, .9f, L), lab = edge * (1 - c.stk.x * (1 - c.top.x)) * name, one = 1 - c.stk.x;   // in a stack only the front one has its name, and none its buttons
            if (edge > .001f) Ring(pl, x, y, hw, hh, rr, 1 * S, .12f * (1 - under) * edge, 1, 1, 1);
            if (c.carry && c.gn > 1) Badge(pl, x + hw - 27 * S, y + hh - 20 * S, c.gn, true, edge * c.top.x * c.stk.x * (1 - fly));   // a stack on its way by the mouse has no name, but still says how many it is
            if (lab > .001f) {
                if (auto* s = c.glab.srv.Get()) {   // the icon as it is, then as much of the name as there is room for
                    const float ly = y - hh - lh * .5f, x0 = x - hw + 4 * S, keep = (c.pin ? 30 : 0) * S + c.hover.x * (c.pin ? 30 : 60) * S, tw = std::min((kLabW - kLabText) * S, 2 * hw - 8 * S - kLabText * S - keep);
                    { CB k = Base(pl, x0 + 12 * S, ly, 12 * S, kLabH * .5f * S, 0, 0, 8); k.uvx[0] = 24 / kLabW; k.col[3] = lab; Quad(k, s); }
                    if (tw > 6 * S) { CB k = Base(pl, x0 + kLabText * S + tw * .5f, ly, tw * .5f, kLabH * .5f * S, 0, 0, 9); k.uvx[0] = tw / (kLabW * S); k.uvx[2] = kLabText / kLabW; k.prm[3] = 18 * S; k.col[3] = lab * .92f; Quad(k, s); }
                }
                if (g.q != kSetGone) for (int i = 1; i <= (g_altView ? 1 : 2); ++i) {   // the buttons, above its right end. A pinned window always shows its pin
                    const bool mark = i == 2 && c.pin; const float o = lab * one * (mark ? 1 : c.hover.x); if (o <= .01f) continue; const Btn b = GridBtn(hw, hh, i);
                    Face(pl, x + b.x, y + b.y, b.h, b.h, 6 * S, i == 1 ? 0 : !c.pin ? 1 : c.hover.x > .5f ? 2 : 1, c.hot[i - 1].x, o, mark ? .5f + .3f * c.hover.x : .8f); }
                if (c.num && t.pinDigits) Badge(pl, x - hw + 20 * S, y + hh - 20 * S, c.num, false, lab); if (c.gn > 1 && !c.carry) Badge(pl, x + hw - 27 * S, y + hh - 20 * S, c.gn, true, lab * c.stk.x);
                if (c.stuck) Ring(pl, x, y, hw + 2 * S, hh + 2 * S, rr + 2 * S, 3 * S, lab, 1, .42f, .03f);
                if (&c == selCard.get() || Chosen(c)) Ring(pl, x, y, hw + 3 * S, hh + 3 * S, rr + 3 * S, 3.5f * S, lab);
            }
        }
    }

    // ---- desktops that are not on screen
    static constexpr float kShellSettle = 210, kTaskbarFade = 150;
    float taskbarMs = 0, barTone = 0;
    ID3D11ShaderResourceView* DeskPic(int i) { return i == live ? deskSrv.Get() : pic[i].valid ? pic[i].srv.Get() : nullptr; }
    // Blend before projecting the desktop so the taskbar shares its antialiased edge.
    void BlendTaskbar(int i, CB& k) const {
        if (!taskbarMs || i != live) return;
        k.scr[3] = Smooth(0, kTaskbarFade, taskbarMs);
        k.work[0] = work.left / float(W); k.work[1] = work.top / float(H);
        k.work[2] = work.right / float(W); k.work[3] = work.bottom / float(H);
    }
    bool EnsurePic(Pic& p) {
        if (p.tex) return true; const bool f16 = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT; D3D11_TEXTURE2D_DESC td; desk->GetDesc(&td); if (FAILED(dev->CreateTexture2D(&td, nullptr, &p.tex))) return false;
        const DXGI_FORMAT vf = f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, vf, 0, (UINT)-1); CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, vf);
        if (FAILED(dev->CreateShaderResourceView(p.tex.Get(), &vd, &p.srv)) || FAILED(dev->CreateRenderTargetView(p.tex.Get(), &rd, &p.rtv))) { p = Pic{}; return false; } return true;
    }
    Plane BeginPic(const Pic& p) {
        Bind(vs.Get(), psMain.Get(), nullptr);
        ctx->OMSetRenderTargets(1, p.rtv.GetAddressOf(), nullptr);
        D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        return MakePlane(Pose{}, (float)W, (float)H, D);
    }
    void PaintTaskbar(const Plane& flat, ID3D11ShaderResourceView* image, float opacity = 1) {
        for (const RECT& r : {RECT{0, 0, W, work.top}, RECT{0, work.bottom, W, H},
                              RECT{0, work.top, work.left, work.bottom}, RECT{work.right, work.top, W, work.bottom}}) {
            if (IsRectEmpty(&r)) continue;
            const float w = (r.right - r.left) * .5f, h = (r.bottom - r.top) * .5f;
            CB k = Base(flat, r.left + w - W * .5f, r.top + h - H * .5f, w, h, 0, 0, image ? 10 : 5);
            k.col[3] = opacity;
            if (!image) k.col[0] = k.col[1] = k.col[2] = barTone;
            Quad(k, image);
        }
    }
    void Freeze(int i) {
        Pic& p = pic[i]; if (!EnsurePic(p)) return;
        if (taskbarMs) {   // A reversal must start at the opacity last drawn.
            D3D11_BOX b{(UINT)work.left, (UINT)work.top, 0, (UINT)work.right, (UINT)work.bottom, 1};
            ctx->CopySubresourceRegion(p.tex.Get(), 0, b.left, b.top, 0, desk.Get(), 0, &b);
            if (taskbarMs < kTaskbarFade) {
                PaintTaskbar(BeginPic(p), deskSrv.Get(), 1 - Smooth(0, kTaskbarFade, taskbarMs));
                ctx->OMSetRenderTargets(0, nullptr, nullptr);
            }
            ctx->GenerateMips(p.srv.Get());
        } else ctx->CopyResource(p.tex.Get(), desk.Get());
        p.valid = p.frozen = true;
    }
    bool Covered(int q) const {   // setM held. A full-screen window is there, and no taskbar
        for (auto& c : sets[q]) if (!c->minimized && !c->maximized && c->rect.left <= 0 && c->rect.top <= 0 && c->rect.right >= W && c->rect.bottom >= H) return true;
        return false;
    }
    void Compose(int q) {   // setM held
        Pic& p = pic[q]; p.stale = false; p.t = NowMs(); if (!EnsurePic(p)) return;
        const Plane flat = BeginPic(p);
        const float bg[4] = {.02f * white, .02f * white, .025f * white, 1}; ctx->ClearRenderTargetView(p.rtv.Get(), bg);
        if (wall[q].srv) Picture(flat, 0, 0, W * .5f, H * .5f, 0, 1, wall[q].srv.Get(), true);
        std::vector<Card*> zs; for (auto& c : sets[q]) zs.push_back(c.get()); std::stable_sort(zs.begin(), zs.end(), [](Card* a, Card* b) { return a->z > b->z; });
        for (Card* cz : zs) {   // back to front
            Card& c = *cz; if (c.minimized || !c.cap || !c.cap->srv) continue; const RECT& k = c.rect;
            const float hw = (k.right - k.left) * .5f, hh = (k.bottom - k.top) * .5f, x = k.left + hw - W * .5f, y = k.top + hh - H * .5f, rr = c.maximized ? 0 : WinR();
            if (!c.maximized) Shadow(flat, x, y, hw, hh, rr, 36 * S, 12 * S, .35f); Picture(flat, x, y, hw, hh, rr, 1, c.cap->srv.Get(), false, 0, hdr ? t.hdrGain : 1);
        }
        // The taskbar is the same everywhere but for the buttons of the windows, and those are faded in after the switch: take it from
        // the desktop on screen. If that has none to be seen, a plain one.
        if (!Covered(q)) PaintTaskbar(flat, live >= 0 && !Covered(live) ? deskSrv.Get() : nullptr);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        ctx->GenerateMips(p.srv.Get()); p.valid = true;
    }
    // Takes new window pictures: at full rate for the cards on show, twice a second for windows on
    // other desktops. True when something visible changed.
    bool Pictures(int most) {
        std::lock_guard<std::mutex> l(setM); const double now = NowMs(); bool fresh = false; int n = 0;
        for (int q = 0; q < kSets; ++q) for (auto& c : sets[q]) if (c->next && n < most) { if (!c->next->srv) n += c->next->Update(dev.Get(), ctx.Get()); if (c->next->srv) { c->cap = std::move(c->next); c->next = nullptr; dirty = true; if (q < kMaxDesks) pic[q].stale = true; } }
        auto update = [&](Card& c, int interval) {
            if (n >= most || !c.cap || (c.cap->srv && now - c.capT < interval) || !c.cap->Update(dev.Get(), ctx.Get())) return false;
            ++n; c.capT = now; if (c.fade.x < 1 || c.rdy.x < 1) dirty = true; return true;
        };
        for (int q = 0; q < deskN; ++q) if (q == curDesk ? !layout : !(slide || pic[q].frozen)) for (auto& c : sets[q]) {
            const bool shown = q == curDesk && c->want && !c->pinned;
            if (update(*c, shown ? t.cardMs : 500)) { pic[q].stale = true; fresh |= shown; }
        }
        if (!layout) for (auto& c : sets[kSetPin]) if (c->want && update(*c, t.cardMs)) { fresh = true; for (int q = 0; q < deskN; ++q) if (c->desk < 0 || c->desk == q) pic[q].stale = true; }
        if (slide) return fresh;   // leave both snapshots intact
        if (n < most && iconCap && iconCap->Update(dev.Get(), ctx.Get())) dirty = true;
        for (int q = 0; q < deskN; ++q) if (pic[q].stale && !pic[q].frozen && q != live && setReady[q] && setGen[q] == instGen && (!pic[q].valid || (!taskbarMs && now - pic[q].t > 250))) { Compose(q); fresh |= !layout; break; }   // one a frame, once its wallpaper and windows are known
        return fresh;
    }
    // ---- switching
    bool slide = false;   // keep both snapshots while the shell moves its windows
    void SendSwitch() { swSeq = g_desks.Switch(desks[curDesk].id); }
    bool StillOnDesktop() const {
        std::lock_guard<std::mutex> l(g_desks.m);
        return g_desks.seq == g_desks.res.seq && instGen == g_desks.listGen && g_desks.list.current == curDesk;
    }
    void SwitchTo(int i) {
        i = std::clamp(i, 0, deskN - 1); if (i == curDesk || !t.live || (int)desks.size() != deskN) return;
        if (live >= 0) { Freeze(live); backDesk = live; } live = -1; curDesk = i; level.clear(); findNew = !needle.empty(); taskbarMs = 0; swT = NowMs();
        slide = pic[i].valid && !Scarce() IF_RECORDING(&& !g_rec.Busy());
        if (!slide) { SendSwitch(); return; }
        swSeq = 0; Queue(2);
        if (dup) { dup.Reset(); wantScreen = true; WorkSoon(); }
        else if (auto cap = Monitor()) cap->Pause();
    }
    bool CheckSwitch() {   // true when this pass already took a monitor frame
        if (live >= 0) return false;
        const double now = NowMs();
        if (!swSeq) {
            // Cancel a quick reversal only if no earlier request is in flight.
            if (curDesk == backDesk && StillOnDesktop()) {
                live = curDesk; pic[live].frozen = false; slide = false; taskbarMs = kTaskbarFade; dirty = true; return false;
            }
            if (!closing && now - swT < std::min(110.f, .25f * t.desk) && std::fabs(deskS.x - curDesk) > .015f) return false;
            SendSwitch();
        }
        const auto r = g_desks.Last();
        if (r.seq == swSeq && r.ok) {
            const double settle = slide && !closing ? std::clamp(.45f * t.desk, 40.f, kShellSettle) : 40.;
            const double after = r.at + std::max(settle, 2 * period);
            if (now < after || (slide && now < animNext - period)) return false;
            if (slide) {
                const int frame = Capture(0, false, after);
                if (frame != CAP_NEW && frame != CAP_ECHO && !(Scarce() && now - after > 200 && Still())) { if (now - after > 1500) Post(CMD_ABORT); return false; }
                std::lock_guard<std::mutex> l(setM);
                if (!closing && !Covered(curDesk)) taskbarMs = kTaskbarFade + std::max(kTaskbarFade, kShellSettle - float(now - r.at));   // a full-screen window goes on down there at once
            } else Restill();
            if (g_keepSessions) sess.switches.push_back({curDesk, swT, r.at, NowMs(), sess.f.size()});
        } else {
            if (r.seq != swSeq && now - swT <= 1500) return false;
            curDesk = r.seq == swSeq && r.current >= 0 && r.current < deskN ? r.current : backDesk;
            Log(L"still on desktop %d", curDesk + 1);
            slide = false;
        }
        live = curDesk; pic[live].frozen = false; dirty = true;
        return std::exchange(slide, false);
    }
    template <class T> static void Remap(T* a, const int* from) { T old[kMaxDesks]; for (int i = 0; i < kMaxDesks; ++i) { old[i] = std::move(a[i]); a[i] = T{}; } for (int i = 0; i < kMaxDesks; ++i) if (from[i] >= 0) a[i] = std::move(old[from[i]]); }
    void Install() {   // a new list of desktops: the first after opening, or one was added or removed
        {
            std::lock_guard<std::mutex> l(setM); std::lock_guard<std::mutex> k(g_desks.m); const std::vector<DeskInfo> was = std::move(desks); desks = g_desks.list.d; deskN = std::max(1, (int)desks.size()); canEdit = g_desks.real && t.live;
            g_slideKeys = canEdit && deskN > 1;
            const int previous = live; slide = false; live = curDesk = backDesk = std::clamp(g_desks.list.current, 0, deskN - 1); deskS = Spring{}; deskS.x = deskS.target = (float)live; instGen = g_desks.listGen; dirty = true; hotTile = -1;
            if (was.empty()) { for (int q = 0; q < kMaxDesks; ++q) { pic[q].valid = pic[q].frozen = false; pic[q].stale = q < deskN; if (q >= deskN) pic[q] = Pic{}; if (setGen[q] != g_desks.listGen) { sets[q].clear(); setReady[q] = false; } } SnapRow(); return; }
            // While the view is up: the desktops that were there keep their cards, their picture and their tile,
            // which glides to its new place. The worker draws the names again and finds the windows that moved.
            int from[kMaxDesks]; for (int q = 0; q < kMaxDesks; ++q) { from[q] = -1; if (q < (int)desks.size()) for (int o = 0; o < (int)was.size() && o < kMaxDesks; ++o) if (was[o].id == desks[q].id) from[q] = o; }
            Remap(sets, from); Remap(setReady, from); Remap(setGen, from); Remap(scroll, from); Remap(label, from); Remap(wall, from); Remap(pic, from); Remap(tile, from); Remap(tileHover, from); Remap(tileShade, from); Remap(tileHot, from); Remap(tileDelay, from); Remap(tileX, from);
            if (from[live] != previous) taskbarMs = 0;
            AimRow(); for (int q = 0; q < kMaxDesks; ++q) { if (deskN < (int)was.size()) pic[q].frozen = false; pic[q].stale = q < deskN; if (from[q] < 0) { tileX[q].Snap(); if (q < deskN && open && !closing && !layout) tileDelay[q] = 120; } }   // a new one: when its picture is likely to be there
            auto there = [&](const GUID& id) { return std::any_of(desks.begin(), desks.end(), [&](const DeskInfo& d) { return d.id == id; }); };
            for (auto* v : {&rmPend, &rmSent}) v->erase(std::remove_if(v->begin(), v->end(), [&](const GUID& id) { return !there(id); }), v->end());
        }
        dropWindows();   // the worker left this list alone until now
    }
    // ---- adding and removing desktops. Not while a desktop slides: the row is laid out anew when the
    // shell's list changes. The desktop on show is left first, so it is seen sliding away.
    void AddDesk() { if (CanAdd() && deskN + addPend < kMaxDesks) ++addPend; }
    void RemoveDesk(int i) {
        if (!canEdit || i < 0 || i >= deskN || i >= (int)desks.size() || Going(i)) return; int to = -1; for (int j = i - 1; j >= 0 && to < 0; --j) if (!Going(j)) to = j; for (int j = i + 1; j < deskN && to < 0; ++j) if (!Going(j)) to = j;
        if (to < 0) return; rmPend.push_back(desks[i].id); if (i == curDesk) SwitchTo(to);   // the last one stays
    }
    void EditDue() {
        if (!rmSent.empty() && NowMs() - rmAt > 2000) { rmSent.clear(); dirty = true; }   // the shell did not do it: the tile is as it was
        if ((!addPend && rmPend.empty()) || live < 0 || live != curDesk || deskS.x != (float)curDesk) return;
        for (const GUID& id : rmPend) { g_desks.Remove(id); rmSent.push_back(id); rmAt = NowMs(); } rmPend.clear(); for (; addPend > 0; --addPend) g_desks.Create();
    }

    // ---- mouse pointer. On some machines the system pointer ends up in the captured desktop and so in
    // the view a second time. While the view is up the system one is off and this one is drawn.
    bool PointerPos(POINT& p) const {
        CURSORINFO c{sizeof c}; if (!g_ownPtr || !g_over || !GetCursorInfo(&c) || (c.flags & CURSOR_SUPPRESSED)) {   // suppressed: touch or pen
            p = {-1, -1}; return false; }
        p = {c.ptScreenPos.x - od.DesktopCoordinates.left, c.ptScreenPos.y - od.DesktopCoordinates.top}; return true;
    }
    // While a window is dragged by its title bar onto the monitor with the view, the mouse is that program's and so is the pointer: the
    // view cannot turn it off, and it would be in the captured desktop again. Then it is hidden for all programs, as a magnifier does it,
    // until the button is let go of or the mouse leaves the view. Windows shows it again by itself if this process ends. The view draws
    // what the other program has as its pointer, which says for a file whether it can be dropped.
    bool ptrHid = false; Pointer theirs; HCURSOR theirsIs = nullptr;
    void HidePointer(bool hide) { static const bool can = MagInitialize() != FALSE; if (hide == ptrHid || !can || !MagShowSystemCursor(!hide)) return; ptrHid = hide; dirty = true; }
    void OthersPointer() {
        CURSORINFO c{sizeof c}; if (!g_ownPtr || !GetCursorInfo(&c)) { if (ptrHid) HidePointer(false); return; } const bool in = PtInRect(&od.DesktopCoordinates, c.ptScreenPos) != FALSE;
        if (ptrHid) { if (!in) g_over = false; if (!in || g_ours) { HidePointer(false); return; } }
        else if (in && !g_held && c.hCursor && c.flags == CURSOR_SHOWING && ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000)) { g_ours = false; theirsIs = nullptr; HidePointer(true); if (ptrHid) g_over = true; }
        if (ptrHid && c.hCursor && c.hCursor != theirsIs) { theirsIs = c.hCursor; theirs = Pointer{}; if (theirsIs != LoadCursorW(nullptr, IDC_ARROW)) PointerPicture(dev.Get(), theirsIs, theirs); dirty = true; }   // the arrow there is already, in the size for this monitor
    }
    bool PointerDue() { POINT p; PointerPos(p); if (p.x == ptrAt.x && p.y == ptrAt.y) return false; ptrMoved = NowMs(); return true; }
    void DrawPointer() {
        if (!PointerPos(ptrAt)) return; const Pointer& k = ptrHid && theirs.srv ? theirs : ptr[g_hand ? 1 : 0]; ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);
        Quad(Base(MakePlane(Pose{}, (float)W, (float)H, D), ptrAt.x - k.hx + k.w * .5f - W * .5f, ptrAt.y - k.hy + k.h * .5f - H * .5f, k.w * .5f, k.h * .5f, 0, 0, 6), k.srv.Get());
    }

    void PutPointer(const Pointer& k, POINT at) { ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);
        Quad(Base(MakePlane(Pose{}, (float)W, (float)H, D), at.x - k.hx + k.w * .5f - W * .5f, at.y - k.hy + k.h * .5f - H * .5f, k.w * .5f, k.h * .5f, 0, 0, 6), k.srv.Get()); }

#ifdef DESKTOPTILT_RECORDING
    // ---- recording. What the screen shows, with the mouse pointer: the view's own picture while it is
    // up, the captured desktop otherwise.
    ComPtr<ID3D11Texture2D> recT; ComPtr<ID3D11RenderTargetView> recR; std::map<HCURSOR, Pointer> sysPtr; POINT recAt{-1, -1}; HCURSOR recCur = nullptr;
    void ToggleRecording() {
        if (g_rec.Busy()) { g_rec.Stop(); return; } // The size and format come from a first picture, as when the view opens: it may never have been up, or the display mode has changed since.
        if (!open) { int r = CAP_NONE; if (OpenDup()) for (int i = 0; i < 20 && r != CAP_NEW && r != CAP_ECHO; ++i) if ((r = Capture(50, true)) == CAP_LOST) break; if (r != CAP_NEW && r != CAP_ECHO) { Log(L"recording: no desktop picture (%d)", r); dup.Reset(); RecordingEnded(false, L""); return; } }
        Config rc; rc.Reload();   // as the file is now; the view may not have been up since it changed
        std::wstring dir; { std::string s = rc.S("record_folder", ""); if (!s.empty()) { const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); dir.resize(n); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &dir[0], n); } else { PWSTR v = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &v))) dir = std::wstring(v) + L"\\DesktopTilt"; CoTaskMemFree(v); } }
        SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr); SYSTEMTIME t0; GetLocalTime(&t0); wchar_t name[64]; swprintf_s(name, L"\\DesktopTilt %04d-%02d-%02d %02d-%02d-%02d.mp4", t0.wYear, t0.wMonth, t0.wDay, t0.wHour, t0.wMinute, t0.wSecond);
        g_rec.Start(dev.Get(), W, H, (int)rc.F("record_fps", 60, 10, 240), rc.F("record_mbps", 40, 2, 300), dir + name); recAt = {-1, -1}; recNew = recFresh = !open;
    }
    void RecordPicture(ID3D11Texture2D* from) {
        if (!g_rec.Fits(W, H)) { g_rec.Stop(); return; } if (!recT) { CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_TYPELESS, W, H, 1, 1, D3D11_BIND_RENDER_TARGET); CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB); if (FAILED(dev->CreateTexture2D(&td, nullptr, &recT)) || FAILED(dev->CreateRenderTargetView(recT.Get(), &rd, &recR))) { g_rec.Stop(); return; } }
        CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, fmt == DXGI_FORMAT_R16G16B16A16_FLOAT ? fmt : from == desk.Get() ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM, 0, 1); ComPtr<ID3D11ShaderResourceView> sv; if (FAILED(dev->CreateShaderResourceView(from, &vd, &sv))) { g_rec.Stop(); return; }
        // A back buffer can only be read as plain numbers, which are then written as they are.
        ComPtr<ID3D11RenderTargetView> plain; ID3D11RenderTargetView* r = recR.Get(); if (vd.Format == DXGI_FORMAT_B8G8R8A8_UNORM) { CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, DXGI_FORMAT_B8G8R8A8_UNORM); dev->CreateRenderTargetView(recT.Get(), &rd, &plain); r = plain.Get(); }
        ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(1, &r, nullptr); D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(nullptr, nullptr, ~0u); ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); const float w0 = white; if (fmt != DXGI_FORMAT_R16G16B16A16_FLOAT) white = 1; CB k{}; k.scr[0] = white; SetCB(k); Bind(vsFull.Get(), psRec.Get(), sv.Get()); ctx->Draw(3, 0); ctx->PSSetShaderResources(0, 1, &none);
        CURSORINFO c{sizeof c}; if (!(open && g_ownPtr) && GetCursorInfo(&c) && c.flags == CURSOR_SHOWING && c.hCursor) {
            if (sysPtr.size() > 64) sysPtr.clear(); auto i = sysPtr.find(c.hCursor); if (i == sysPtr.end()) { Pointer p; PointerPicture(dev.Get(), c.hCursor, p); i = sysPtr.emplace(c.hCursor, p).first; }
            if (i->second.srv) { r = recR.Get(); ctx->OMSetRenderTargets(1, &r, nullptr); if (fmt == DXGI_FORMAT_R16G16B16A16_FLOAT) white = 1; PutPointer(i->second, {c.ptScreenPos.x - od.DesktopCoordinates.left, c.ptScreenPos.y - od.DesktopCoordinates.top}); }
        }
        white = w0; ctx->OMSetRenderTargets(0, nullptr, nullptr); g_rec.Push(ctx.Get(), recT.Get());
    }
    void RecordDesktop() {   // the view is not up
        if (D == 1) D = t.eye * W; const int r = Capture(8, false); if (r == CAP_LOST) { Sleep(8); return; }
        if (dupW != W || dupH != H) { Log(L"recording: the screen is now %dx%d, stopping", dupW, dupH); g_rec.Stop(); Sleep(8); return; }   // a still desktop may send no picture for long
        if (r != CAP_NONE) recNew = recFresh = true; if (!recFresh) return;   // not a picture from before the recording
        CURSORINFO c{sizeof c}; GetCursorInfo(&c); if (c.ptScreenPos.x != recAt.x || c.ptScreenPos.y != recAt.y || c.hCursor != recCur) recNew = true;
        if (recNew && g_rec.Wants()) { recNew = false; recAt = c.ptScreenPos; recCur = c.hCursor; RecordPicture(desk.Get()); }
    }
    bool recNew = false, recFresh = false;
#endif

    void Draw() {
        if (taskbarMs) ctx->PSSetShaderResources(1, 1, pic[live].srv.GetAddressOf());
        DrawScene(); DrawFind(); MenuDraw(); DrawPointer();
        if (taskbarMs) { ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(1, 1, &none); }
    }
    void DrawScene() {
        if (drag) drag->m = dragAt = MouseAt();   // as late as the pointer itself, so they stay together
        const float gs = gridS.x, u = std::clamp(main.x, 0.f, 1.f) * gs; if (u > .0005f && !Landed()) Soften(u, Smooth(0, .12f, u) * bareS.x);   // how far out the grid is
        ID3D11RenderTargetView* r = rtv.Get(); ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(1, &r, nullptr);
        D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (Landed()) { CB k{}; k.prm[0] = fakeLinear; SetCB(k); Bind(vsFull.Get(), psExact.Get(), deskSrv.Get()); ctx->Draw(3, 0); return; }
        { CB k{}; k.col[3] = t.back + (t.gBack - t.back) * gs; k.scr[0] = white;   // in the grid layout the desktop itself is out of focus: what is around it is darker, or the two would look the same
          SetCB(k); Bind(vsFull.Get(), psBack.Get(), blurS[0].Get()); ctx->Draw(3, 0); }
        ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);

        // the desktop
        const float p = main.x, pc = std::clamp(p, 0.f, 1.f); const Pose ps = Lerp(Pose{}, DeskPose(), p); const Plane pl = MakePlane(ps, (float)W, (float)H, D);
        const bool plain = g_altView && !t.altBack;   // the desktop stays as it is
        const float aS = At().aS, size = aS + (GridScale() - aS) * gs, soft = plain ? 0.f : Smooth(0, .3f, u) * joinS.x, lum = plain ? 1.f : 1 - (1 - t.gDim) * Smooth(0, .7f, u) * joinS.x;   // in the grid layout it goes out of focus and dark, once the windows have left it
        const float hw = W * .5f, hh = H * .5f, rad = plain ? 0.f : t.radius * S * Smooth(0, .5f, pc) / std::max(.3f, size);
        Shadow(pl, 0, 0, hw, hh, rad, 120 * S, 34 * S * pc, t.shadow * Smooth(0, .4f, pc));
        if (soft < .999f) for (int i = 0; i < deskN; ++i) {
            const float off = (i - deskS.x) * 1.012f; if (std::fabs(off) >= 1) continue; ID3D11ShaderResourceView* sv = DeskPic(i); if (!sv) continue;
            CB k = Base(pl, 0, 0, hw, hh, rad, 2, 0); k.uvx[2] = -off; k.col[0] = k.col[1] = k.col[2] = lum; BlendTaskbar(i, k); Quad(k, sv);
        }
        if (u > .0005f && soft < .999f) { std::lock_guard<std::mutex> l(setM); Unpaint(pl, u, lum, rad); }
        if (soft > .001f) { CB k = Base(pl, 0, 0, hw, hh, rad, 2, 0); k.col[0] = k.col[1] = k.col[2] = lum; k.col[3] = soft; Quad(k, softS[0].Get()); }

        const float vis = Smooth(.02f, .35f, pc), row = vis * (1 - .5f * findA.x);   // nothing extra is left on screen when the desktop lands; row: the desktops step back while a window is looked for, but not while one is dragged there
        const Plane rp = RowPlane(); const float tw = TileW() * S * .5f, th = tw * H / W;
        for (int i = 0; i < deskN; ++i) {
            const float in = tile[i].x, a = std::clamp(in * 1.4f, 0.f, 1.f) * row * (Going(i) ? .4f : 1.f); if (a <= .001f) continue;
            const float x = tileX[i].x, y = (1 - in) * 90 * S, h = tileHover[i].x, g = 1 + .035f * h, w = tw * g, he = th * g, rr = 10 * S; const float act = std::clamp(1 - std::fabs(deskS.x - i), 0.f, 1.f);
            Shadow(rp, x, y, w, he, rr, 30 * S, 8 * S, .35f * a);
            if (auto* sv = DeskPic(i)) { CB k = Base(rp, x, y, w, he, rr, 2, 0); k.col[3] = a; k.prm[3] = h; BlendTaskbar(i, k); Quad(k, sv); }
            else { CB k = Base(rp, x, y, w, he, rr, 2, 5); k.col[0] = k.col[1] = k.col[2] = .02f; k.col[3] = a; Quad(k, nullptr); }
            if (act > 0) Ring(rp, x, y, w + 3 * S, he + 3 * S, rr + 3 * S, 3 * S, a * act, 1, 1, 1); if (const float o = tileDrop[i].x; o > .01f) Ring(rp, x, y, w + 4 * S, he + 4 * S, rr + 4 * S, 4 * S, a * o);   // a window would go there
            if (label[i].srv) { CB k = Base(rp, x, y + he + 24 * S, t.NameW(deskN, W / S) * .5f * S, 15 * S, 0, 0, 4); k.col[3] = a * (.6f + .4f * act); Quad(k, label[i].srv.Get()); }
            if (canEdit && deskN > 1 && !drag && (h > .01f || tileShade[i].x > .01f) && !Going(i)) {   // the cross. The picture under it can be of any colour: its top is darkened, to keep the icon readable
                const Btn b = TileButton(tw, th); const float v = a * h, bx = x + b.x * g, by = y + b.y * g, bh = b.h * g;
                { CB k = Base(rp, x, y, w, he, rr, 2, 7); k.prm[3] = he * 1.7f; k.scr[3] = .3f; k.col[3] = a * tileShade[i].x; Quad(k, nullptr); }
                if (auto* s = icon[0].srv.Get()) for (int e = 0; e < 4; ++e) { const float o = .9f * S; CB k = Base(rp, bx + (e == 0 ? -o : e == 1 ? o : 0), by + (e == 2 ? -o : e == 3 ? o : 0), bh, bh, 0, 0, 4); k.col[0] = k.col[1] = k.col[2] = 0; k.col[3] = .28f * v * (1 - tileHot[i].x); Quad(k, s); }   // a thin dark edge
                Face(rp, bx, by, bh, bh, 6 * S, 0, tileHot[i].x, v, 1);
            }
        }
        if (const float a = std::clamp(plus.x * 1.4f, 0.f, 1.f) * row; a > .001f) { const float h = PlusH(); Face(rp, plusX.x, (1 - plus.x) * 90 * S, h, h * .75f, 10 * S, 3, plusHover.x, a); if (const float o = tileDrop[kMaxDesks].x; o > .01f) { const float w = h + (tw - h) * o, v = h + (th - h) * o; Ring(rp, plusX.x - h + w, 0, w + 4 * S, v + 4 * S, 14 * S, 4 * S, a * o); } }   // a new desktop
        const Plane colP = ColPlane(), pinP = PinPlane(); std::lock_guard<std::mutex> l(setM); const float tilt = 1 - Smooth(0, .6f, gs);   // the columns belong to the tilt layout
        // A stack is drawn from the back, and one that is spread out after everything else: it lies over the pinned column.
        std::vector<std::pair<int, Card*>> cards, wide; if (tilt > .001f) for (int q = 0; q < kSets; ++q) for (auto& c : sets[q]) {
            if (q >= kMaxDesks || c->gn < 2 || c->pinned) { cards.push_back({q, c.get()}); continue; } if (c->si) continue; auto& to = c->app == fan || c->stk.x < .97f ? wide : cards; const size_t at = to.size(); for (auto& o : sets[q]) if (o->gn > 1 && !o->pinned && o->app == c->app) to.insert(to.begin() + at, {q, o.get()}); }
        std::stable_partition(wide.begin(), wide.end(), [&](auto& k) { return k.second->app != fan; });
        cards.insert(cards.end(), wide.begin(), wide.end()); std::stable_partition(cards.begin(), cards.end(), [&](auto& k) { return !OnTop(*k.second); });
        auto grow = [&](const Card& c) { return (1 + .022f * c.hover.x * (c.gn > 1 && !c.pinned ? c.stk.x : 1)) * (1 - kStackLess * std::min(c.si, 2) * c.stk.x); };   // not in one that is spread out: it would lie over its neighbour
        std::vector<CB> rings;   // around what is to be seen of a card, so over the one that covers the rest of it
        for (size_t n = 0; n < cards.size(); ++n) { const int q = cards[n].first; Card* c = cards[n].second; roof = c->carry ? 0 : BarIn();
            Plane cp = c->pin ? pinP : colP; float a = std::clamp(c->in.x * 1.5f, 0.f, 1.f) * vis * tilt * (1 - .6f * c->dim.x); if (a <= .001f) continue; float y = c->pos.x - scroll[q].x; const float lim = ColH() * S * .5f;
            a *= (c->carry ? 1 : EndFade(*c, y, lim)) * (c->si > 2 ? 1 - c->stk.x : 1); if (a <= .001f) continue;
            float x = ((1 - c->in.x) * (c->pinned ? -.8f : c->pin ? .5f : 1) + gs) * t.slide * S + c->ox.x, g = grow(*c), size = 1, whole = a;   // whole: for its picture, which is what is left when it has landed on a desktop
            if (c->carry) { const Held p = Hold(*c, c->pin ? PinPose() : ColPose(), x, y, c->tw > 0 ? c->tw : c->w, c->ty); cp = p.pl; x = p.x; y = p.y; g *= size = p.g; whole = a *= p.a; a *= 1 - Smooth(.3f, .9f, p.fly); }
            const float w = c->w * .5f * g, h = c->h * .5f * g, rr = (c->pin ? 11 : 16) * S * size;   // to and from the pinned column
            Shadow(cp, x, y, w, h, rr, 46 * S, 14 * S, .42f * a); Picture(cp, x, y, w, h, rr, a * (c->gn > 1 ? 1 : t.cardAlpha), c->base.srv.Get(), true, c->hover.x);   // in a stack nothing shines through
            float room = w * 2; if (c->gn > 1 && c->si && !c->pinned && n + 1 < cards.size()) { const Card& o = *cards[n + 1].second; if (o.gn > 1 && o.app == c->app) room = std::clamp(o.ox.x - o.w * .5f * grow(o) - (c->ox.x - w), 0.f, w * 2); }   // how much of it is to be seen, from the left
            if (auto* s = c->tlab.srv.Get()) {   // the title, in what room there is; it makes way for the buttons
                float len = std::min(c->tlw * g, room - (c->tlx + 8 * S) * g); if (c->hwnd && q != kSetGone && HasButtons(*c) && !Low(*c)) { const Btn b = Button(*c, 2); len += std::min(0.f, (b.x - b.h - 6 * S + c->w * .5f - c->tlx) * g - len) * c->hover.x; }
                if (len > 4 * S) { CB k = Base(cp, x - w + c->tlx * g + len * .5f, y - h + c->tlh * .5f * g, len * .5f, c->tlh * .5f * g, 0, 0, 9); k.uvx[0] = len / (c->tlw * g); k.prm[3] = std::clamp(c->tlw * g - len, .01f, 18 * S); k.col[0] = .89f; k.col[1] = .90f; k.col[2] = .91f; k.col[3] = .95f * a; Quad(k, s); }
            }
            if (c->cap && c->cap->srv && c->tw > 0) {
                // The whole window, as large as it fits. The card has its shape, but for a pixel or so, which is not worth a gap.
                const float ar = (float)c->cap->tw / c->cap->th, bx = c->tw / c->th, r2 = (c->pin ? 6 : 9) * S * size, gain = hdr ? t.hdrGain : 1; const bool same = std::fabs(ar / bx - 1) < .02f; const float pw = !same && ar < bx ? c->th * ar : c->tw, phh = !same && ar > bx ? c->tw / ar : c->th;
                CB k = Base(cp, x + c->tx * g, y + c->ty * g, pw * .5f * g, phh * .5f * g, r2, 2, 0); if (same) { k.uvx[0] = std::min(1.f, bx / ar); k.uvx[1] = std::min(1.f, ar / bx); } k.col[0] = k.col[1] = k.col[2] = gain; k.col[3] = whole * c->fade.x; Quad(k, c->cap->srv.Get());
            }
            if (c->gn > 1 && c->si) Plate(cp, x, y, w, h, rr, c->si, a * c->stk.x); if (c->gn > 1) Ring(cp, x, y, w, h, rr, 1 * S, .10f * a * (1 - c->stk.x), 1, 1, 1);   // a line only where they lie over one another
            if (c->gn > 1 && !c->si) Badge(cp, x + (c->tw * .5f - 27 * S) * g, y + (c->ty + c->th * .5f - 20 * S) * g, c->gn, true, a * c->stk.x); if (c->num && t.pinDigits) Badge(cp, x + (18 * S - c->tw * .5f) * g, y + (c->ty + c->th * .5f - 18 * S) * g, c->num, false, a);
            if (c->hwnd && c->hover.x > .01f && q != kSetGone && HasButtons(*c)) {   // the buttons, at the end of what is to be seen of it
                const float v = a * c->hover.x, lift = .035f * c->hover.x; const Btn b1 = Button(*c, 1), b2 = Button(*c, 2); const float x0 = (b2.x - b2.h - 5 * S) * g, x1 = (b1.x + b1.h) * g;
                if (Low(*c)) { CB k = Base(cp, x + (x0 + x1) * .5f, y + b1.y * g, (x1 - x0) * .5f + 1 * S, b1.h * g + 1 * S, 8 * S, 2, 5); k.col[0] = .0137f + lift; k.col[1] = .0152f + lift; k.col[2] = .0194f + lift; k.col[3] = .9f * v; Quad(k, nullptr); }   // over the picture, which can be of any colour
                for (int i = 1; i <= 2; ++i) { const Btn& b = i == 1 ? b1 : b2; Face(cp, x + b.x * g, y + b.y * g, b.h * g, b.h * g, 6 * S, i == 1 ? 0 : c->pin ? 2 : 1, c->hot[i - 1].x, v); }
            }
            auto around = [&](float out, float wide, float r, float gr, float b, float o) {
                const bool part = room < w * 2 - .5f; const float l = x - w - out, e = part ? x - w + room - wide : x + w + out; if (e - l < 8 * S) return;
                CB k = Base(cp, (l + e) * .5f, y, (e - l) * .5f, h + out, std::min(rr + out, (e - l) * .5f), wide + 3, 3); k.prm[3] = wide; k.col[0] = r; k.col[1] = gr; k.col[2] = b; k.col[3] = o; if (part) rings.push_back(k); else Quad(k, nullptr);
            };
            if (c->stuck) around(2 * S, 3 * S, 1, .42f, .03f, a);   // asked to close, but it wants something first
            const bool sel = c == selCard.get() || Chosen(*c); if (sel) around(3 * S, 3.5f * S, .30f, .62f, 1, a);
        }
        for (auto& k : rings) Quad(k, nullptr); roof = BarIn();
        const bool two = lv.x > .01f; if (u > .0005f) DrawGrid(ps, u, two ? 0 : 2); Bar(gMax, gscroll, u);
        if (two && u > .0005f) { Veil(bb.Get(), r, std::clamp(lv.x, 0.f, 1.f)); DrawGrid(ps, u, 1); Bar(lMax, lscroll, u * lv.x); }
        roof = 0; if (!carries.empty() && u > .0005f) DrawGrid(ps, u, 3);
    }
    struct Btn { float x, y, h; };   // centre, relative to the card, and half size
    void Bar(float gMax, const Spring& gscroll, float u) {
        if (gMax > 0 && u > .5f) { const float ah = gBot - gTop, th = std::max(40 * S, ah * ah / (ah + gMax)); CB k = Base(MakePlane(Pose{}, (float)W, (float)H, D), W * .5f - 24 * S, gTop + (ah - th) * std::clamp(gscroll.x / gMax, 0.f, 1.f) + th * .5f, 2.5f * S, th * .5f, 2.5f * S, 2, 5); k.col[3] = .3f * Smooth(.5f, 1, u); Quad(k, nullptr); }   // where the view is in the rows
    }
    // ---- input
    Btn Button(const Card& c, int i) const { const float m = c.pin ? 17.f : 25.f, step = c.pin ? 26.f : 36.f; return {(c.si && c.vis > 0 ? c.vis - c.w * .5f : c.w * .5f) - (m + (i - 1) * step) * S, -c.h * .5f + (c.pin ? 17 : Low(c) ? 68 : 22) * S, (c.pin ? 12 : 16) * S}; }
    // The cards of a stack that is spread out always lie in the same order: none comes to the front for being under the mouse or chosen.
    // Low: too little is to be seen of it for its title and the buttons side by side, so they are below the title.
    bool Low(const Card& c) const { return c.si && c.vis > 0 && c.vis < 188 * S; }
    bool HasButtons(const Card& c) const { return c.gn < 2 || (c.stk.target < .5f && (!c.si || c.vis > 84 * S)); }   // not a stack: which window would they be for. Of one that is spread out, at the end of what is to be seen of each
    float Scr(const Card& c) const { return c.up ? lscroll.x : gscroll.x; }
    std::shared_ptr<Card> hotCard;
    // part: 0 the card, 1 close, 2 pin
    Btn GridBtn(float hw, float hh, int i) const { return {hw - (g_altView ? 20 : 15 + (i - 1) * 30) * S, -hh - LabH() * .5f, (g_altView ? 18 : 12) * S}; }   // in the grid layout: above the right end of the window, 1 close, 2 pin
    bool HitGrid(float mx, float my, int& set, std::shared_ptr<Card>& c, int& part) {
        const float x = mx - W * .5f, y = my - H * .5f; if ((level.empty() ? gMax : lMax) > 0 && (y < gTop - 6 * S || y > gBot + 6 * S)) return false;   // rows that are out of the room
        for (auto& q : Cells()) { if (!q->gplaced || q->in.x <= .5f || q->carry) continue; const bool many = q->gn > 1 && !q->up; const float more = many ? 1.f : 0.f, hw = q->gw.x * .5f, hh = hw / Shape(*q), dx = x - q->gx.x, dy = y - (q->gy.x - Scr(*q)); if (dx <= -hw || dx >= hw || dy >= hh + 18 * S * more || dy <= -hh - LabH()) continue;
            c = q; set = q->pin ? (int)kSetPin : curDesk; part = 0; if (!many) for (int i = 1; i <= (g_altView ? 1 : 2); ++i) { const Btn b = GridBtn(hw, hh, i); if (std::fabs(dx - b.x) < b.h + 3 * S && std::fabs(dy - b.y) < b.h + 3 * S) part = i; } return true; }
        return false;
    }
    bool HitCard(float mx, float my, int& set, std::shared_ptr<Card>& c, int& part) {
        if (OnBar(mx, my)) return false; if (grid) return !layout && gridS.x > .5f && main.x > .5f && HitGrid(mx, my, set, c, part);
        for (int k = 0; k < (layout ? 1 : 2); ++k) {
            set = k ? kSetPin : layout ? kSetB : curDesk; float x, y; if (!Unproject(k ? PinPlane() : ColPlane(), mx, my, (float)W, (float)H, x, y) || std::fabs(y) > ColH() * S * .5f + (Peeks(k == 1) ? kPeek * S : 20)) continue;
            for (auto& q : sets[set]) { const float dy = y - (q->pos.x - scroll[set].x);
                if (q->pinned || q->carry || !q->hit || q->in.x <= .5f || std::fabs(dy) >= q->h * .5f) continue;
                const bool many = q->gn > 1, out = many && q->stk.target < .5f; if (many && !out && q->si) continue; const float at = q->ox.target, l = at - q->w * .5f - (many && !out ? 26 * S : 0), r = out && q->si ? at - q->w * .5f + q->vis : at + q->w * .5f; if (x <= l || x >= r) continue;   // of each card in a stack that is spread out, what is to be seen of it
                c = q; part = 0; if (q->hwnd && HasButtons(*q)) for (int i = 1; i <= 2; ++i) { const Btn b = Button(*q, i); if (std::fabs(x - at - b.x) < b.h + 2 * S && std::fabs(dy - b.y) < b.h + 2 * S) part = i; } return true; }
        }
        return false;
    }
    // What is left of a card at an end of its column (y: from the middle of it, lim: half its height). The next window shows there,
    // faded, down to the edge of the screen, so that one can see that there are more. Not in the pinned column, and not on a narrow
    // screen, where the desktops are right below: there a card is gone soon after the end.
    static constexpr float kPeek = 130;
    bool Peeks(bool pin) const { return !pin && W / S >= Places::kWide; }
    float EndFade(const Card& c, float y, float lim) const {
        y = std::fabs(y) - lim; if (!Peeks(c.pin)) return Smooth(60 * S, -10 * S, y + c.h * .15f);
        const float t = std::clamp((c.h * .5f + kPeek * S - y) / (std::min(c.h, 292 * S) * .65f + (kPeek + 10) * S), 0.f, 1.f); return t * (2 - t);   // by how much of it is inside: a high one counts as an ordinary one
    }
    // The height of the columns, at a height of 1440. With the field of the search at the top they end below it, also at their right edge, which comes closer.
    float ColH() const { const Places at = At(); if (W / S < Places::kWide) return at.colH; const float d = t.eye * W; return Seeking() && d > 0 ? std::min(t.colH, (1440 - 2 * kRoof) * (1 - t.colW * .5f * S * std::fabs(std::sin(t.colYaw * 3.14159265f / 180)) / d)) : t.colH; }
    float MaxScroll(int q) const { float m = 0; for (auto& k : sets[q]) if (!k->pinned && k->hit) m = std::max(m, k->y + k->h * .5f - ColH() * S * .5f); return m > 1 ? m : 0; }

    // ---- the search (keyboard = search, shell.h)
    // What is typed is looked for in the titles of the windows of this desktop and of the pinned ones (find.h). The ones that have it stay,
    // each by itself also where they were stacked, and close up; the others go, and are neither clicked nor chosen with a key. The best
    // of them is the chosen one, so Enter switches to it. Card::hit says it to all that lays the windows out, here and in the worker.
    static std::wstring Plain(std::wstring q) { while (!q.empty() && q.back() == L' ') q.pop_back(); q.erase(0, q.find_first_not_of(L' ')); Lower(q); return q; }
    void Rate(Card& c) {   // setM held
        if (needle.empty() || !c.hwnd) { c.hit = -1; return; } if (c.keyLow.empty()) FindKeys(c.title, c.keyLow, c.keyIni); c.hit = FindScore(c.keyLow, c.keyIni, needle); if (!c.hit) c.sought = true;
    }
    bool Seeking() const { return t.search && !g_altView; }   // Alt+Tab has no search: its keys are for choosing, with Alt kept down
    void FindType(int a) {   // a character, -1 takes one back, -2 all of them
        if (!Seeking() || closing || layout || drag) return; std::lock_guard<std::mutex> l(setM);
        if (a > 0) { if (query.size() >= 40) return; query.push_back((wchar_t)a); } else if (query.empty()) return; else if (a == -1) query.pop_back(); else query.clear();
        barDirty = dirty = true; if (Plain(query) == needle) return; Search();   // a space at the end is nothing to look for yet
    }
    void Search() {   // setM held: what is looked for has changed
        needle = Plain(query); level.clear(); fan.clear(); navQ.clear(); pickPend = false; navWin = nullptr; navAt = -1; findNew = !needle.empty(); spotDesk = -1; dirty = barDirty = true;   // spotDesk: arranged by place, each goes near its own place again, not near where the last letter left it
        for (int q = 0; q <= kSetPin; ++q) { if (q == kSetB) continue; for (auto& c : sets[q]) { const bool away = !c->hit; Rate(*c); if (away && c->hit && c->in.x < .02f) c->gplaced = false; }
            Stack(sets[q], t.group); LayoutSet(sets[q], S, ColH(), q == kSetPin ? kPinGap : t.colGap); scroll[q].target = std::clamp(scroll[q].target, 0.f, MaxScroll(q)); }
    }
    std::shared_ptr<Card> Best() {   // setM held. Among equals the one used last, but the window one comes from only if there is no other
        const auto v = NavList(); int best = 0; for (auto& c : v) best = std::max(best, c->hit); if (!best) return nullptr; const HWND cur = Recent::Root(InFront()); std::shared_ptr<Card> any;
        for (HWND h : g_recent.Get()) for (auto& c : v) if (c->hit == best && Recent::Root(c->hwnd) == h) { if (h != cur) return c; if (!any) any = c; } for (auto& c : v) if (c->hit == best && Recent::Root(c->hwnd) != cur) return c; return any;
    }
    void FindDue() {   // setM held, the windows known: how many there are, and one of them is always the chosen one, unless the mouse has taken over
        if (needle.empty()) return; int hits = 0, all = 0; for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) if (c->hwnd && !c->pinned) { ++all; hits += c->hit > 0; } if (hits != barHits || all != barAll) { barHits = hits; barAll = all; barDirty = dirty = true; }
        if (drag) return; if (!findNew) { if (!navWin) return; for (auto& c : NavList()) if (c->hwnd == navWin && c->pin == navPin) return; } findNew = false; const auto k = Best(); if (!k) { navWin = nullptr; navAt = -1; return; }
        if (grid) LayoutGrid(); const auto v = Cells(); Take(*k, int(std::find(v.begin(), v.end(), k) - v.begin()));
    }
    // The field: a magnifier, what is typed, and how many windows have it. Nearly solid, as what is behind it may be
    // anything from black to a light grey: on the dark its edge tells it from the background, on the light its ground does. The texts have
    // 4.5 : 1 and more on it.
    void BuildBar() {
        barDirty = false; if (!dev) return;
        if (!barP.d2d) { if (!barP.Init(dev.Get())) return; } else barP.dev = dev.Get();
        const float bw = 720, bh = 52; Painter::Canvas k; if (!barP.Begin(k, bw, bh, 2)) return;
        k.Box(0, 0, bw, bh, bh * .5f, 0x868b94, 1);   // its edge
        k.Box(1.5f, 1.5f, bw - 3, bh - 3, (bh - 3) * .5f, 0x2b2e35, 1);   // the ground
        ComPtr<IDWriteFontCollection> fc; UINT32 at = 0; BOOL has = FALSE; if (barP.dw) barP.dw->GetSystemFontCollection(&fc); if (fc) fc->FindFamilyName(L"Segoe Fluent Icons", &at, &has);
        k.Text(L"\uE721", 18, 10, 26, 32, 15, 0xffffff, .75f, 1, 400, has ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets");
        if (query.empty()) k.Text(TR(L"输入以搜索窗口", L"Type to find a window"), 52, 10, 540, 32, 15, 0xffffff, .72f);
        else {
            std::wstring s = query; if (s.size() > 26) s = L"…" + s.substr(s.size() - 26);   // the end is what is being typed
            k.Text(s, 52, 10, 560, 32, 16, 0xffffff, .95f);
            k.Box(52 + k.Measure(s, 16) + 2, 16, 2, 20, 1, 0xffffff, .7f);   // the caret, after what has been typed
            if (needle.empty()) {} else if (barHits <= 0) k.Text(TR(L"没有匹配", L"no match"), 610, 10, 92, 32, 13, 0xff9d8d, 1, 2);
            else k.Text(std::to_wstring(barHits) + L" / " + std::to_wstring(barAll), 610, 10, 92, 32, 13, 0xffffff, .72f, 2);
        }
        findBar = barP.End(k);
    }
    // The field is at the top of the screen in all layouts, in the middle, and nothing lies under it: the desktop (PoseA, GridScale), the
    // columns (ColH) and the grid (GridRoom) begin below kRoof, and what is scrolled further up fades out there (roof).
    static constexpr float kBarY = 50, kBarW = 360, kBarH = 26, kRoof = 92;   // from the top to its middle, half its size, and from the top to all else, at a height of 1440
    float BarIn() const { return findS.x * Smooth(.4f, .85f, main.x); }   // it comes once the desktop has made room
    float BarS() const { return std::min(S, (W - 32 * S) / (2 * kBarW)); }   // smaller only on a screen that is narrower than the field
    bool OnBar(float mx, float my) const { return Seeking() && !layout && std::fabs(mx - W * .5f) < kBarW * BarS() && std::fabs(my - kBarY * S) < kBarH * BarS(); }   // a click there does nothing
    void DrawFind() {   // over all but the pointer
        if (findS.x <= .002f || Landed()) return; if (barDirty) BuildBar(); if (!findBar.srv) return;
        const Plane sp = MakePlane(Pose{}, (float)W, (float)H, D); const float hw0 = kBarW * BarS(), hh0 = kBarH * BarS(), y0 = kBarY * S - H * .5f, a0 = BarIn() * .97f;
        Shadow(sp, 0, y0 + 3 * S, hw0, hh0, hh0, 34 * S, 12 * S, .30f * a0);
        CB k = Base(sp, 0, y0, hw0, hh0, 0, 0, 8); k.col[3] = a0; Quad(k, findBar.srv.Get());
    }
    // ---- choosing with the keyboard: down the column, then down the pinned one, and round again
    bool Chosen(const Card& c) const { return navWin && c.hwnd == navWin && c.pin == navPin && !c.pinned && c.want; }
    // Every window: as Win+Tab, Tab goes through them, one by one also where they are stacked.
    std::vector<std::shared_ptr<Card>> NavList() { const bool g = grid; if (g && !level.empty()) return Cells(); std::vector<std::shared_ptr<Card>> v; if (!layout) for (int q : {g ? (int)kSetPin : curDesk, g ? curDesk : (int)kSetPin}) for (auto& c : sets[q]) if (c->hwnd && !c->pinned && c->hit) v.push_back(c); return v; }
    // As they are to be seen: of a stack one, the chosen one or the first. In the second level of the grid its windows alone. base: the first level of the grid, whatever is open, and of a stack its first window.
    std::vector<std::shared_ptr<Card>> Cells(bool base = false) {
        std::vector<std::shared_ptr<Card>> v; if (layout) return v; const bool g = grid || base; auto& d = sets[curDesk]; auto pins = [&] { for (auto& c : sets[kSetPin]) if (c->hwnd && c->hit) v.push_back(c); };
        if (g && !base && !level.empty()) { for (auto& c : d) if (c->up) v.push_back(c); return v; } if (g) pins();
        for (auto& c : d) { if (!c->hwnd || c->pinned || c->loose || !c->hit || (c->gn > 1 && c->si)) continue; if (c->gn < 2 || base) v.push_back(c); else if (auto f = FrontOf(c->app)) v.push_back(f); }
        if (!g) pins(); return v;
    }
    std::shared_ptr<Card> FrontOf(const std::wstring& app) { std::shared_ptr<Card> f; for (auto& c : sets[curDesk]) if (c->hwnd && !c->pinned && !c->loose && c->app == app && (!f || (c->hwnd == navWin && !navPin))) f = c; return f; }   // the chosen one, or the first
    void OpenLevel(const std::wstring& app) { lscroll = Spring{}; for (auto& c : sets[curDesk]) if (c->up) c->up = false; level = app; levelDesk = curDesk; levelAt = NowMs(); dirty = true; }   // setM held
    void Nav(int dir, bool tab) {   // setM held
        const auto v = tab ? NavList() : Cells(); const int n = (int)v.size(); if (!n) return; int i = -1; for (int k = 0; k < n; ++k) if (v[k]->hwnd == navWin && v[k]->pin == navPin) i = k;
        if (i >= 0) i = (i + dir + n) % n; else if (navWin) i = std::clamp(navAt, 0, n - 1);   // the chosen one has gone: its place
        else {
            i = dir > 0 ? 0 : n - 1;
            if (tab && dir > 0) {   // like Alt+Tab: the window used before this one. One just chosen may still be on its way to the front
                const HWND cur = Recent::Root(NowMs() - chosenAt < 600 ? chosen : InFront()); int at = -1; auto find = [&](auto f) { for (int k = 0; k < n && at < 0; ++k) if (f(Recent::Root(v[k]->hwnd))) at = k; };
                for (HWND h : g_recent.Get()) if (h != cur && at < 0) find([&](HWND r) { return r == h; }); find([&](HWND r) { return r != cur; }); if (at >= 0) i = at;
            }
        }
        Take(*v[i], i);
    }
    void ByKey() { byKey = true; dirty = true; if (GetCursorPos(&keyAt)) { keyAt.x -= od.DesktopCoordinates.left; keyAt.y -= od.DesktopCoordinates.top; } }
    void Take(const Card& c, int at) {   // it is the chosen one now, and scrolled to where it is to be seen
        ByKey(); navAt = at; navWin = c.hwnd; navPin = c.pin; const int q = navPin ? kSetPin : curDesk; const float lim = ColH() * S * .5f, top = c.y - c.h * .5f, bot = c.y + c.h * .5f; float& s = scroll[q].target; if (top - s < -lim) s = top + lim; if (bot - s > lim) s = bot - lim; s = std::clamp(s, 0.f, MaxScroll(q)); Reveal(c); dirty = true;
    }
    // In the tilt layout, left and right: along the windows of a stack, which is spread out to the left; past the last of them, or from
    // a card by itself, to the pinned column on the left of it, and back. No further than that: this never changes the desktop.
    void NavTilt(int dx) {   // setM held
        const auto v = Cells(); const int n = (int)v.size(); int i = -1; for (int k = 0; k < n; ++k) if (v[k]->hwnd == navWin && v[k]->pin == navPin) i = k; if (i < 0) { Nav(navWin ? 0 : 1, false); return; }
        const Card& k = *v[i]; ByKey(); if (k.gn > 1) for (auto& o : sets[curDesk]) if (o->hwnd && !o->pinned && o->app == k.app && o->si == k.si - dx) { Take(*o, i); return; }
        if ((dx < 0) == k.pin) return; auto at = [&](const Card& c) { return c.y - scroll[c.pin ? (int)kSetPin : curDesk].target; }; int to = -1; for (int j = 0; j < n; ++j) if (v[j]->pin != k.pin && (to < 0 || std::fabs(at(*v[j]) - at(k)) < std::fabs(at(*v[to]) - at(k)))) to = j;
        if (to >= 0) Take(*v[to], to);
    }
    void Reveal(const Card& c) {   // in the grid layout: the rows move until it is in the room
        const float gMax = c.up ? lMax : this->gMax; if (gMax <= 0) return; const float hh = c.gw.target * .5f / Shape(c), t0 = c.gy.target - hh - LabH() - 8 * S, b0 = c.gy.target + hh + 8 * S; float& s = (c.up ? lscroll : gscroll).target; if (b0 - s > gBot) s = b0 - gBot; if (t0 - s < gTop) s = t0 - gTop; s = std::clamp(s, 0.f, gMax);
    }
    // In the grid layout: left and right go through the windows as one reads them, up and down to the nearest one in the next row, and round.
    void NavGrid(int dx, int dy) {   // setM held
        const auto v = Cells(); const int n = (int)v.size(); if (!n) return; int i = -1; for (int k = 0; k < n; ++k) if (v[k]->hwnd == navWin && v[k]->pin == navPin) i = k;
        if (i < 0) i = navWin ? std::clamp(navAt, 0, n - 1) : dx + dy > 0 ? 0 : n - 1;
        else if (spotted && level.empty()) { std::vector<SpreadBox> o; for (auto& c : v) o.push_back({c->gx.target, c->gy.target, c->gw.target, c->gw.target / Shape(*c)}); const int s = dx + dy > 0 ? 1 : -1; for (int k = std::abs(dx + dy); k > 0; --k) { const int to = SpreadGo(o, i, dx ? s : 0, dx ? 0 : s); if (to < 0) break; i = to; } }   // no rows: the nearest one that way, and no further than the last
        else if (dx) i = (i + dx + n) % n;
        else { std::vector<float> rows; for (auto& c : v) if (rows.empty() || std::fabs(rows.back() - c->gy.target) > 1) rows.push_back(c->gy.target);
            const int R = (int)rows.size(); int r = 0; for (int k = 0; k < R; ++k) if (std::fabs(rows[k] - v[i]->gy.target) <= 1) r = k; r = (r + dy + R) % R; const float x0 = v[i]->gx.target; float best = 1e9f;
            for (int k = 0; k < n; ++k) if (std::fabs(v[k]->gy.target - rows[r]) <= 1 && std::fabs(v[k]->gx.target - x0) < best) { best = std::fabs(v[k]->gx.target - x0); i = k; } }
        ByKey(); navAt = i; navWin = v[i]->hwnd; navPin = v[i]->pin; Reveal(*v[i]);
    }
    void SetClosing(bool x) { if (x && !closing && g_altView && main.x < .5f) main = Spring{}; closing = x; g_closing = x; PostMessageW(g_hwnd, WM_APP_NAV, !x, 0); }   // the letters go back to the window at once
    // The window comes to the front underneath while the desktop flies back. If it is gone by now, look again.
    void Choose(const Card& k) {
        if (!IsWindow(k.hwnd)) { WorkSoon(); if (g_altView) SetClosing(true); return; }
        if (k.pin && k.desk >= 0 && k.desk < deskN && k.desk != curDesk) SwitchTo(k.desk);
        if (k.minimized) Queue(2);
        chosen = k.hwnd; chosenAt = NowMs(); if (slide && !swSeq) SendSwitch(); g_desks.Front(k.hwnd); SetClosing(true); if (grid) WorkSoon(1500);   // it flies back to where the window now is, in front
    }
    void Pick(bool leave, bool key) {   // leave: with nothing chosen, go back. key: a key of its own, not Win let go of: that one opens a stack first, and also takes what the mouse is on, once it has been moved there; Tab only if it took over from the keys
        std::shared_ptr<Card> k; if (!(leave && layout)) { std::lock_guard<std::mutex> l(setM); for (auto& c : NavList()) if (c->hwnd == navWin && c->pin == navPin) k = c; if (!k && key && !byKey && hotCard && hotCard->hwnd && (leave ? took : Moved())) k = hotCard; if (!k && key && !needle.empty()) k = Best(); if (k && key && grid && level.empty() && k->gn > 1) { OpenLevel(k->app); return; } }
        if (k) Choose(*k); else if (leave) SetClosing(true);
    }
    // The keys 1 to 0: the pinned windows, in the order they were pinned in.
    void PinDue() {
        if (!pinPend || closing) return; std::shared_ptr<Card> k; { std::lock_guard<std::mutex> l(setM); if (desks.empty() || !setReady[curDesk] || !setReady[kSetPin]) return; for (auto& c : sets[kSetPin]) if (c->num == pinPend) k = c; pinPend = 0; } if (k) Choose(*k);
    }
    void NavDue() {   // keys pressed before the cards were there
        PinDue();
        if ((navQ.empty() && needle.empty()) || closing) return; { std::lock_guard<std::mutex> l(setM); if (desks.empty() || !setReady[curDesk] || !setReady[kSetPin]) return; FindDue(); while (!navQ.empty()) { const NavKey k = navQ.front(); navQ.pop_front(); holdNav = k.kind == 1; if (!holdNav && !navWin && !byKey && hotCard && hotCard->hwnd && Moved()) { navWin = hotCard->hwnd; navPin = hotCard->pin; }   // on from where the mouse is
            if (k.kind == 2) { if (grid) NavGrid(k.d, 0); else NavTilt(k.d); } else if (grid && !k.kind) NavGrid(0, k.d); else Nav(k.d, k.kind == 1); } } if (pickPend) { pickPend = false; Pick(pickLeave, pickKey); }
    }
    // Asks the window, as its own close button would. The card goes when the window has gone.
    void CloseCard(Card& k, bool go = true) {   // go: to one that waits for the answer to a dialog. Not when it is one of several
        if (!IsWindow(k.hwnd)) { WorkSoon(); return; } if (!IsWindowEnabled(k.hwnd)) { if (go) Choose(k); else { std::lock_guard<std::mutex> l(setM); k.stuck = true; } return; }
        if (k.closeAt && NowMs() - k.closeAt < 1000) return;
        if (PostMessageW(k.hwnd, WM_CLOSE, 0, 0)) { std::lock_guard<std::mutex> l(setM); k.closeAt = NowMs(); k.stuck = false; } else { Log(L"cannot ask the window to close (%lu)", GetLastError()); std::lock_guard<std::mutex> l(setM); k.stuck = true; }
        WorkSoon(3000);
    }
    void TogglePin(const Card& k) {
        DWORD pid = 0; GetWindowThreadProcessId(k.hwnd, &pid); { std::lock_guard<std::mutex> l(setM); auto i = std::find_if(pins.begin(), pins.end(), [&](const Pin& p) { return p.h == k.hwnd; }); if (i != pins.end()) pins.erase(i); else pins.push_back({k.hwnd, pid}); } WorkSoon();
    }
    Btn TileButton(float tw, float th) const { const float h = std::min(12 * S, th * .45f), m = h * 17 / 12; return {tw - m, -th + m, h}; }   // the cross of a tile, relative to its centre: as on a pinned card
    // The row: a desktop, or deskN for the button that adds one. part: 1 = the cross that removes it.
    int HitTile(float mx, float my, int* part = nullptr) {
        if (part) *part = 0; if (g_altView || layout) return -1; float x, y; if (!Unproject(RowPlane(), mx, my, (float)W, (float)H, x, y)) return -1; const float tw = TileW() * S * .5f, th = TileH();
        for (int i = 0; i < deskN; ++i) if (tile[i].x > .5f && std::fabs(x - tileX[i].x) < tw && y > -th && y < th + 40 * S) { const Btn b = TileButton(tw, th); if (part && canEdit && deskN > 1 && !Going(i) && std::fabs(x - tileX[i].x - b.x) < b.h + 2 * S && std::fabs(y - b.y) < b.h + 2 * S) *part = 1; return i; }
        return CanAdd() && plus.x > .5f && std::fabs(x - plusX.x) < PlusH() + 2 * S && std::fabs(y) < PlusH() + 2 * S ? deskN : -1; }
    // Where the cards of the column lie sideways. A stack is spread out towards the middle of the screen, in what room there is
    // for it: each lies partly under the one before it, the more the more there are.
    static constexpr float kGridR = 12;   // the corners in the grid layout: rounder than those of a window, so nothing of what lies outside its own is to be seen
    static constexpr float kStackLess = .045f;   // each card in a stack is that much smaller than the one before it
    void AimStacks() {   // setM held
        const float far_ = At().fan * S;
        for (int q = 0; q < deskN; ++q) for (auto& c : sets[q]) {
            const bool many = c->gn > 1 && !c->pinned, wide = many && !grid && q == curDesk && !fan.empty() && c->app == fan; const float step = std::min(.62f * c->w, far_ / std::max(1, c->gn - 1)); const int k = std::min(c->si, 2);
            c->vis = wide && c->si ? step : 0; c->ox.target = !many ? 0 : wide ? -c->si * step : -k * (12 * S + c->w * kStackLess * .5f); c->stk.target = many && !wide && !(grid && c->up) ? 1.f : 0.f; c->top.target = c->gs ? 0.f : 1.f; if (!c->oplaced) { c->ox.Snap(); c->stk.Snap(); c->top.Snap(); c->oplaced = true; } }
    }
    bool HitDesk(float mx, float my) { float x, y; return grid || Unproject(MakePlane(Lerp(Pose{}, DeskPose(), main.x), (float)W, (float)H, D), mx, my, (float)W, (float)H, x, y) && std::fabs(x) < W * .5f && std::fabs(y) < H * .5f; }

    void Aim() {   // targets for everything that comes and goes
        const bool on = open && !closing; std::lock_guard<std::mutex> l(setM);
        for (int q = 0; q < kSets; ++q) { const bool here = on && setReady[q] && (layout ? q == kSetB : q == curDesk || q == kSetPin); int i = 0; for (auto& c : sets[q]) { const bool want = here && !c->pinned && c->hit; if (want != c->want) { c->want = want; c->delay = want && !grid ? (1 - std::clamp(c->in.x, 0.f, 1.f)) * (i * t.stagger + 50) : 0; } ++i; } }   // in the grid layout the windows are there at once: they are what is on the desktop
        for (int i = 0; i < kMaxDesks; ++i) { const bool want = on && !g_altView && !layout && i < deskN; if (want != (tile[i].target > .5f) && tileDelay[i] <= 0) { if (want) tileDelay[i] = (1 - std::clamp(tile[i].x, 0.f, 1.f)) * (i * t.stagger + 110) + .01f; else tile[i].target = 0; } if (!want) { tileDelay[i] = 0; tile[i].target = 0; } }
        AimRow(); plus.target = on && !layout && CanAdd() ? tile[deskN - 1].target : 0;   // comes with the last desktop
        AimStacks(); lv.target = grid && on && !level.empty() ? 1.f : 0.f;
        // The grid: where each window goes, and whether it may set off. One with a place on the desktop waits there for its picture.
        if (grid || gridS.x > 0) LayoutGrid(); else gMax = 0; bool all = setReady[curDesk] && setReady[kSetPin], pics = all; const bool late = NowMs() - g_openedAt > 450, shot = live == curDesk;   // late: no picture by now, it goes as its icon. shot: the screen's picture has it
        if ((all && !desks.empty()) || late) { joined = true; if (all && !sess.winAt) sess.winAt = NowMs(); } joinS.target = joined ? 1.f : 0.f;
        if (g_altView && joined && !altShow) { bool have = true; for (auto& c : sets[curDesk]) have &= !c->hwnd || c->minimized || (c->cap ? c->cap->srv != nullptr : c->capTried); altShow = have || NowMs() - g_openedAt > 120; }   // with the pictures of the windows, or they would come in one by one
        for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) { if (slide && grid && main.x > .99f) { c->rdy.target = 1; c->rdy.Snap(); } else if (shot || late || c->minimized || (c->cap ? c->cap->srv != nullptr : c->capTried)) c->rdy.target = 1; if (!c->hwnd || c->pinned || !Homed(*c, q)) continue; if (c->rdy.target < 1) all = false; if (!c->cap || !c->cap->srv) pics = false; }
        if (pics && !desks.empty() && !sess.picAt) sess.picAt = NowMs();
        bareS.target = all && !g_altView ? 1.f : 0.f; iconS.target = iconCap && iconCap->srv ? 1.f : 0.f;
    }
    bool Step(float dt) {   // true while anything moves
        const float ms = dt * 1000; bool mv = StepDrag(dt); mv |= StepMenu(dt); const bool out_ = !open || closing;
        // On the way back the spring aims a hair past the screen and is stopped there, instead of
        // creeping up on it: the last pixel would otherwise take as long as the first thousand.
        main.target = out_ ? -.003f : 1.f; if (g_hold != 1) main.Step(dt, Spring::Omega(g_altView ? (out_ ? 120.f : 180.f) : (out_ ? t.exit : t.enter)), out_ ? 1.f : t.damping); const bool cut = g_altView && !t.altIn && !out_; if (cut) { main.x = altShow ? 1.f : 0.f; main.v = 0; }
        const float dd = deskS.x - curDesk, side = dd > 0 ? 1.f : -1.f; deskS.target = out_ && dd != 0 ? curDesk - side * .003f : (float)curDesk; deskS.Step(dt, Spring::Omega(out_ ? std::min(t.desk, t.exit) : t.desk));
        if (out_ && main.x <= 0) { main.x = 0; main.v = 0; } if (out_ && (deskS.x - curDesk) * side <= 0) { deskS.x = (float)curDesk; deskS.v = 0; }
        if (!out_) { if (main.Rest(1e-4f, 1e-3f)) main.Snap(); else mv = true; if (deskS.Rest(1e-4f, 1e-3f)) deskS.Snap(); else mv = true; } else mv = true;
        layoutS.target = (float)layout; layoutS.Step(dt, Spring::Omega(t.layout)); if (layoutS.Rest(1e-4f, 1e-3f)) layoutS.Snap(); else mv = true;
        gridS.target = grid ? 1.f : 0.f; gridS.Step(dt, Spring::Omega(t.enter)); if (gridS.Rest(1e-4f, 1e-3f)) gridS.Snap(); else mv = true;
        auto ease = [&](Spring& s, float w) { s.Step(dt, w); if (s.Rest(5e-4f, 5e-3f)) s.Snap(); else mv = true; }; ease(bareS, 30); ease(iconS, 14); if (cut) joinS.Snap(); ease(joinS, 30); ease(gscroll, 24); ease(lv, lv.target > .5f ? 15.f : 22.f); ease(lscroll, 24);
        for (int i = 0; i < kMaxDesks; ++i) { if (tileDelay[i] > 0) { mv = true; if ((tileDelay[i] -= ms) <= 0) { tileDelay[i] = 0; tile[i].target = 1; } } ease(tile[i], Spring::Omega(tile[i].target > .5f ? t.card : t.card * .6f)); ease(tileHover[i], 34); tileShade[i].target = drag ? 0 : tileHover[i].target; ease(tileShade[i], 16); tileHot[i].target = hotTile == i ? 1.f : 0.f; ease(tileHot[i], 34); }
        ease(plus, Spring::Omega(plus.target > .5f ? t.card : t.card * .6f)); ease(plusHover, 34); auto glide = [&](Spring& s) { s.Step(dt, Spring::Omega(t.card)); if (s.Rest(.05f, 2.f)) s.Snap(); else mv = true; }; for (auto& s : tileX) glide(s); glide(plusX);
        findS.target = Seeking() && open && !closing && !layout ? 1.f : 0.f; ease(findS, 24); findA.target = query.empty() || drag ? 0.f : 1.f; ease(findA, 30);
        std::lock_guard<std::mutex> l(setM);
        if (taskbarMs) {
            const float limit = std::max(kTaskbarFade / 10, t.animFps ? (float)Gap() : 0.f);
            taskbarMs = std::max(0.f, taskbarMs - std::min(limit, ms)); mv |= taskbarMs > 0;
            if (!taskbarMs) for (int q = 0; q < deskN; ++q) pic[q].stale = true;   // their taskbar is that of this desktop: Compose
        }
        for (int q = 0; q < kSets; ++q) { ease(scroll[q], 24); for (auto& c : sets[q]) { if (c->want) { if (c->delay > 0) { c->delay -= ms; mv = true; } if (c->delay <= 0) c->in.target = 1; } else if (!(grid && closing && Homed(*c, q)) && !(q == kSetGone && Flying(*c))) c->in.target = 0;   // a window of the grid stays to be seen until it has landed
            if (cut) { c->in.Snap(); if (c->cap && c->cap->srv) { c->fade.target = 1; c->fade.Snap(); } } ease(c->in, grid && c->in.target > .5f ? 40.f : Spring::Omega(c->in.target > .5f ? t.card : t.card * .6f)); glide(c->gx); glide(c->gy); glide(c->gw); ease(c->rdy, 45); ease(c->stk, 20); ease(c->top, 24); c->ox.Step(dt, Spring::Omega(300)); if (c->ox.Rest(.05f, 2.f)) c->ox.Snap(); else mv = true; if (!c->up && lv.x <= .01f) c->high = false; ease(c->hover, 34); for (int b = 0; b < 2; ++b) { c->hot[b].target = hotBtn == b + 1 && c == hotCard && c->hover.target > .5f ? 1.f : 0.f; ease(c->hot[b], 34); } c->dim.target = c->closeAt && !c->stuck ? 1.f : 0.f; ease(c->dim, 22); if (c->cap && c->cap->srv) { c->fade.target = 1; ease(c->fade, 22); }
            c->pos.Step(dt, Spring::Omega(t.card)); if (c->pos.Rest(.05f, 2.f)) c->pos.Snap(); else mv = true; } }
        auto& gone = sets[kSetGone]; gone.erase(std::remove_if(gone.begin(), gone.end(), [](const std::shared_ptr<Card>& c) { return c->in.x < .02f; }), gone.end());
        return mv;
    }
    // One card stands out at a time, and what was used last says which: the one chosen with a key (byKey), or the one under the mouse. A
    // mouse that lies still takes nothing from the keys, nor one that is only nudged or goes over what is not a card; and none while Win is
    // kept down, when letting go of it is to switch to the window that was chosen. From a card the mouse went to, the keys go on from there.
    bool Moved() const { return g_mx >= 0 && std::hypot((float)(g_mx - keyAt.x), (float)(g_my - keyAt.y)) > 6 * S; }   // since the last key, or since the view came up
    void Hover() {
        if (drag) { DragHover(); return; } if (menu) { MenuHover(); return; }
        const float mx = (float)g_mx, my = (float)g_my; int s; std::shared_ptr<Card> c; int part = 0; const bool on = open && !closing && mx >= 0; std::lock_guard<std::mutex> l(setM); const bool at = on && HitCard(mx, my, s, c, part);
        if (g_altView && at && Moved() && c->hwnd != navWin) { Take(*c, -1); }
        if (!g_altView && byKey && at && c->hwnd && !holdNav && Moved()) { byKey = false; took = true; navWin = nullptr; navAt = -1; dirty = true; } const bool hc = at && !byKey; if (!hc && !(at && Chosen(*c))) part = 0; if (part != hotBtn || (part && c != hotCard)) dirty = true; hotBtn = part; hotCard = hc || part ? c : nullptr;
        // The stack that is spread out: the one under the mouse, or the one with the window just chosen with a key. Not at once, or
        // they would all jump out as the mouse goes past; and it waits a little longer before it closes.
        if (on && !grid) { std::wstring w; if (byKey) { for (auto& k : sets[curDesk]) if (k->gn > 1 && Chosen(*k)) w = k->app; } else if (hc && s == curDesk && c->gn > 1) w = c->app;
            if (w == fan) fanAt = 0; else { if (!fanAt || w != fanNext) { fanAt = NowMs(); fanNext = w; } if (NowMs() - fanAt > (w.empty() ? 180 : 60)) { fan = w; fanAt = 0; dirty = true; } } } else if (grid) fan.clear();
        int tp = 0; const int ht = on && !at && level.empty() ? HitTile(mx, my, &tp) : -1, hot = tp ? ht : -1; if (hot != hotTile) { hotTile = hot; dirty = true; }
        for (auto& q : sets) for (auto& k : q) k->hover.target = (hc && k == c) || (open && !closing && Chosen(*k)) ? 1.f : 0.f; for (int i = 0; i < kMaxDesks; ++i) tileHover[i].target = i == ht && ht < deskN ? 1.f : 0.f; plusHover.target = ht >= 0 && ht == deskN ? 1.f : 0.f; g_hand = at || ht >= 0;
    }
    // ---- lifecycle
    std::function<void()> askWindows, dropWindows;
    void DropSets(bool all = false) {   // setM held. Keep layout B until the device goes.
        for (int q = 0; q < kSets; ++q) if (all || q != kSetB) { sets[q].clear(); setReady[q] = false; setGen[q] = 0; }
        hotCard = nullptr; iconCap = nullptr; iconTried = false;
        screen = nullptr; wantScreen = false; slide = false; taskbarMs = 0; g_slideKeys = false;
    }
    bool Open(const Cmd& c) {
        sess = Session{}; sess.hotkey = c.t; sess.inject = g_injectAt.exchange(0); if (cfg.Reload()) { t.Load(cfg); grid = t.gridDef; place = t.placeDef; Log(L"settings reloaded"); } if (g_altView) grid = true;
        int r = CAP_LOST; if (Standby() && dup && fed && Fits(true)) { sess.dupReady = NowMs(); for (int i = 0; i < 2 && ((r = Capture(0, true)) == CAP_NONE); ++i); if (r == CAP_NONE) r = CAP_NEW; }   // nothing new on the screen: what it gave last is what is there. Twice, because a frame may be about the mouse only
        if (r == CAP_LOST) {
            const bool have = OpenDup(); if (!have && !t.standby) return false; if (have) { sess.dupReady = NowMs(); r = FirstPicture(); }
            if (r != CAP_NEW && r != CAP_ECHO) { if (have) Log(L"no desktop picture (%d)", r); dup.Reset(); if (!t.standby || !Still()) return false; Log(L"opening on a still picture instead"); dupRetry = NowMs() + (g_altView ? 200 : t.enter + 100); }   // the next one not before the view has come in: making one takes time
        }
        sess.captured = NowMs(); D = t.eye * W; if (!t.live) dup.Reset();
        DWORD light = 0, bytes = sizeof light;
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
        barTone = light ? .70f : .02f;
        { MONITORINFO m{sizeof m}; const POINT o{od.DesktopCoordinates.left, od.DesktopCoordinates.top}; work = RECT{0, 0, W, H}; if (GetMonitorInfoW(MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY), &m)) { RECT k = m.rcWork; OffsetRect(&k, -o.x, -o.y); IntersectRect(&work, &k, &work); } }
        gridS = Spring{}; gridS.x = gridS.target = grid ? 1.f : 0.f; bareS = iconS = joinS = gscroll = lv = lscroll = Spring{}; joined = altShow = false; gMax = lMax = 0; level.clear(); fan.clear(); fanAt = 0; spotDesk = -1; spotKey.clear(); spots.clear(); spotted = false;
        Pointers(); if (onLast != od.DeviceName) { onLast = od.DeviceName; Log(L"on %ls: %dx%d at %ld,%ld, %u dpi, turned %d", od.DeviceName, W, H, od.DesktopCoordinates.left, od.DesktopCoordinates.top, ptrDpi, (int)od.Rotation - 1); }
        main = Spring{}; deskS = Spring{}; layoutS.x = layoutS.target = (float)layout; layoutS.v = 0; curDesk = live = backDesk = 0; deskN = 1; desks.clear(); closing = false; open = true; selCard = nullptr; g_desks.one = !t.live || g_altView;
        { CURSORINFO c{sizeof c}; g_ownPtr = t.ownPtr && ptr[0].srv && !g_testPlain; g_over = GetCursorInfo(&c) && PtInRect(&od.DesktopCoordinates, c.ptScreenPos); }
        for (int i = 0; i < kMaxDesks; ++i) { pic[i].valid = pic[i].frozen = pic[i].stale = false; tile[i] = Spring{}; tileHover[i] = tileShade[i] = tileHot[i] = Spring{}; tileDelay[i] = 0; }
        plus = plusHover = Spring{}; canEdit = false; hotTile = -1; addPend = 0; rmPend.clear(); rmSent.clear(); instGen = 0; SnapRow(); DropDrag(); MenuClose(); menuEat = false;
        navWin = nullptr; navQ.clear(); pinPend = 0; pickPend = false; navAt = -1; ByKey(); byKey = holdNav = took = false;
        { std::lock_guard<std::mutex> l(setM); { std::lock_guard<std::mutex> k(g_desks.m); openGen = g_desks.listGen; } mon = od.DesktopCoordinates; DropSets(); query.clear(); needle.clear(); findNew = false; findS = findA = Spring{}; barDirty = true; for (int q = 0; q < kSets; ++q) { scroll[q] = Spring{}; for (auto& k : sets[q]) { k->in = k->hover = Spring{}; k->want = false; } } }
        askWindows(); Backdrop(); g_visible = true; g_closing = false; g_openedAt = NowMs(); g_renderBeat = NowMs();
        Frame(false);   // identical to the screen, and already in the window when it appears
        if (t.live && t.exclude && !Windows11()) { SetWindowDisplayAffinity(g_hwnd, WDA_NONE); SetWindowDisplayAffinity(g_hwnd, WDA_EXCLUDEFROMCAPTURE); }   // Windows 10 forgets it when the window is hidden, and the desktop would come out black from the second opening on
        SetWindowPos(g_hwnd, HWND_TOPMOST, od.DesktopCoordinates.left, od.DesktopCoordinates.top, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
        sess.shown = NowMs(); last = NowMs(); carry = 0; return true;
    }
    void Hide() {
        GiveBack(); fgDone = false;
        if (ptrHid) HidePointer(false);
        if (g_ownPtr.exchange(false)) { DWORD_PTR r; SendMessageTimeoutW(g_hwnd, WM_APP_PTR, 0, 0, SMTO_ABORTIFHUNG, 50, &r); }   // the system pointer is back before the view goes
        SendMoves(true); DropDrag(); MenuClose(); for (const GUID& id : rmPend) g_desks.Remove(id); rmPend.clear(); for (; addPend > 0; --addPend) g_desks.Create();   // asked for, and still waiting for a slide to end
        Queue(1);
        // On Windows 11, not ShowWindow(SW_HIDE): once a window with WDA_EXCLUDEFROMCAPTURE has been hidden and shown
        // again, DWM leaves its place black in the duplicated desktop (the desktop preview goes black, the window
        // cards stay), from the second opening on, and setting the affinity again does not help. A window that stays
        // shown and is moved out of the way keeps the desktop picture; the next opening moves it back on screen (Open).
        // Windows 10 keeps hiding it: there the affinity is forgotten instead, which Open sets again.
        if (Windows11()) Park(); else ShowWindow(g_hwnd, SW_HIDE);
        g_visible = false; open = closing = false; g_ownPtr = g_over = false; ptrAt = {-1, -1}; if (!Standby()) dup.Reset(); { std::lock_guard<std::mutex> l(setM); DropSets(); selCard = nullptr; } ctx->Flush(); dropWindows(); g_hand = false;   // Flush: what the cards held goes back now, not at the next opening
        animNext = 0;
        if (g_altView.exchange(false)) grid = t.gridDef; PostMessageW(g_hwnd, WM_APP_STATE, 0, 0); Report();
        if (g_keepSessions) { std::lock_guard<std::mutex> l(g_sessM); g_sessions.push_back(std::move(sess)); }
    }
    // Out of the virtual screen, but still shown (see Hide). Again after a display change: the virtual screen can grow
    // to where the window was parked, which would leave it on top of the new monitor.
    void Park() { SetWindowPos(g_hwnd, nullptr, GetSystemMetrics(SM_XVIRTUALSCREEN) - W - 8, GetSystemMetrics(SM_YVIRTUALSCREEN) - H - 8, W, H, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER); }
    void Report() {   // usual: the longest a frame stays when none is late
        for (const auto& s : sess.switches) Log(L"on desktop %d: %.1f ms to switch, %.1f ms until live", s.desk + 1, s.shell - s.start, s.ready - s.start);
        if (sess.f.size() < 3) return; std::vector<double> iv; int over = 0; const double usual = t.animFps > 0 ? std::max(1., std::ceil(Gap() / period - .01)) * period : period; for (size_t i = 1; i < sess.f.size(); ++i) if (sess.f[i].anim && !sess.f[i].gap && sess.f[i - 1].anim) { double d = sess.f[i].start - sess.f[i - 1].start; iv.push_back(d); if (d > usual + .5 * period) ++over; }
        if (iv.empty()) return; std::sort(iv.begin(), iv.end()); Log(L"cycle: hotkey->first present %.1f ms (dup %.1f, capture %.1f), %zu animated frames, interval median %.2f p99 %.2f max %.2f ms, %d late; windows known after %.0f ms, a picture of each after %.0f ms", sess.firstPresent - sess.hotkey, sess.dupReady - sess.hotkey, sess.captured - sess.hotkey, iv.size(), iv[iv.size() / 2], iv[(size_t)(iv.size() * .99)], iv.back(), over, sess.winAt ? sess.winAt - sess.hotkey : -1., sess.picAt ? sess.picAt - sess.hotkey : -1.);
    }
    std::vector<uint8_t> Read(ID3D11Texture2D* tx, int& w, int& h, DXGI_FORMAT& f) {
        D3D11_TEXTURE2D_DESC d; tx->GetDesc(&d); f = d.Format; w = d.Width; h = d.Height; const UINT bpp = f == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4; CD3D11_TEXTURE2D_DESC sd(d.Format, w, h, 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ); ComPtr<ID3D11Texture2D> s; dev->CreateTexture2D(&sd, nullptr, &s); ctx->CopySubresourceRegion(s.Get(), 0, 0, 0, 0, tx, 0, nullptr);
        std::vector<uint8_t> v; D3D11_MAPPED_SUBRESOURCE m; if (FAILED(ctx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) return v; v.resize(size_t(w) * h * bpp); for (int y = 0; y < h; ++y) memcpy(&v[size_t(y) * w * bpp], (uint8_t*)m.pData + size_t(y) * m.RowPitch, size_t(w) * bpp); ctx->Unmap(s.Get(), 0); return v;
    }
    void SaveTexture(ID3D11Texture2D* tx, const std::wstring& path) {
        int w, h; DXGI_FORMAT f; auto v = Read(tx, w, h, f); if (v.empty()) return; std::vector<uint8_t> o(size_t(w) * h * 3);
        for (size_t i = 0, n = size_t(w) * h; i < n; ++i) for (int k = 0; k < 3; ++k) { if (f != DXGI_FORMAT_R16G16B16A16_FLOAT) { o[i * 3 + k] = v[i * 4 + k]; continue; }
            const uint16_t hf = ((uint16_t*)v.data())[i * 4 + 2 - k]; const int e = hf >> 10 & 31; float x = e ? std::ldexp(1.f + (hf & 1023) / 1024.f, e - 15) : std::ldexp((hf & 1023) / 1024.f, -14); if (hf >> 15) x = 0; x = std::min(1.f, x / white); o[i * 3 + k] = (uint8_t)(255 * (x <= .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - .055f) + .5f); }
        ComPtr<IWICImagingFactory> fac; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac)); ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> en; ComPtr<IWICBitmapFrameEncode> fr; if (!fac) return; fac->CreateStream(&st); if (FAILED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return;
        fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en); en->Initialize(st.Get(), WICBitmapEncoderNoCache); en->CreateNewFrame(&fr, nullptr); fr->Initialize(nullptr); fr->SetSize(w, h); WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR; fr->SetPixelFormat(&pf); fr->WritePixels(h, w * 3, (UINT)o.size(), o.data()); fr->Commit(); en->Commit();
    }
    double Gap() const { return 1000. / t.animFps; }   // with anim_max_fps set: from one animated frame to the next
    // Until then, or until there is something to do. The ordinary wait ends on a tick of the system clock, up to 16 ms late.
    void WaitUntil(double when) {
        const double ms = std::min(when - NowMs(), 100.); if (ms <= 0) return; LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(ms * 10000); const HANDLE h[] = {g_wake, paceTimer};
        if (paceTimer && SetWaitableTimer(paceTimer, &due, 0, nullptr, nullptr, FALSE)) WaitForMultipleObjects(2, h, FALSE, 200); else WaitForSingleObject(g_wake, (DWORD)std::ceil(ms));
    }
    // ---- the foreground
    // With some windows in front, Windows 10 takes only some 30 frames a second from a window that is not, whatever the display could
    // show. In front itself, the view gets them all. So it goes there for the time it is up, but for that reason only: four frames in a
    // row have to be late by the wait for Windows, not by the drawing and not by anim_max_fps, and if most of the next ten are late with
    // the view in front, too, the window from before gets the foreground back and is left alone for ten minutes.
    HWND fgWas = nullptr, fgNot = nullptr; double fgAt = 0, fgNotAt = -1e9; int lateN = 0, inN = 0, inLate = 0; bool fgDone = false;   // fgAt: when the view asked for it, 0 when it has not. inN, inLate: the frames since then, and how many were late. fgDone: not again in this opening
    HWND InFront() const { const HWND h = GetForegroundWindow(); return fgAt && h == g_hwnd ? fgWas : h; }
    void Late(bool anim, bool late) {
        lateN = late ? lateN + 1 : 0; const double now = NowMs();
        if (fgAt) {
            if (now - fgAt < 150) return;   // it takes a moment
            if (GetForegroundWindow() != g_hwnd) { fgDone = swT < fgAt; fgAt = 0; lateN = 0; }   // refused, or another window came to the front. After a switch of desktops that is one over there, and it may be asked again
            else if (closing && main.x < .1f) GiveBack();   // its title bar is as it was before the picture lands
            else if (anim && inN < 10 && (inLate += late, ++inN) == 10 && inLate > 7) { Log(L"in front the frames are late all the same: the foreground goes back"); fgNot = fgWas; fgNotAt = now; GiveBack(); fgDone = true; }
            return;
        }
        if (lateN < 4 || fgDone || closing || live < 0 || now - chosenAt < 1000) return;
        for (const int b : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) if (GetAsyncKeyState(b) & 0x8000) return;   // something may be on its way with the mouse in the window that is in front
        const HWND f = GetForegroundWindow(); if (!f || f == g_hwnd || (f == fgNot && now - fgNotAt < 600000)) return;
        INPUT none{INPUT_MOUSE}; SendInput(1, &none, sizeof none); SetForegroundWindow(g_hwnd); fgWas = f; fgAt = now; inN = inLate = 0; Log(L"Windows holds the frames back: the view takes the foreground");   // the mouse event: see BringToFront
    }
    // Only if the view still has it, and nothing was chosen meanwhile: that window is on its way to the front. The one from before may
    // have been closed or minimised, or be on another desktop, where it would take the user along; then it is the next one here.
    void GiveBack() {
        if (!fgAt) return; const double at = fgAt; fgAt = 0; lateN = 0; if (chosenAt > at || GetForegroundWindow() != g_hwnd) return;
        DWORD away = 0; const bool here = IsWindow(fgWas) && IsWindowVisible(fgWas) && !IsIconic(fgWas) && (FAILED(DwmGetWindowAttribute(fgWas, DWMWA_CLOAKED, &away, sizeof away)) || !away);
        SetForegroundWindow(here ? GetLastActivePopup(fgWas) : TopHere([](HWND) { return false; }));
    }
    void Frame(bool anim, bool captured = false) {
        const double w = NowMs(); if (mustWait && frameWait) { WaitForSingleObjectEx(frameWait, 200, TRUE); mustWait = false; }
        if (g_testHold && anim && (g_testHold == 2 || (g_testHold == 1 && GetForegroundWindow() != g_hwnd) || (g_testHold == 3 && qn % 4 == 0))) while (NowMs() - lastRender < 33) Sleep(1);
        { const double n = NowMs(), since = n - lastRender; Late(anim, anim && n - w > 1 && since > std::max(20., .5 * period + (t.animFps > 0 ? std::max(period, Gap()) : period)) && (sess.gpu.empty() || sess.gpu.back() * 2 < since)); }
        const double a = NowMs(); if (g_testHangRender) Sleep(INFINITE);
        const int q = qn++ & 7; bool tq = false; if (qbusy[q]) { D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj; UINT64 x0, x1; if (ctx->GetData(qd[q].Get(), &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && ctx->GetData(q0[q].Get(), &x0, 8, 1) == S_OK && ctx->GetData(q1[q].Get(), &x1, 8, 1) == S_OK) { qbusy[q] = false; if (!dj.Disjoint && dj.Frequency) sess.gpu.push_back(float((x1 - x0) * 1000.0 / dj.Frequency)); } }
        if ((g_bench || (anim && !fgDone)) && !qbusy[q]) { tq = true; ctx->Begin(qd[q].Get()); ctx->End(q0[q].Get()); }
        if (slide && swSeq && !closing) Pictures(1);   // the monitor is paused
        if (sess.firstPresent && !slide && !captured) {
            const bool fresh = t.live && Capture(0, false) == CAP_NEW;
            if (!closing && (dup || !fresh)) Pictures(t.live && !dup ? 1 : grid && main.x < .98f ? 4 : 2);   // alternate monitor and card copies
        }
        if (anim) { const double now = NowMs(); double el = now - last + carry; last = now; double step = std::max(1, (int)std::lround(el / period)) * period; if (el < 0) step = el + period;   // a whole refresh ahead already: another monitor refreshes faster and Windows takes the frames at its pace. From here on as fast as time passes
            carry = std::clamp(el - step, -period, period); const double most = animNext > 0 ? std::max(60., Gap() + period) : 60;   // frames that are far apart on purpose take long steps
            if (step > most) { step = std::max(1, (int)(most / period)) * period; carry = 0; } dirty = Step(float(step / 1000)); }
        Draw(); if (tq) { ctx->End(q1[q].Get()); ctx->End(qd[q].Get()); qbusy[q] = true; }
        if (!dumpNext.empty()) { SaveTexture(bb.Get(), dumpNext); dumpNext.clear(); }
        IF_RECORDING(if (g_rec.Wants()) { RecordPicture(bb.Get()); recNew = recFresh = true; })
        const double c = NowMs(); swap->Present(1, 0); mustWait = true; echo = std::min(echo + 1, 3); echoT = NowMs(); const double e = NowMs(); UINT id = 0;
        if (g_bench) {
            swap->GetLastPresentCount(&id); DXGI_FRAME_STATISTICS fs;
            if (SUCCEEDED(swap->GetFrameStatistics(&fs)) && (sess.s.empty() || sess.s.back().id != fs.PresentCount)) sess.s.push_back({fs.PresentCount, fs.PresentRefreshCount, QpcToMs(fs.SyncQPCTime.QuadPart)});
        }
        if (!sess.firstPresent) { sess.firstPresent = e; sess.firstId = id; }
        sess.f.push_back({a, c - a, e, main.x, id, anim, rested}); rested = false; lastRender = e; g_renderBeat = NowMs();
        if (!anim || t.animFps <= 0) animNext = 0; else animNext = animNext > 0 && lastRender - animNext < Gap() ? animNext + Gap() : lastRender + Gap();   // from one due time to the next, so that a cap between two divisors of the refresh rate is met on average
    }
    void Handle(Cmd c) {
        IF_RECORDING(if (c.id == CMD_REC) { ToggleRecording(); return; })
        if (c.id == CMD_PARK) { if (!open) Park(); return; }
        if (c.id == CMD_ALT) {
            using alt_switch::Action; const auto action = static_cast<Action>(c.a);
            if (action == Action::Begin) {
                if (open && !g_altView) return;
                if (open) Hide();
                g_altView = true;
                if (!Open(c)) { g_altView = false; grid = t.gridDef; PostMessageW(g_hwnd, WM_APP_STATE, 0, 0);
                    auto ws = ListWindows(0, [](HWND) { return 0; }); g_recent.Sort(ws); if (c.b < 0) std::reverse(ws.begin(), ws.end()); const HWND cur = Recent::Root(GetForegroundWindow());
                    for (auto& w : ws) if (Recent::Root(w.h) != cur) { g_desks.Front(w.h); break; } return; }
                PostMessageW(g_hwnd, WM_APP_STATE, 1, 0);
            }
            if (!open || !g_altView || closing) return;
            if (action == Action::Begin || action == Action::Step) c = {CMD_NAV, c.b, 1, c.t};
            else if (action == Action::Horizontal) c = {CMD_SIDE, c.b, 0, c.t};
            else if (action == Action::Vertical) c = {CMD_NAV, c.b, 0, c.t};
            else if (action == Action::Commit) c = {CMD_PICK, 1, 0, c.t};
            else if (action == Action::Cancel) c = {CMD_CLOSE, 0, 0, c.t};
            else return;
        }
        if (g_altView && (c.id == CMD_LAYOUT || c.id == CMD_STEP || c.id == CMD_DESKADD || c.id == CMD_DESKDEL || c.id == CMD_PIN || c.id == CMD_DESK || c.id == CMD_DOWN || c.id == CMD_DRAGEND || c.id == CMD_FIND)) return;
        if (!open) { if (c.id == CMD_TOGGLE) { if (Open(c)) { PostMessageW(g_hwnd, WM_APP_STATE, 1, 0); Aim(); } else PostMessageW(g_hwnd, WM_APP_STATE, 0, 0); } return; }
        if (MenuCommand(c)) return; auto close = [&](bool x) { SetClosing(x); };
        if (drag) switch (c.id) {   // while a card is with the mouse, all else waits. Whatever takes the view away or changes the desktop puts it back
        case CMD_TOGGLE: case CMD_CLOSE: case CMD_DESKSYNC: DragEnd(); break;
        case CMD_LAYOUT: case CMD_DESK: case CMD_STEP: case CMD_SIDE: case CMD_NAV: case CMD_PICK: case CMD_PIN: case CMD_DESKADD: case CMD_DESKDEL: return;
        }
        switch (c.id) {
        case CMD_TOGGLE: if (g_altView) { close(true); break; } if (closing || pickPend) { std::lock_guard<std::mutex> l(setM); navWin = nullptr; navAt = -1; navQ.clear(); pinPend = 0; pickPend = false; ByKey(); byKey = holdNav = took = false; selCard = nullptr; level.clear(); fan.clear(); if (!query.empty()) { query.clear(); Search(); } close(false); } else close(true); break;   // on its way back, or about to be: open again, as new
        case CMD_CLOSE: close(true); break;
        // One step back: Esc, Win by itself or the right mouse button. Esc comes twice, by its hotkey (a = 0) and by the watchdog (1): the
        // second report of the same press is known by its number, not by the time between them, which grows when the PC is busy.
        case CMD_BACK: { if (c.a < 2) { if (c.t - backAt > 1000) backN[0] = backN[1] = backDone = 0; backAt = c.t; if (++backN[c.a] <= backDone) break; backDone = backN[c.a]; }
            if (menu) { MenuClose(); g_escUsed = NowMs(); break; } if (drag) { DragEnd(); g_escUsed = NowMs(); break; }   // the menu or the card first
            if (!closing && !query.empty()) { FindType(-2); g_escUsed = NowMs(); break; }   // then what was typed
            if (grid && !closing && !level.empty()) { std::lock_guard<std::mutex> l(setM); level.clear(); g_escUsed = NowMs(); } else close(true); break; }   // the second level first
        case CMD_PIN: if (!closing && !layout && t.pinDigits) { pinPend = c.a; PinDue(); } break;
        case CMD_FIND: FindType(c.a); break;
        case CMD_ABORT: main = Spring{}; deskS = Spring{}; curDesk = live = 0; Hide(); return;
        case CMD_LAYOUT: if (closing) break; if (kWidgets) layout ^= 1; else { level.clear(); fan.clear(); grid = !grid; g_layoutSave = grid ? 1 : 0; dropWindows(); } break;   // kept for the next time, in the settings file
        case CMD_DESK: if (!closing && !layout) SwitchTo(c.a); break;
        case CMD_STEP: if (!closing && !layout) SwitchTo(curDesk + c.a); break;
        case CMD_SIDE: if (!closing && !layout) { navQ.push_back({c.a, 2}); NavDue(); } break;   // left and right among the windows; the desktops have keys of their own (CMD_STEP)
        case CMD_DESKADD: if (!closing && !layout) AddDesk(); break;
        case CMD_DESKDEL: if (!closing && !layout) RemoveDesk(c.a); break;
        case CMD_NAV: if (!closing && !layout) { navQ.push_back({c.a, c.b ? 1 : 0}); NavDue(); } break;
        case CMD_PICK: if (closing) break; if (!navQ.empty() || findNew) { pickPend = true; pickLeave = c.a != 0; pickKey = c.b != 0; if (g_altView) NavDue(); } else Pick(c.a != 0, c.b != 0); break;
        case CMD_DESKS: Install(); break;
        case CMD_DESKSYNC: if (live >= 0 && c.a >= 0 && c.a < deskN && c.a != live) { Restill(); pic[live].stale = true; taskbarMs = 0; live = curDesk = c.a; pic[live].frozen = false; deskS = Spring{}; deskS.x = deskS.target = (float)live; } break;   // switched from outside: the picture is there already
        case CMD_WHEEL: { std::lock_guard<std::mutex> l(setM); if (grid) { Spring& s = level.empty() ? gscroll : lscroll; if (!layout) s.target = std::clamp(s.target - c.a / 120.f * 170 * S, 0.f, level.empty() ? gMax : lMax); break; } float px, py; const bool op = !layout && Unproject(PinPlane(), (float)g_mx, (float)g_my, (float)W, (float)H, px, py) && std::fabs(px) < At().pinW * S * .5f + 8 * S; const int q = layout ? kSetB : op ? kSetPin : curDesk; scroll[q].target = std::clamp(scroll[q].target - c.a / 120.f * 160 * S, 0.f, MaxScroll(q)); break; }
        case CMD_DOWN: PressAt(c.a, c.b); break;
        case CMD_DRAGEND: DragEnd(); break;
        case CMD_CLICK: { if (DropHere(c.a, c.b) || closing || OnBar((float)c.a, (float)c.b)) break; int s, part = 0; std::shared_ptr<Card> k; bool hit; { std::lock_guard<std::mutex> l(setM); hit = HitCard((float)c.a, (float)c.b, s, k, part); if (hit && byKey && !Chosen(*k)) part = 0;   // its buttons are not to be seen
              if (grid && NowMs() - levelAt < 250 && !level.empty()) break;   // the second click of a double click
              if (grid && !hit && !level.empty()) { level.clear(); break; } if (grid && hit && level.empty() && k->gn > 1) { navWin = nullptr; byKey = false; OpenLevel(k->app); break; }
              if (hit && !part) selCard = selCard == k && !k->hwnd ? nullptr : k;
              if (part && (grid ? std::fabs(k->gx.x - k->gx.target) + std::fabs(k->gy.x - k->gy.target) : std::fabs(k->pos.x - k->pos.target) + std::fabs(k->ox.x - k->ox.target)) > 6 * S) break; }   // the cards are moving up: this may not be the one that was meant
            if (part == 1) { CloseCard(*k); break; } if (part == 2) { TogglePin(*k); break; }
            if (hit) { if (k->hwnd) Choose(*k); break; } int tp = 0; const int i = HitTile((float)c.a, (float)c.b, &tp); if (i >= 0 && i == deskN) AddDesk(); else if (i >= 0 && tp) RemoveDesk(i); else if (i >= 0) SwitchTo(i); else if (HitDesk((float)c.a, (float)c.b)) close(true); break; }
        }
        Aim(); dirty = true;
    }
    void Warm() {   // everything the first open would otherwise pay for, in the hidden window
        const int was = swaps, r = OpenDup() ? FirstPicture() : CAP_NONE; const bool have = r == CAP_NEW || r == CAP_ECHO; if (have && swaps != was) { D = t.eye * W; Backdrop(); work = RECT{0, 0, W, H}; Soften(1, 0); main.x = .5f; { std::lock_guard<std::mutex> l(setM); for (auto& c : sets[kSetB]) c->in.x = 1; } Draw(); swap->Present(0, 0); mustWait = true; main = Spring{}; std::lock_guard<std::mutex> l(setM); for (auto& c : sets[kSetB]) c->in = Spring{}; }
        if (!have || !Standby()) dup.Reset(); if (!have && r != CAP_LOST) dupRetry = NowMs() + 2000;   // none at all, as while the screen is locked
    }
    void Loop() {
        DWORD ti = 0; AvSetMmThreadCharacteristicsW(L"Games", &ti); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        paceTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        Warm(); int again = 30;   // started at sign-in, there may be no desktop to capture yet
        while (!g_quit) {
            if (!open) { IF_RECORDING(if (g_rec.On()) RecordDesktop(); else if (g_rec.Busy()) Sleep(5); else) if (Standby()) { if (NowMs() >= keepAt) Keep(); WaitForSingleObject(g_wake, (DWORD)std::clamp(keepAt - NowMs(), 1., 60000.)); }
                else { dup.Reset(); const bool cold = !swap && again > 0; if (WaitForSingleObject(g_wake, cold ? 2000 : INFINITE) == WAIT_TIMEOUT) { --again; Warm(); } } }
            for (;;) { Cmd c; { std::lock_guard<std::mutex> l(g_cmdM); if (g_cmds.empty()) break; c = g_cmds.front(); g_cmds.pop_front(); } if (c.id == CMD_QUIT) return; Handle(c); }
            if (!open) continue; g_renderBeat = NowMs(); const bool captured = CheckSwitch(); OthersPointer(); EditDue(); NavDue(); Aim(); DragDue(); MenuDue(); Hover(); dirty |= DragMoving(); if (poke.exchange(false)) dirty = true;
            if (!dirty) for (int i = 0; i < deskN; ++i) dirty |= !tileHover[i].Rest() || tileX[i].x != tileX[i].target; if (!dirty) dirty = !plus.Rest() || !plusHover.Rest() || plusX.x != plusX.target || gridS.x != gridS.target || bareS.x != bareS.target || iconS.x != iconS.target || joinS.x != joinS.target || gscroll.x != gscroll.target || lv.x != lv.target || lscroll.x != lscroll.target; if (!dirty) { std::lock_guard<std::mutex> l(setM); for (auto& q : sets) for (auto& c : q) dirty |= !c->hover.Rest() || !c->in.Rest() || !c->dim.Rest() || c->pos.x != c->pos.target || (c->want && c->in.target < .5f) || c->gx.x != c->gx.target || c->gy.x != c->gy.target || c->gw.x != c->gw.target || c->rdy.x != c->rdy.target || c->ox.x != c->ox.target || c->stk.x != c->stk.target || c->top.x != c->top.target; }
            if (dirty) {
                if (animNext > 0 && animNext - period > NowMs()) { WaitUntil(animNext - period); continue; }   // one refresh ahead: that is when a frame starts
                if (NowMs() - last > 100 + (animNext > 0 ? Gap() : 0)) { last = NowMs() - period; carry = 0; }
                Frame(true, captured);
                if (closing && Landed() && g_hold != 2) Hide();
                continue;
            }
            animNext = 0; if (!slide) Queue(1);
            // settled: draw only for new content, at most idle_max_fps
            rested = true; if (PointerDue()) { Frame(false); if (dirty) last = NowMs(); continue; }   // follows the mouse at full rate
            const bool quick = !slide && g_ownPtr && NowMs() - ptrMoved < 200; if (quick) WaitForSingleObject(g_wake, 8);
            bool fresh = false; if (slide) WaitForSingleObject(g_wake, 4);   // the slide is over before the shell: CheckSwitch looks for the picture of the screen
            else if (t.live) { const int r = Capture(quick ? 0 : 8, false); fresh = r == CAP_NEW; if (r == CAP_LOST) Sleep(8); } else WaitForSingleObject(g_wake, 8);
            fresh |= Pictures(slide ? 1 : 99);
            pending |= fresh; if (pending && NowMs() - lastRender >= 1000.0 / t.idleFps - .5 * period) { pending = false; Frame(false, true); }
            if (dirty) last = NowMs();
        }
    }
    bool pending = false, rested = false; int ptrApart = 0, ptrBaked = 0;   // pointer updates: beside the picture / not (hidden or painted into it)
};
static Renderer g_r;

#include "drag.h"
#include "menu.h"
#include "worker.h"
#include "test.h"
#include "shell.h"
