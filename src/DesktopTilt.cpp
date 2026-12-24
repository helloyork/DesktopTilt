// DesktopTilt - the whole desktop steps back into the scene and returns. See docs\development.md.
//
// Threads: UI (window, hotkeys, tray), render (capture, animation, drawing), worker (window
// list, card textures, window captures), desks (virtual desktops), watchdog (kills the process if the overlay is up and
// something stopped moving).
#include "app.h"
#include "cards.h"
#include "lang.h"
#include "shaders.h"
#include <array>
#include <avrt.h>
#include <condition_variable>
#include <d3dcompiler.h>
#include <deque>
#include <functional>
#include <pdh.h>
#include <pdhmsg.h>
#include <thread>
#include <windowsx.h>
#pragma comment(lib, "avrt.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "windowscodecs.lib")

enum { WM_APP_STATE = WM_APP + 1, WM_APP_TRAY, WM_APP_CMD, WM_APP_ESC, WM_APP_PTR, WM_APP_NAV, WM_APP_HOLD IF_RECORDING(, WM_APP_REC) };
enum { HK_TOGGLE = 1, HK_ESC, HK_LAYOUT, HK_NAV /* and the next five */ IF_RECORDING(, HK_REC = HK_NAV + 6) };
enum { CMD_TOGGLE = 1, CMD_CLOSE, CMD_LAYOUT, CMD_CLICK, CMD_WHEEL, CMD_ABORT, CMD_DESK, CMD_QUIT, CMD_DESKS, CMD_DESKSYNC, CMD_NAV, CMD_PICK, CMD_STEP, CMD_DESKADD, CMD_DESKDEL IF_RECORDING(, CMD_REC) };
static_assert(WM_APP_CMD == WM_APP_COMMAND && CMD_TOGGLE == kCommandToggle && CMD_QUIT == kCommandQuit);   // the other programs send these
static constexpr bool kWidgets = false;   // the second layout, with cards for a clock, music and volume: only placeholders so far, so not in the first version
static const int kMaxDesks = 16, kSetB = kMaxDesks, kSetPin = kMaxDesks + 1, kSetGone = kMaxDesks + 2, kSets = kMaxDesks + 3;   // card sets: one a desktop, layout B, the pinned column, cards on their way out

static HWND g_hwnd; static HANDLE g_wake; static UINT g_hkMod, g_hkKey;
static std::atomic<bool> g_quit{false}, g_visible{false}, g_closing{false};
static std::atomic<double> g_renderBeat{0}, g_uiBeat{0}, g_openedAt{0};
static std::atomic<int> g_mx{-1}, g_my{-1}; static std::atomic<bool> g_hand{false};
static std::atomic<bool> g_over{false}, g_ownPtr{false};   // the mouse is over the view; the view draws the pointer itself
static std::atomic<int> g_testHangRender{0}, g_testHangUi{0};
static std::atomic<double> g_injectAt{0}; static bool g_testPlain = false;   // --align: nothing but the desktop
static std::atomic<int> g_hold{0};   // tests: 1 stay on the first frame, 2 stay on the last one
struct Cmd { int id; int a, b; double t; };
static std::mutex g_cmdM; static std::deque<Cmd> g_cmds;
static void Post(int id, int a = 0, int b = 0) { { std::lock_guard<std::mutex> l(g_cmdM); g_cmds.push_back({id, a, b, NowMs()}); } SetEvent(g_wake); }
// Windows in the order they were last used, the latest first. The order on screen is not the same: a
// window that is always on top is always first there. Filled by the UI thread.
struct Recent {
    std::mutex m; std::deque<HWND> w; static HWND Root(HWND h) { return h ? GetAncestor(h, GA_ROOTOWNER) : nullptr; }
    void Used(HWND h) { if (!(h = Root(h))) return; std::lock_guard<std::mutex> l(m); w.erase(std::remove(w.begin(), w.end(), h), w.end()); w.push_front(h); if (w.size() > 64) w.pop_back(); }
    std::deque<HWND> Get() { std::lock_guard<std::mutex> l(m); return w; }
};
static Recent g_recent;
#include "desks.h"
#ifdef DESKTOPTILT_RECORDING
#include "record.h"
static Recorder g_rec;
// What became of a recording, for the notice. It waits here and WM_APP_REC only says "look": any program
// can send a message, so none carries a pointer.
static struct { std::mutex m; std::deque<std::pair<bool, std::wstring>> q; } g_recEnd;
static void RecordingEnded(bool ok, const std::wstring& file) { { std::lock_guard<std::mutex> l(g_recEnd.m); g_recEnd.q.push_back({ok, file}); } PostMessageW(g_hwnd, WM_APP_REC, 0, 0); }
#endif

// ---------------------------------------------------------------- tunables (defaults = DesktopTilt.ini as shipped)
static constexpr float kPlusHalf = 28;   // the button that adds a desktop, half its size
struct Tune {
    float enter, exit, damping, stagger, card, slide, desk, layout;
    float eye, aS, aX, aY, aYaw, bS, bX, bY, bYaw;
    float pinX, pinW, colX, colW, colH, colGap, colYaw, rowY, rowW, rowGap, rowPitch, fakeN;
    float radius, shadow, back, cardAlpha, hdrGain; bool live, exclude; int idleFps, cardMs, blockFs; bool ownPtr;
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
        idleFps = (int)c.F("idle_max_fps", 60, 1, 1000); cardMs = (int)c.F("card_update_ms", 33, 0, 5000); blockFs = (int)c.F("block_fullscreen", 1, 0, 2); ownPtr = c.F("own_pointer", 1) != 0;
    }
    // Many desktops: smaller tiles, one row. It keeps room for the button with the plus, which would otherwise reach
    // under the window cards; the desktops are centred, so the same is free on the left.
    float TileW(int n) const { const bool plus = n < kMaxDesks; return std::max(24.f, std::min(rowW, (1900 - rowGap * (plus ? n + 1 : n - 1) - (plus ? 4 * kPlusHalf : 0)) / n)); }
};

// ---------------------------------------------------------------- per-frame statistics
struct FrameRec { double start, cpu, present; float p; UINT id; bool anim, gap; };   // gap: the scene was at rest before this frame
struct StatRec { UINT id, refresh; double sync; };
struct Session {   // one open..hide cycle
    double hotkey = 0, inject = 0, dupReady = 0, captured = 0, firstPresent = 0, shown = 0; UINT firstId = 0, moveId = 0;
    std::vector<FrameRec> f; std::vector<StatRec> s; std::vector<float> gpu;
};
static std::mutex g_sessM; static std::vector<Session> g_sessions; static bool g_keepSessions = false;

// Picture of a desktop that is not on screen: put together from its wallpaper and windows, or, once
// it has been left during this visit, the last thing the screen showed (frozen).
struct Pic { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> srv; ComPtr<ID3D11RenderTargetView> rtv; bool valid = false, frozen = false, stale = false; double t = 0; };
struct CB { float A[4], B[4], D[4], rect[4], uvx[4], col[4], prm[4], scr[4]; };

struct Renderer {
    Config cfg; Tune t{};
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGIAdapter1> adapter; ComPtr<IDXGIOutput5> out; DXGI_OUTPUT_DESC1 od{};
    ComPtr<ID3D11VertexShader> vs, vsFull; ComPtr<ID3D11PixelShader> psMain, psExact, psBlur, psBack IF_RECORDING(, psRec); ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11SamplerState> smp; ComPtr<ID3D11BlendState> blend; ComPtr<ID3D11RasterizerState> rast;
    ComPtr<IDXGISwapChain3> swap; HANDLE frameWait = nullptr; bool mustWait = false; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; int W = 0, H = 0; float D = 1, S = 1;
    ComPtr<IDXGIOutputDuplication> dup; double dupRetry = 0; int echo = 0; double echoT = 0;
    ComPtr<ID3D11Texture2D> desk; ComPtr<ID3D11ShaderResourceView> deskSrv;
    ComPtr<ID3D11Texture2D> blurT[2]; ComPtr<ID3D11ShaderResourceView> blurS[2]; ComPtr<ID3D11RenderTargetView> blurR[2];
    ComPtr<ID3D11Query> qd[8], q0[8], q1[8]; int qn = 0; bool qbusy[8] = {};
    float white = 1; bool hdr = false, fakeLinear = false; double period = 1000.0 / 60; float opacityAll = 1;
    ComPtr<ID3D11RenderTargetView> rtv; Pointer ptr[2]; POINT ptrAt{-1, -1}; double ptrMoved = 0;   // arrow, hand; where it was last drawn

    // scene
    Spring main, layoutS, deskS; int layout = 0; bool open = false, closing = false;
    struct Pin { HWND h; DWORD pid; }; std::vector<Pin> pins; float setH[kSets] = {}; int openGen = 0; std::atomic<bool> poke{false};   // setM; poke: the worker changed something on show
    Tex icon[4];   // close, pin, unpin, add
    HWND navWin = nullptr; bool navPin = false, navTab = false, pickPend = false; int navAt = -1, navPend = 0; HWND chosen = nullptr; double chosenAt = -1e9; bool pickLeave = false; int hotBtn = 0;   // chosen with the keyboard
    std::mutex setM; CardSet sets[kSets]; bool setReady[kSets] = {}; int setGen[kSets] = {}; Spring scroll[kSets];
    Tex label[kMaxDesks], wall[kMaxDesks]; Pic pic[kMaxDesks]; Spring tile[kMaxDesks], tileHover[kMaxDesks], tileShade[kMaxDesks], tileHot[kMaxDesks], tileX[kMaxDesks]; float tileDelay[kMaxDesks] = {};   // tileShade: the darkened top while the mouse is on it. tileHot: its cross. tileX: where it is drawn, on its way to its place
    // Adding and removing desktops: a button with a plus after the last desktop, and a cross on each tile. What was asked
    // for waits until nothing slides (rmPend, addPend), then goes to the shell (rmSent, until the new list is there).
    // instGen: the list of desktops the scene was last laid out for.
    Spring plus, plusHover, plusX; bool canEdit = false; int hotTile = -1, addPend = 0; std::vector<GUID> rmPend, rmSent; double rmAt = 0; std::atomic<int> instGen{0};
    // curDesk: where the view is going. live: the desktop the captured picture shows, -1 while a
    // switch is under way and it could be either.
    std::vector<DeskInfo> desks; int deskN = 1, curDesk = 0, live = 0, backDesk = 0, swSeq = 0; double swT = 0; HWND selected = nullptr; std::shared_ptr<Card> selCard;
    double last = 0, carry = 0, lastRender = 0; Session sess; bool dirty = false; std::wstring dumpNext;

    // ---- setup
    static float SdrWhite(const wchar_t* name) {
        UINT32 np = 0, nm = 0; if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return 1;
        std::vector<DISPLAYCONFIG_PATH_INFO> p(np); std::vector<DISPLAYCONFIG_MODE_INFO> m(nm);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p.data(), &nm, m.data(), nullptr)) return 1;
        for (UINT32 i = 0; i < np; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME s{}; s.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof s, p[i].sourceInfo.adapterId, p[i].sourceInfo.id};
            if (DisplayConfigGetDeviceInfo(&s.header) || _wcsicmp(s.viewGdiDeviceName, name)) continue;
            DISPLAYCONFIG_SDR_WHITE_LEVEL w{}; w.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof w, p[i].targetInfo.adapterId, p[i].targetInfo.id};
            if (!DisplayConfigGetDeviceInfo(&w.header) && w.SDRWhiteLevel) return w.SDRWhiteLevel / 1000.f;
        }
        return 1;
    }
    bool FindOutput() {   // the primary monitor
        ComPtr<IDXGIFactory1> f; if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return false; ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; ++i) { ComPtr<IDXGIOutput> o;
            for (UINT j = 0; a->EnumOutputs(j, &o) == S_OK; ++j) { ComPtr<IDXGIOutput6> o6; if (FAILED(o.As(&o6))) continue; DXGI_OUTPUT_DESC1 d; o6->GetDesc1(&d);
                if (d.AttachedToDesktop && !d.DesktopCoordinates.left && !d.DesktopCoordinates.top) { adapter = a; o.As(&out); od = d; return true; } } }
        return false;
    }
    bool Init() {
        if (!FindOutput()) { Log(L"no primary output"); return false; }
        HRESULT hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
        if (FAILED(hr)) { Log(L"D3D11CreateDevice 0x%08X", hr); return false; }
        ComPtr<ID3D11Multithread> mt; if (SUCCEEDED(ctx.As(&mt))) mt->SetMultithreadProtected(TRUE);   // capture pools share the device
        ComPtr<IDXGIDevice1> d1; dev.As(&d1); d1->SetGPUThreadPriority(5);
        auto comp = [&](const char* e, const char* p) { ComPtr<ID3DBlob> b, m; if (FAILED(D3DCompile(kShader, sizeof kShader - 1, "DesktopTilt", nullptr, nullptr, e, p, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &m))) Log(L"shader %hs: %hs", e, m ? (char*)m->GetBufferPointer() : "?"); return b; };
        auto V = [&](const char* e, ComPtr<ID3D11VertexShader>& o) { auto b = comp(e, "vs_5_0"); return b && SUCCEEDED(dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o)); };
        auto P = [&](const char* e, ComPtr<ID3D11PixelShader>& o) { auto b = comp(e, "ps_5_0"); return b && SUCCEEDED(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o)); };
        if (!V("vs", vs) || !V("vsFull", vsFull) || !P("ps", psMain) || !P("psExact", psExact) || !P("psBlur", psBlur) || !P("psBack", psBack) IF_RECORDING(|| !P("psRec", psRec))) return false;
        CD3D11_BUFFER_DESC bd(sizeof(CB), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE); dev->CreateBuffer(&bd, nullptr, &cb);
        CD3D11_SAMPLER_DESC s(D3D11_DEFAULT); s.Filter = D3D11_FILTER_ANISOTROPIC; s.MaxAnisotropy = 8; dev->CreateSamplerState(&s, &smp);
        CD3D11_BLEND_DESC b(D3D11_DEFAULT); auto& r = b.RenderTarget[0]; r.BlendEnable = TRUE; r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; dev->CreateBlendState(&b, &blend);
        CD3D11_RASTERIZER_DESC rd(D3D11_DEFAULT); rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE; dev->CreateRasterizerState(&rd, &rast);
        for (int i = 0; i < 8; ++i) { D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT}; dev->CreateQuery(&q, &qd[i]); q.Query = D3D11_QUERY_TIMESTAMP; dev->CreateQuery(&q, &q0[i]); dev->CreateQuery(&q, &q1[i]); }
        for (int i = 0; i < 2; ++i) { CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_R16G16B16A16_FLOAT, 160, 90, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); dev->CreateTexture2D(&td, nullptr, &blurT[i]); dev->CreateShaderResourceView(blurT[i].Get(), nullptr, &blurS[i]); dev->CreateRenderTargetView(blurT[i].Get(), nullptr, &blurR[i]); }
        const UINT dpi = GetDpiForWindow(g_hwnd); if (!LoadPointer(dev.Get(), L"Arrow", IDC_ARROW, dpi, ptr[0]) || !LoadPointer(dev.Get(), L"Hand", IDC_HAND, dpi, ptr[1])) { Log(L"pointer pictures unavailable: using the system pointer"); ptr[0] = Pointer{}; }
        return true;
    }
    bool EnsureSwap(DXGI_FORMAT f, int w, int h) {   // f: what the desktop is composed in
        if (swap && f == fmt && w == W && h == H) return true;
        rtv.Reset(); IF_RECORDING(recT.Reset(); recR.Reset();) for (auto& p : pic) p = Pic{}; if (frameWait) CloseHandle(frameWait); frameWait = nullptr; swap.Reset(); ctx->ClearState(); ctx->Flush();
        fmt = f; W = w; H = h; S = H / 1440.f; const bool f16 = f == DXGI_FORMAT_R16G16B16A16_FLOAT;
        ComPtr<IDXGIFactory2> fac; adapter->GetParent(IID_PPV_ARGS(&fac)); DXGI_SWAP_CHAIN_DESC1 sd{}; sd.Width = W; sd.Height = H; sd.Format = f16 ? f : DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT; sd.BufferCount = 3; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE; sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        ComPtr<IDXGISwapChain1> s1; HRESULT hr = fac->CreateSwapChainForHwnd(dev.Get(), g_hwnd, &sd, nullptr, nullptr, &s1); if (FAILED(hr)) { Log(L"swap chain 0x%08X", hr); return false; }
        fac->MakeWindowAssociation(g_hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); s1.As(&swap);
        swap->SetColorSpace1(f16 ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
        swap->SetMaximumFrameLatency(1); frameWait = swap->GetFrameLatencyWaitableObject(); mustWait = true;
        CD3D11_TEXTURE2D_DESC td(f16 ? f : DXGI_FORMAT_B8G8R8A8_TYPELESS, W, H, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        desk.Reset(); deskSrv.Reset(); dev->CreateTexture2D(&td, nullptr, &desk);
        CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? f : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1); hr = dev->CreateShaderResourceView(desk.Get(), &vd, &deskSrv);
        Log(L"output %dx%d desktop format %d hdr %d", W, H, (int)f, od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020); return SUCCEEDED(hr);
    }
    // ---- capture
    bool OpenDup() {
        dup.Reset(); ComPtr<IDXGIFactory1> f; adapter->GetParent(IID_PPV_ARGS(&f)); if (!f->IsCurrent()) FindOutput();
        ComPtr<IDXGIOutput6> o6; out.As(&o6); if (o6) o6->GetDesc1(&od);
        const DXGI_FORMAT fm[] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM}; const int force = (int)cfg.F("force_format", 0);   // tests: 8 or 16
        // With HDR off, ask for 8 bits only: FP16 of an SDR desktop comes back gamma encoded, not linear.
        const bool sdr = force ? force == 8 : od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709; fakeLinear = force == 16;
        HRESULT hr = out->DuplicateOutput1(dev.Get(), 0, sdr || force ? 1 : 2, sdr ? fm + 1 : fm, &dup);
        if (FAILED(hr)) { Log(L"DuplicateOutput1 0x%08X", hr); return false; }
        DXGI_OUTDUPL_DESC d; dup->GetDesc(&d); dupW = (int)d.ModeDesc.Width; dupH = (int)d.ModeDesc.Height; const auto r = d.ModeDesc.RefreshRate; if (r.Numerator && r.Denominator) period = 1000.0 * r.Denominator / r.Numerator;
        hdr = od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; white = hdr ? SdrWhite(od.DeviceName) : 1.f; echo = 0; return true;
    }
    int dupW = 0, dupH = 0;
    enum { CAP_NONE, CAP_ECHO, CAP_NEW, CAP_LOST };
    int Capture(DWORD timeout, bool first) {
        if (!dup) { if (NowMs() < dupRetry) return CAP_LOST; if (!OpenDup()) { dupRetry = NowMs() + 200; return CAP_LOST; } }
        DXGI_OUTDUPL_FRAME_INFO fi; ComPtr<IDXGIResource> r; HRESULT hr = dup->AcquireNextFrame(timeout, &fi, &r);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return CAP_NONE; if (FAILED(hr)) { Log(L"desktop duplication lost 0x%08X", hr); dup.Reset(); dupRetry = NowMs() + 50; return CAP_LOST; }
        int res = CAP_NONE; if (fi.LastMouseUpdateTime.QuadPart) ++(fi.PointerPosition.Visible ? ptrApart : ptrBaked);
        // The very first frame may carry news of the mouse only. Its picture is black; the desktop follows.
        if (fi.LastPresentTime.QuadPart) {
            ComPtr<ID3D11Texture2D> src; r.As(&src); D3D11_TEXTURE2D_DESC sd; src->GetDesc(&sd);
            if (first) { if (!EnsureSwap(sd.Format, sd.Width, sd.Height)) { dup->ReleaseFrame(); return CAP_LOST; } }
            else if (sd.Format != fmt || (int)sd.Width != W || (int)sd.Height != H) { dup->ReleaseFrame(); if (open) Post(CMD_ABORT); else { dup.Reset(); IF_RECORDING(g_rec.Stop();) } return CAP_LOST; }
            // Every Present of ours makes DWM recompose and hands us a frame marked dirty all over.
            // Counting those as news would keep the scene rendering forever, so they are matched
            // against our own presents.
            bool full = true; if (fi.TotalMetadataBufferSize) { RECT rc[16]; UINT n = 0; if (SUCCEEDED(dup->GetFrameDirtyRects(sizeof rc, rc, &n))) full = n >= sizeof(RECT) && rc[0].left <= 0 && rc[0].top <= 0 && rc[0].right >= W && rc[0].bottom >= H; else full = false; }
            if (echo && NowMs() - echoT > 4 * period + 20) echo = 0;
            res = full && echo > 0 && fi.AccumulatedFrames <= 1 ? CAP_ECHO : CAP_NEW; if (full && echo > 0) --echo;
            ctx->CopySubresourceRegion(desk.Get(), 0, 0, 0, 0, src.Get(), 0, nullptr); ctx->GenerateMips(deskSrv.Get());
        }
        dup->ReleaseFrame(); return res;
    }
    // ---- drawing
    void Bind(ID3D11VertexShader* v, ID3D11PixelShader* p, ID3D11ShaderResourceView* s) { ctx->VSSetShader(v, nullptr, 0); ctx->PSSetShader(p, nullptr, 0); ctx->PSSetShaderResources(0, 1, &s); }
    void SetCB(const CB& k) { D3D11_MAPPED_SUBRESOURCE m; if (SUCCEEDED(ctx->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &k, sizeof k); ctx->Unmap(cb.Get(), 0); } }
    CB Base(const Plane& p, float x, float y, float hw, float hh, float r, float pad, int mode) {
        CB k{}; memcpy(k.A, p.a, 16); memcpy(k.B, p.b, 16); memcpy(k.D, p.c, 16); k.rect[0] = x; k.rect[1] = y; k.rect[2] = hw; k.rect[3] = hh; k.uvx[0] = k.uvx[1] = 1;
        k.col[0] = k.col[1] = k.col[2] = k.col[3] = 1; k.prm[0] = r; k.prm[1] = pad; k.prm[2] = (float)mode; k.scr[0] = white; k.scr[1] = (float)W; k.scr[2] = (float)H; return k;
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
    void Backdrop() {
        ctx->OMSetBlendState(nullptr, nullptr, ~0u); D3D11_VIEWPORT vp{0, 0, 160, 90, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s); ID3D11ShaderResourceView* none = nullptr;
        for (int i = 0; i < 4; ++i) { CB k{}; const float st = i < 2 ? 1.f : 2.2f; k.uvx[i & 1] = st / (i & 1 ? 90.f : 160.f); k.prm[0] = i ? 0 : std::log2(W / 160.f); k.scr[0] = white; SetCB(k);
            ctx->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView* r = blurR[(i & 1) ? 0 : 1].Get(); ctx->OMSetRenderTargets(1, &r, nullptr); Bind(vsFull.Get(), psBlur.Get(), i ? blurS[(i & 1) ? 1 : 0].Get() : deskSrv.Get()); ctx->Draw(3, 0); }
    }
    Pose PoseA() const { return MakePose(t.aX, t.aY, t.aS, t.aYaw, 0, (float)W, (float)H, D); }
    Pose PoseB() const { return MakePose(t.bX, t.bY, t.bS, t.bYaw, 0, (float)W, (float)H, D); }
    Plane ColPlane() const { return MakePlane(MakePose(t.colX, .5f, 1, -t.colYaw, 0, (float)W, (float)H, D), (float)W, (float)H, D); }
    Plane PinPlane() const { return MakePlane(MakePose(t.pinX, .5f, 1, -t.colYaw, 0, (float)W, (float)H, D), (float)W, (float)H, D); }
    Plane RowPlane() const { return MakePlane(MakePose(t.aX, t.rowY, 1, 0, t.rowPitch, (float)W, (float)H, D), (float)W, (float)H, D); }
    float TileX(int i) const { return (i - (deskN - 1) * .5f) * (t.TileW(deskN) + t.rowGap) * S; }
    float TileH() const { return t.TileW(deskN) * S * .5f * H / W; }   // half the height of a tile
    float PlusH() const { return std::min(kPlusHalf * S, TileH() * .8f); }
    float PlusX() const { return TileX(deskN - 1) + (t.TileW(deskN) * .5f + t.rowGap) * S + PlusH(); }
    bool CanAdd() const { return canEdit && deskN < kMaxDesks; }
    void AimRow() { for (int i = 0; i < kMaxDesks; ++i) tileX[i].target = TileX(i); plusX.target = PlusX(); }
    void SnapRow() { AimRow(); for (auto& s : tileX) s.Snap(); plusX.Snap(); }
    bool Going(int i) const { if (i < 0 || i >= (int)desks.size()) return false; auto in = [&](const std::vector<GUID>& v) { return std::find(v.begin(), v.end(), desks[i].id) != v.end(); }; return in(rmPend) || in(rmSent); }
    bool Landed() const { return main.x == 0 && deskS.x == curDesk && live == curDesk; }   // what is drawn is what the screen shows
    static float Smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

    // ---- desktops that are not on screen
    ID3D11ShaderResourceView* DeskPic(int i) { return i == live ? deskSrv.Get() : pic[i].valid ? pic[i].srv.Get() : nullptr; }
    bool EnsurePic(Pic& p) {
        if (p.tex) return true; const bool f16 = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT; D3D11_TEXTURE2D_DESC td; desk->GetDesc(&td); if (FAILED(dev->CreateTexture2D(&td, nullptr, &p.tex))) return false;
        const DXGI_FORMAT vf = f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, vf, 0, (UINT)-1); CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, vf);
        if (FAILED(dev->CreateShaderResourceView(p.tex.Get(), &vd, &p.srv)) || FAILED(dev->CreateRenderTargetView(p.tex.Get(), &rd, &p.rtv))) { p = Pic{}; return false; } return true;
    }
    void Freeze(int i) { if (EnsurePic(pic[i])) { ctx->CopyResource(pic[i].tex.Get(), desk.Get()); pic[i].valid = pic[i].frozen = true; } }
    void Compose(int q) {   // setM held
        Pic& p = pic[q]; p.stale = false; p.t = NowMs(); if (!EnsurePic(p)) return;
        ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView* r = p.rtv.Get(); ctx->OMSetRenderTargets(1, &r, nullptr); const float bg[4] = {.02f * white, .02f * white, .025f * white, 1}; ctx->ClearRenderTargetView(r, bg);
        D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr); const Plane flat = MakePlane(Pose{}, (float)W, (float)H, D); bool covered = false;
        if (wall[q].srv) Picture(flat, 0, 0, W * .5f, H * .5f, 0, 1, wall[q].srv.Get(), true);
        std::vector<Card*> zs; for (auto& c : sets[q]) zs.push_back(c.get()); std::stable_sort(zs.begin(), zs.end(), [](Card* a, Card* b) { return a->z > b->z; });
        for (Card* cz : zs) {   // back to front
            Card& c = *cz; if (c.minimized || !c.cap || !c.cap->srv) continue; const RECT& k = c.rect; const float hw = (k.right - k.left) * .5f, hh = (k.bottom - k.top) * .5f, x = k.left + hw - W * .5f, y = k.top + hh - H * .5f, rr = c.maximized ? 0 : 8 * S;
            if (!c.maximized) Shadow(flat, x, y, hw, hh, rr, 36 * S, 12 * S, .35f); Picture(flat, x, y, hw, hh, rr, 1, c.cap->srv.Get(), false, 0, hdr ? t.hdrGain : 1); if (k.left <= 0 && k.top <= 0 && k.right >= W && k.bottom >= H && !c.maximized) covered = true;
        }
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        // The taskbar is the same everywhere: take it from the desktop on screen.
        MONITORINFO m{sizeof m}; const POINT o{od.DesktopCoordinates.left, od.DesktopCoordinates.top};
        if (live >= 0 && !covered && GetMonitorInfoW(MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY), &m)) for (const RECT& e : {RECT{0, 0, W, m.rcWork.top - o.y}, RECT{0, m.rcWork.bottom - o.y, W, H}, RECT{0, 0, m.rcWork.left - o.x, H}, RECT{m.rcWork.right - o.x, 0, W, H}})
            if (e.right > e.left && e.bottom > e.top && e.left >= 0 && e.top >= 0 && e.right <= W && e.bottom <= H) { D3D11_BOX bx{(UINT)e.left, (UINT)e.top, 0, (UINT)e.right, (UINT)e.bottom, 1}; ctx->CopySubresourceRegion(p.tex.Get(), 0, e.left, e.top, 0, desk.Get(), 0, &bx); }
        ctx->GenerateMips(p.srv.Get()); p.valid = true;
    }
    // Takes new window pictures: at full rate for the cards on show, twice a second for windows on
    // other desktops. True when something visible changed.
    bool Pictures(int most) {
        std::lock_guard<std::mutex> l(setM); const double now = NowMs(); bool fresh = false; int n = 0;
        for (int q = 0; q < deskN; ++q) for (auto& c : sets[q]) {
            if (!c->cap || n >= most) continue; const bool shown = q == curDesk && !layout && c->want && !c->pinned; if (!shown && ((layout && q == curDesk) || (c->cap->srv && now - c->capT < 500))) continue;
            if (!c->cap->Update(dev.Get(), ctx.Get())) continue; ++n; c->capT = now; pic[q].stale = true; if (c->fade.x < 1) dirty = true; fresh |= shown;
        }
        if (!layout) for (auto& c : sets[kSetPin]) if (c->cap && c->want && n < most && c->cap->Update(dev.Get(), ctx.Get())) { ++n; c->capT = now; fresh = true; if (c->fade.x < 1) dirty = true; for (int q = 0; q < deskN; ++q) if (c->desk < 0 || c->desk == q) pic[q].stale = true; }
        for (int q = 0; q < deskN; ++q) if (pic[q].stale && !pic[q].frozen && q != live && setReady[q] && setGen[q] == instGen && (!pic[q].valid || now - pic[q].t > 250)) { Compose(q); fresh |= !layout; break; }   // one a frame, once its wallpaper and windows are known
        return fresh;
    }
    // ---- switching
    void SwitchTo(int i) {
        i = std::clamp(i, 0, deskN - 1); if (i == curDesk || !t.live || (int)desks.size() != deskN) return;
        if (live >= 0) { Freeze(live); backDesk = live; } live = -1; curDesk = i; swT = NowMs(); swSeq = g_desks.Switch(desks[i].id);
    }
    void CheckSwitch() {   // has the captured picture arrived at the new desktop
        if (live >= 0) return; const double now = NowMs(); const auto r = g_desks.Last();
        if (r.seq == swSeq && r.ok) { if (now - r.at < std::max(40.0, 2 * period)) return; live = curDesk; pic[live].frozen = false; if (g_keepSessions) Log(L"on desktop %d: %.1f ms to switch, %.1f ms until live", live + 1, r.at - swT, now - swT); }
        else if (r.seq == swSeq || now - swT > 1500) { live = r.seq == swSeq && r.current >= 0 && r.current < deskN ? r.current : backDesk; curDesk = live; pic[live].frozen = false; Log(L"still on desktop %d", live + 1); }
        else return;
        dirty = true;
    }
    template <class T> static void Remap(T* a, const int* from) { T old[kMaxDesks]; for (int i = 0; i < kMaxDesks; ++i) { old[i] = std::move(a[i]); a[i] = T{}; } for (int i = 0; i < kMaxDesks; ++i) if (from[i] >= 0) a[i] = std::move(old[from[i]]); }
    void Install() {   // a new list of desktops: the first after opening, or one was added or removed
        {
            std::lock_guard<std::mutex> l(setM); std::lock_guard<std::mutex> k(g_desks.m); const std::vector<DeskInfo> was = std::move(desks); desks = g_desks.list.d; deskN = std::max(1, (int)desks.size()); canEdit = g_desks.real && t.live;
            live = curDesk = backDesk = std::clamp(g_desks.list.current, 0, deskN - 1); deskS = Spring{}; deskS.x = deskS.target = (float)live; instGen = g_desks.listGen; dirty = true; hotTile = -1;
            if (was.empty()) { for (int q = 0; q < kMaxDesks; ++q) { pic[q].valid = pic[q].frozen = false; pic[q].stale = q < deskN; if (q >= deskN) pic[q] = Pic{}; if (setGen[q] != g_desks.listGen) { sets[q].clear(); setReady[q] = false; } } SnapRow(); return; }
            // While the view is up: the desktops that were there keep their cards, their picture and their tile,
            // which glides to its new place. The worker draws the names again and finds the windows that moved.
            int from[kMaxDesks]; for (int q = 0; q < kMaxDesks; ++q) { from[q] = -1; if (q < (int)desks.size()) for (int o = 0; o < (int)was.size() && o < kMaxDesks; ++o) if (was[o].id == desks[q].id) from[q] = o; }
            Remap(sets, from); Remap(setReady, from); Remap(setGen, from); Remap(setH, from); Remap(scroll, from); Remap(label, from); Remap(wall, from); Remap(pic, from); Remap(tile, from); Remap(tileHover, from); Remap(tileShade, from); Remap(tileHot, from); Remap(tileDelay, from); Remap(tileX, from);
            AimRow(); for (int q = 0; q < kMaxDesks; ++q) { pic[q].frozen = false; pic[q].stale = q < deskN; if (from[q] < 0) { tileX[q].Snap(); if (q < deskN && open && !closing && !layout) tileDelay[q] = 120; } }   // a new one: when its picture is likely to be there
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
    bool PointerDue() { POINT p; PointerPos(p); if (p.x == ptrAt.x && p.y == ptrAt.y) return false; ptrMoved = NowMs(); return true; }
    void DrawPointer() {
        if (!PointerPos(ptrAt)) return; const Pointer& k = ptr[g_hand ? 1 : 0]; ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);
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

    void Draw() { DrawScene(); DrawPointer(); }
    void DrawScene() {
        ComPtr<ID3D11Texture2D> bb; swap->GetBuffer(0, IID_PPV_ARGS(&bb)); const bool f16 = fmt == DXGI_FORMAT_R16G16B16A16_FLOAT;
        CD3D11_RENDER_TARGET_VIEW_DESC rd(D3D11_RTV_DIMENSION_TEXTURE2D, f16 ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB); rtv.Reset(); dev->CreateRenderTargetView(bb.Get(), &rd, &rtv);
        ID3D11RenderTargetView* r = rtv.Get(); ID3D11ShaderResourceView* none = nullptr; ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(1, &r, nullptr);
        D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; ctx->RSSetViewports(1, &vp); ctx->RSSetState(rast.Get()); ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        ID3D11Buffer* b = cb.Get(); ctx->VSSetConstantBuffers(0, 1, &b); ctx->PSSetConstantBuffers(0, 1, &b); ID3D11SamplerState* s = smp.Get(); ctx->PSSetSamplers(0, 1, &s);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (Landed()) { CB k{}; k.prm[0] = fakeLinear; SetCB(k); Bind(vsFull.Get(), psExact.Get(), deskSrv.Get()); ctx->Draw(3, 0); return; }
        { CB k{}; k.col[3] = t.back; k.scr[0] = white; SetCB(k); Bind(vsFull.Get(), psBack.Get(), blurS[0].Get()); ctx->Draw(3, 0); }
        ctx->OMSetBlendState(blend.Get(), nullptr, ~0u); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); Bind(vs.Get(), psMain.Get(), nullptr);

        // the desktop
        const float p = main.x, pc = std::clamp(p, 0.f, 1.f); const Pose ps = Lerp(Pose{}, Lerp(PoseA(), PoseB(), layoutS.x), p); const Plane pl = MakePlane(ps, (float)W, (float)H, D);
        const float hw = W * .5f, hh = H * .5f, rad = t.radius * S * Smooth(0, .5f, pc) / std::max(.3f, t.aS);
        Shadow(pl, 0, 0, hw, hh, rad, 120 * S, 34 * S * pc, t.shadow * Smooth(0, .4f, pc));
        for (int i = 0; i < deskN; ++i) {
            const float off = (i - deskS.x) * 1.012f; if (std::fabs(off) >= 1) continue; ID3D11ShaderResourceView* sv = DeskPic(i); if (!sv) continue;
            CB k = Base(pl, 0, 0, hw, hh, rad, 2, 0); k.uvx[2] = -off; Quad(k, sv);
        }
        Ring(pl, 0, 0, hw, hh, rad, 1.5f * S / t.aS, .16f * Smooth(.1f, .6f, pc), 1, 1, 1);

        const float vis = Smooth(.02f, .35f, pc);   // nothing extra is left on screen when the desktop lands
        const Plane rp = RowPlane(); const float tw = t.TileW(deskN) * S * .5f, th = tw * H / W;
        for (int i = 0; i < deskN; ++i) {
            const float in = tile[i].x, a = std::clamp(in * 1.4f, 0.f, 1.f) * vis * (Going(i) ? .4f : 1.f); if (a <= .001f) continue;
            const float x = tileX[i].x, y = (1 - in) * 90 * S, h = tileHover[i].x, g = 1 + .035f * h, w = tw * g, he = th * g, rr = 10 * S; const float act = std::clamp(1 - std::fabs(deskS.x - i), 0.f, 1.f);
            Shadow(rp, x, y, w, he, rr, 30 * S, 8 * S, .35f * a); if (auto* sv = DeskPic(i)) Picture(rp, x, y, w, he, rr, a, sv, false, h); else { CB k = Base(rp, x, y, w, he, rr, 2, 5); k.col[0] = k.col[1] = k.col[2] = .02f; k.col[3] = a; Quad(k, nullptr); }
            if (act > 0) Ring(rp, x, y, w + 3 * S, he + 3 * S, rr + 3 * S, 3 * S, a * act, 1, 1, 1);
            if (label[i].srv) { CB k = Base(rp, x, y + he + 24 * S, tw, 15 * S, 0, 0, 4); k.col[3] = a * (.6f + .4f * act); Quad(k, label[i].srv.Get()); }
            if (canEdit && deskN > 1 && (h > .01f || tileShade[i].x > .01f) && !Going(i)) {   // the cross. The picture under it can be of any colour: its top is darkened, to keep the icon readable
                const Btn b = TileButton(tw, th); const float v = a * h, bx = x + b.x * g, by = y + b.y * g, bh = b.h * g;
                { CB k = Base(rp, x, y, w, he, rr, 2, 7); k.prm[3] = he * 1.7f; k.scr[3] = .3f; k.col[3] = a * tileShade[i].x; Quad(k, nullptr); }
                if (auto* s = icon[0].srv.Get()) for (int e = 0; e < 4; ++e) { const float o = .9f * S; CB k = Base(rp, bx + (e == 0 ? -o : e == 1 ? o : 0), by + (e == 2 ? -o : e == 3 ? o : 0), bh, bh, 0, 0, 4); k.col[0] = k.col[1] = k.col[2] = 0; k.col[3] = .28f * v * (1 - tileHot[i].x); Quad(k, s); }   // a thin dark edge
                Face(rp, bx, by, bh, bh, 6 * S, 0, tileHot[i].x, v, 1);
            }
        }
        if (const float a = std::clamp(plus.x * 1.4f, 0.f, 1.f) * vis; a > .001f) { const float h = PlusH(); Face(rp, plusX.x, (1 - plus.x) * 90 * S, h, h * .75f, 10 * S, 3, plusHover.x, a); }   // a new desktop
        const Plane colP = ColPlane(), pinP = PinPlane(); std::lock_guard<std::mutex> l(setM);
        for (int q = 0; q < kSets; ++q) for (auto& c : sets[q]) {
            const Plane& cp = c->pin ? pinP : colP; float a = std::clamp(c->in.x * 1.5f, 0.f, 1.f) * vis * (1 - .6f * c->dim.x); if (a <= .001f) continue; const float y = c->pos.x - scroll[q].x, lim = t.colH * S * .5f;
            a *= Smooth(lim + 60 * S, lim - 10 * S, std::fabs(y) + c->h * .5f - c->h * .35f); if (a <= .001f) continue;
            const float x = (1 - c->in.x) * t.slide * S * (c->pinned ? -.8f : c->pin ? .5f : 1), g = 1 + .022f * c->hover.x, w = c->w * .5f * g, h = c->h * .5f * g, rr = (c->pin ? 11 : 16) * S;   // to and from the pinned column
            Shadow(cp, x, y, w, h, rr, 46 * S, 14 * S, .42f * a); Picture(cp, x, y, w, h, rr, a * t.cardAlpha, c->base.srv.Get(), true, c->hover.x);
            if (c->cap && c->cap->srv && c->tw > 0) {
                const float ar = (float)c->cap->tw / c->cap->th, bx = c->tw / c->th; float pw = c->tw, phh = c->th, u = 1, v = 1, r2 = (c->pin ? 6 : 9) * S;
                if (ar >= bx * .72f && ar <= bx) v = ar / bx; else if (ar < bx) pw = phh * ar; else if (ar <= bx * 1.25f) u = bx / ar; else phh = pw / ar;   // fill when only a little is cut off, otherwise fit
                CB k = Base(cp, x + c->tx * g, y + c->ty * g, pw * .5f * g, phh * .5f * g, r2, 2, 0); k.uvx[0] = u; k.uvx[1] = v; const float gain = hdr ? t.hdrGain : 1; k.col[0] = k.col[1] = k.col[2] = gain; k.col[3] = a * c->fade.x; Quad(k, c->cap->srv.Get());
            }
            if (c->hwnd && c->hover.x > .01f && q != kSetGone) {   // the buttons, over the end of the title
                const float v = a * c->hover.x, lift = .035f * c->hover.x; const Btn b1 = Button(*c, 1), b2 = Button(*c, 2); const float x0 = (b2.x - b2.h - 5 * S) * g, x1 = (b1.x + b1.h) * g;
                { CB k = Base(cp, x + (x0 + x1) * .5f, y + b1.y * g, (x1 - x0) * .5f, b1.h * g, 0, 2, 5); k.col[0] = .0137f + lift; k.col[1] = .0152f + lift; k.col[2] = .0194f + lift; k.col[3] = v; Quad(k, nullptr); }
                for (int i = 1; i <= 2; ++i) { const Btn& b = i == 1 ? b1 : b2; Face(cp, x + b.x * g, y + b.y * g, b.h * g, b.h * g, 6 * S, i == 1 ? 0 : c->pin ? 2 : 1, c->hot[i - 1].x, v); }
            }
            if (c->stuck) Ring(cp, x, y, w + 2 * S, h + 2 * S, rr + 2 * S, 3 * S, a, 1, .42f, .03f);   // asked to close, but it wants something first
            const bool sel = c == selCard || Chosen(*c); if (sel) Ring(cp, x, y, w + 3 * S, h + 3 * S, rr + 3 * S, 3.5f * S, a);
        }
    }
    // ---- input
    struct Btn { float x, y, h; };   // centre, relative to the card, and half size
    Btn Button(const Card& c, int i) const { const float m = c.pin ? 17.f : 25.f, step = c.pin ? 26.f : 36.f; return {c.w * .5f - (m + (i - 1) * step) * S, -c.h * .5f + (c.pin ? 17 : 22) * S, (c.pin ? 12 : 16) * S}; }
    std::shared_ptr<Card> hotCard;
    // part: 0 the card, 1 close, 2 pin
    bool HitCard(float mx, float my, int& set, std::shared_ptr<Card>& c, int& part) {
        for (int k = 0; k < (layout ? 1 : 2); ++k) {
            set = k ? kSetPin : layout ? kSetB : curDesk; float x, y; if (!Unproject(k ? PinPlane() : ColPlane(), mx, my, (float)W, (float)H, x, y) || std::fabs(y) > t.colH * S * .5f + 20) continue;
            for (auto& q : sets[set]) { const float dy = y - (q->pos.x - scroll[set].x); if (q->pinned || q->in.x <= .5f || std::fabs(x) >= q->w * .5f || std::fabs(dy) >= q->h * .5f) continue;
                c = q; part = 0; if (q->hwnd) for (int i = 1; i <= 2; ++i) { const Btn b = Button(*q, i); if (std::fabs(x - b.x) < b.h + 2 * S && std::fabs(dy - b.y) < b.h + 2 * S) part = i; } return true; }
        }
        return false;
    }
    float MaxScroll(int q) const { float m = 0; for (auto& k : sets[q]) if (!k->pinned) m = std::max(m, k->y + k->h * .5f - t.colH * S * .5f); return m > 1 ? m : 0; }

    // ---- choosing with the keyboard: down the column, then down the pinned one, and round again
    bool Chosen(const Card& c) const { return navWin && c.hwnd == navWin && c.pin == navPin && !c.pinned && c.want; }
    std::vector<std::shared_ptr<Card>> NavList() { std::vector<std::shared_ptr<Card>> v; if (!layout) for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) if (c->hwnd && !c->pinned) v.push_back(c); return v; }
    void Nav(int dir, bool tab) {   // setM held
        const auto v = NavList(); const int n = (int)v.size(); if (!n) return; int i = -1; for (int k = 0; k < n; ++k) if (v[k]->hwnd == navWin && v[k]->pin == navPin) i = k;
        if (i >= 0) i = (i + dir + n) % n; else if (navWin) i = std::clamp(navAt, 0, n - 1);   // the chosen one has gone: its place
        else {
            i = dir > 0 ? 0 : n - 1;
            if (tab && dir > 0) {   // like Alt+Tab: the window used before this one. One just chosen may still be on its way to the front
                const HWND cur = Recent::Root(NowMs() - chosenAt < 600 ? chosen : GetForegroundWindow()); int at = -1; auto find = [&](auto f) { for (int k = 0; k < n && at < 0; ++k) if (f(Recent::Root(v[k]->hwnd))) at = k; };
                for (HWND h : g_recent.Get()) if (h != cur && at < 0) find([&](HWND r) { return r == h; }); find([&](HWND r) { return r != cur; }); if (at >= 0) i = at;
            }
        }
        navAt = i; navWin = v[i]->hwnd; navPin = v[i]->pin; const int q = navPin ? kSetPin : curDesk; const float lim = t.colH * S * .5f, top = v[i]->y - v[i]->h * .5f, bot = v[i]->y + v[i]->h * .5f; float& s = scroll[q].target; if (top - s < -lim) s = top + lim; if (bot - s > lim) s = bot - lim; s = std::clamp(s, 0.f, MaxScroll(q)); dirty = true;
    }
    void SetClosing(bool x) { closing = x; g_closing = x; PostMessageW(g_hwnd, WM_APP_NAV, !x, 0); }   // the letters go back to the window at once
    // The window comes to the front underneath while the desktop flies back. If it is gone by now, look again.
    void Choose(const Card& k) {
        if (!IsWindow(k.hwnd)) { WorkSoon(); return; } if (k.pin && k.desk >= 0 && k.desk < deskN && k.desk != curDesk) SwitchTo(k.desk); chosen = k.hwnd; chosenAt = NowMs(); g_desks.Front(k.hwnd); SetClosing(true);
    }
    void Pick(bool leave) {   // leave: with nothing chosen, go back
        std::shared_ptr<Card> k; if (!(leave && layout)) { std::lock_guard<std::mutex> l(setM); for (auto& c : NavList()) if (c->hwnd == navWin && c->pin == navPin) k = c; }
        if (k) Choose(*k); else if (leave) SetClosing(true);
    }
    void NavDue() {   // keys pressed before the cards were there
        if (!navPend || closing) return; { std::lock_guard<std::mutex> l(setM); if (desks.empty() || !setReady[curDesk] || !setReady[kSetPin]) return; while (navPend) { const int d = navPend > 0 ? 1 : -1; navPend -= d; Nav(d, navTab); } } if (pickPend) { pickPend = false; Pick(pickLeave); }
    }
    // Asks the window, as its own close button would. The card goes when the window has gone.
    void CloseCard(Card& k) {
        if (!IsWindow(k.hwnd)) { WorkSoon(); return; } if (!IsWindowEnabled(k.hwnd)) { Choose(k); return; }   // it waits for the answer to a dialog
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
        if (part) *part = 0; if (layout) return -1; float x, y; if (!Unproject(RowPlane(), mx, my, (float)W, (float)H, x, y)) return -1; const float tw = t.TileW(deskN) * S * .5f, th = TileH();
        for (int i = 0; i < deskN; ++i) if (tile[i].x > .5f && std::fabs(x - tileX[i].x) < tw && y > -th && y < th + 40 * S) { const Btn b = TileButton(tw, th); if (part && canEdit && deskN > 1 && !Going(i) && std::fabs(x - tileX[i].x - b.x) < b.h + 2 * S && std::fabs(y - b.y) < b.h + 2 * S) *part = 1; return i; }
        return CanAdd() && plus.x > .5f && std::fabs(x - plusX.x) < PlusH() + 2 * S && std::fabs(y) < PlusH() + 2 * S ? deskN : -1; }
    bool HitDesk(float mx, float my) { float x, y; return Unproject(MakePlane(Lerp(Pose{}, Lerp(PoseA(), PoseB(), layoutS.x), main.x), (float)W, (float)H, D), mx, my, (float)W, (float)H, x, y) && std::fabs(x) < W * .5f && std::fabs(y) < H * .5f; }

    void Aim() {   // targets for everything that comes and goes
        const bool on = open && !closing; std::lock_guard<std::mutex> l(setM);
        for (int q = 0; q < kSets; ++q) { const bool here = on && setReady[q] && (layout ? q == kSetB : q == curDesk || q == kSetPin); int i = 0; for (auto& c : sets[q]) { const bool want = here && !c->pinned; if (want != c->want) { c->want = want; c->delay = want ? (1 - std::clamp(c->in.x, 0.f, 1.f)) * (i * t.stagger + 50) : 0; } ++i; } }
        for (int i = 0; i < kMaxDesks; ++i) { const bool want = on && !layout && i < deskN; if (want != (tile[i].target > .5f) && tileDelay[i] <= 0) { if (want) tileDelay[i] = (1 - std::clamp(tile[i].x, 0.f, 1.f)) * (i * t.stagger + 110) + .01f; else tile[i].target = 0; } if (!want) { tileDelay[i] = 0; tile[i].target = 0; } }
        AimRow(); plus.target = on && !layout && CanAdd() ? tile[deskN - 1].target : 0;   // comes with the last desktop
    }
    bool Step(float dt) {   // true while anything moves
        const float ms = dt * 1000; bool mv = false; const bool out_ = !open || closing;
        // On the way back the spring aims a hair past the screen and is stopped there, instead of
        // creeping up on it: the last pixel would otherwise take as long as the first thousand.
        main.target = out_ ? -.003f : 1.f; if (g_hold != 1) main.Step(dt, Spring::Omega(out_ ? t.exit : t.enter), out_ ? 1.f : t.damping);
        const float dd = deskS.x - curDesk, side = dd > 0 ? 1.f : -1.f; deskS.target = out_ && dd != 0 ? curDesk - side * .003f : (float)curDesk; deskS.Step(dt, Spring::Omega(out_ ? std::min(t.desk, t.exit) : t.desk));
        if (out_ && main.x <= 0) { main.x = 0; main.v = 0; } if (out_ && (deskS.x - curDesk) * side <= 0) { deskS.x = (float)curDesk; deskS.v = 0; }
        if (!out_) { if (main.Rest(1e-4f, 1e-3f)) main.Snap(); else mv = true; if (deskS.Rest(1e-4f, 1e-3f)) deskS.Snap(); else mv = true; } else mv = true;
        layoutS.target = (float)layout; layoutS.Step(dt, Spring::Omega(t.layout)); if (layoutS.Rest(1e-4f, 1e-3f)) layoutS.Snap(); else mv = true;
        auto ease = [&](Spring& s, float w) { s.Step(dt, w); if (s.Rest(5e-4f, 5e-3f)) s.Snap(); else mv = true; };
        for (int i = 0; i < kMaxDesks; ++i) { if (tileDelay[i] > 0) { mv = true; if ((tileDelay[i] -= ms) <= 0) { tileDelay[i] = 0; tile[i].target = 1; } } ease(tile[i], Spring::Omega(tile[i].target > .5f ? t.card : t.card * .6f)); ease(tileHover[i], 34); tileShade[i].target = tileHover[i].target; ease(tileShade[i], 16); tileHot[i].target = hotTile == i ? 1.f : 0.f; ease(tileHot[i], 34); }
        ease(plus, Spring::Omega(plus.target > .5f ? t.card : t.card * .6f)); ease(plusHover, 34); auto glide = [&](Spring& s) { s.Step(dt, Spring::Omega(t.card)); if (s.Rest(.05f, 2.f)) s.Snap(); else mv = true; }; for (auto& s : tileX) glide(s); glide(plusX);
        std::lock_guard<std::mutex> l(setM);
        for (int q = 0; q < kSets; ++q) { ease(scroll[q], 24); for (auto& c : sets[q]) { if (c->want) { if (c->delay > 0) { c->delay -= ms; mv = true; } if (c->delay <= 0) c->in.target = 1; } else c->in.target = 0;
            ease(c->in, Spring::Omega(c->in.target > .5f ? t.card : t.card * .6f)); ease(c->hover, 34); for (int b = 0; b < 2; ++b) { c->hot[b].target = hotBtn == b + 1 && c == hotCard && c->hover.target > .5f ? 1.f : 0.f; ease(c->hot[b], 34); } c->dim.target = c->closeAt && !c->stuck ? 1.f : 0.f; ease(c->dim, 22); if (c->cap && c->cap->srv) { c->fade.target = 1; ease(c->fade, 22); }
            c->pos.Step(dt, Spring::Omega(t.card)); if (c->pos.Rest(.05f, 2.f)) c->pos.Snap(); else mv = true; } }
        auto& gone = sets[kSetGone]; gone.erase(std::remove_if(gone.begin(), gone.end(), [](const std::shared_ptr<Card>& c) { return c->in.x < .02f; }), gone.end());
        return mv;
    }
    void Hover() {
        const float mx = (float)g_mx, my = (float)g_my; int s; std::shared_ptr<Card> c; int part = 0; const bool on = open && !closing && mx >= 0; std::lock_guard<std::mutex> l(setM); const bool hc = on && HitCard(mx, my, s, c, part); if (!hc) part = 0; if (part != hotBtn || (part && c != hotCard)) dirty = true; hotBtn = part; hotCard = hc ? c : nullptr; int tp = 0; const int ht = on && !hc ? HitTile(mx, my, &tp) : -1, hot = tp ? ht : -1; if (hot != hotTile) { hotTile = hot; dirty = true; }
        for (auto& q : sets) for (auto& k : q) k->hover.target = (hc && k == c) || (open && !closing && Chosen(*k)) ? 1.f : 0.f; for (int i = 0; i < kMaxDesks; ++i) tileHover[i].target = i == ht && ht < deskN ? 1.f : 0.f; plusHover.target = ht >= 0 && ht == deskN ? 1.f : 0.f; g_hand = hc || ht >= 0;
    }
    // ---- lifecycle
    std::function<void()> askWindows, dropWindows;
    void DropSets() { for (int q = 0; q < kSets; ++q) if (q != kSetB) { sets[q].clear(); setReady[q] = false; setGen[q] = 0; } hotCard = nullptr; }   // setM held
    bool Open(const Cmd& c) {
        sess = Session{}; sess.hotkey = c.t; sess.inject = g_injectAt.exchange(0); if (cfg.Reload()) { t.Load(cfg); Log(L"settings reloaded"); }
        if (!OpenDup()) return false; sess.dupReady = NowMs(); int r = CAP_NONE; for (int i = 0; i < 10 && r != CAP_NEW && r != CAP_ECHO; ++i) if ((r = Capture(50, true)) == CAP_LOST) break;
        if (r != CAP_NEW && r != CAP_ECHO) { Log(L"no desktop picture (%d)", r); dup.Reset(); return false; }
        sess.captured = NowMs(); D = t.eye * W; if (!t.live) dup.Reset();
        main = Spring{}; deskS = Spring{}; layoutS.x = layoutS.target = (float)layout; layoutS.v = 0; curDesk = live = backDesk = 0; deskN = 1; desks.clear(); closing = false; open = true; selCard = nullptr; g_desks.one = !t.live;
        { CURSORINFO c{sizeof c}; g_ownPtr = t.ownPtr && ptr[0].srv && !g_testPlain; g_over = GetCursorInfo(&c) && PtInRect(&od.DesktopCoordinates, c.ptScreenPos); }
        for (int i = 0; i < kMaxDesks; ++i) { pic[i].valid = pic[i].frozen = pic[i].stale = false; tile[i] = Spring{}; tileHover[i] = tileShade[i] = tileHot[i] = Spring{}; tileDelay[i] = 0; }
        plus = plusHover = Spring{}; canEdit = false; hotTile = -1; addPend = 0; rmPend.clear(); rmSent.clear(); instGen = 0; SnapRow();
        navWin = nullptr; navPend = 0; pickPend = false; navAt = -1;
        { std::lock_guard<std::mutex> l(setM); { std::lock_guard<std::mutex> k(g_desks.m); openGen = g_desks.listGen; } DropSets(); for (int q = 0; q < kSets; ++q) { scroll[q] = Spring{}; for (auto& k : sets[q]) { k->in = k->hover = Spring{}; k->want = false; } } }
        askWindows(); Backdrop(); g_visible = true; g_closing = false; g_openedAt = NowMs(); g_renderBeat = NowMs();
        Frame(false);   // identical to the screen, and already in the window when it appears
        SetWindowPos(g_hwnd, HWND_TOPMOST, od.DesktopCoordinates.left, od.DesktopCoordinates.top, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
        sess.shown = NowMs(); last = NowMs(); carry = 0; return true;
    }
    void Hide() {
        if (g_ownPtr.exchange(false)) { DWORD_PTR r; SendMessageTimeoutW(g_hwnd, WM_APP_PTR, 0, 0, SMTO_ABORTIFHUNG, 50, &r); }   // the system pointer is back before the view goes
        for (const GUID& id : rmPend) g_desks.Remove(id); rmPend.clear(); for (; addPend > 0; --addPend) g_desks.Create();   // asked for, and still waiting for a slide to end
        ShowWindow(g_hwnd, SW_HIDE); g_visible = false; open = closing = false; g_ownPtr = g_over = false; ptrAt = {-1, -1}; dup.Reset(); { std::lock_guard<std::mutex> l(setM); DropSets(); selCard = nullptr; } dropWindows(); g_hand = false;
        PostMessageW(g_hwnd, WM_APP_STATE, 0, 0); Report();
        if (g_keepSessions) { std::lock_guard<std::mutex> l(g_sessM); g_sessions.push_back(sess); }
    }
    void Report() {
        if (sess.f.size() < 3) return; std::vector<double> iv; int over = 0; for (size_t i = 1; i < sess.f.size(); ++i) if (sess.f[i].anim && !sess.f[i].gap && sess.f[i - 1].anim) { double d = sess.f[i].start - sess.f[i - 1].start; iv.push_back(d); if (d > 1.5 * period) ++over; }
        if (iv.empty()) return; std::sort(iv.begin(), iv.end()); Log(L"cycle: hotkey->first present %.1f ms (dup %.1f, capture %.1f), %zu animated frames, interval median %.2f p99 %.2f max %.2f ms, %d late", sess.firstPresent - sess.hotkey, sess.dupReady - sess.hotkey, sess.captured - sess.hotkey, iv.size(), iv[iv.size() / 2], iv[(size_t)(iv.size() * .99)], iv.back(), over);
    }
    void SaveDump(const std::wstring& path) {
        ComPtr<ID3D11Texture2D> bb; swap->GetBuffer(0, IID_PPV_ARGS(&bb)); SaveTexture(bb.Get(), path);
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
    void Frame(bool anim) {
        if (mustWait && frameWait) { WaitForSingleObjectEx(frameWait, 200, TRUE); mustWait = false; }
        const double a = NowMs(); if (g_testHangRender) Sleep(INFINITE);
        const int q = qn++ & 7; bool tq = false; if (qbusy[q]) { D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj; UINT64 x0, x1; if (ctx->GetData(qd[q].Get(), &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && ctx->GetData(q0[q].Get(), &x0, 8, 1) == S_OK && ctx->GetData(q1[q].Get(), &x1, 8, 1) == S_OK) { qbusy[q] = false; if (!dj.Disjoint && dj.Frequency) sess.gpu.push_back(float((x1 - x0) * 1000.0 / dj.Frequency)); } }
        if (!qbusy[q]) { tq = true; ctx->Begin(qd[q].Get()); ctx->End(q0[q].Get()); }
        if (sess.firstPresent && t.live && dup) { const int r = Capture(0, false); (void)r; }   // the newest desktop there is
        if (sess.firstPresent) Pictures(2);
        if (anim) { const double now = NowMs(); double el = now - last + carry; last = now; int n = std::max(1, (int)std::lround(el / period)); carry = std::clamp(el - n * period, -period, period); if (n * period > 60) { n = std::max(1, (int)(60 / period)); carry = 0; } dirty = Step(float(n * period / 1000)); }
        Draw(); if (tq) { ctx->End(q1[q].Get()); ctx->End(qd[q].Get()); qbusy[q] = true; }
        if (!dumpNext.empty()) { SaveDump(dumpNext); dumpNext.clear(); }
        IF_RECORDING(if (g_rec.Wants()) { ComPtr<ID3D11Texture2D> bb; swap->GetBuffer(0, IID_PPV_ARGS(&bb)); RecordPicture(bb.Get()); recNew = recFresh = true; })
        const double c = NowMs(); swap->Present(1, 0); mustWait = true; echo = std::min(echo + 1, 3); echoT = NowMs(); const double e = NowMs(); UINT id = 0; swap->GetLastPresentCount(&id);
        if (!sess.firstPresent) { sess.firstPresent = e; sess.firstId = id; } else if (!sess.moveId && main.x > 0) sess.moveId = id;
        DXGI_FRAME_STATISTICS fs; if (SUCCEEDED(swap->GetFrameStatistics(&fs)) && (sess.s.empty() || sess.s.back().id != fs.PresentCount)) sess.s.push_back({fs.PresentCount, fs.PresentRefreshCount, QpcToMs(fs.SyncQPCTime.QuadPart)});
        sess.f.push_back({a, c - a, e, main.x, id, anim, rested}); rested = false; lastRender = e; g_renderBeat = NowMs();
    }
    void Handle(const Cmd& c) {
        IF_RECORDING(if (c.id == CMD_REC) { ToggleRecording(); return; })
        if (!open) { if (c.id == CMD_TOGGLE) { if (Open(c)) { PostMessageW(g_hwnd, WM_APP_STATE, 1, 0); Aim(); } else PostMessageW(g_hwnd, WM_APP_STATE, 0, 0); } return; }
        auto close = [&](bool x) { SetClosing(x); };
        switch (c.id) {
        case CMD_TOGGLE: if (closing || pickPend) { std::lock_guard<std::mutex> l(setM); navWin = nullptr; navAt = -1; navPend = 0; pickPend = false; selCard = nullptr; close(false); } else close(true); break;   // on its way back, or about to be: open again, as new
        case CMD_CLOSE: close(true); break;
        case CMD_ABORT: main = Spring{}; deskS = Spring{}; curDesk = live = 0; Hide(); return;
        case CMD_LAYOUT: if (kWidgets && !closing) layout ^= 1; break;
        case CMD_DESK: if (!closing && !layout) SwitchTo(c.a); break;
        case CMD_STEP: if (!closing && !layout) SwitchTo(curDesk + c.a); break;
        case CMD_DESKADD: if (!closing && !layout) AddDesk(); break;
        case CMD_DESKDEL: if (!closing && !layout) RemoveDesk(c.a); break;
        case CMD_NAV: if (!closing && !layout) { navPend += c.a; navTab = c.b != 0; NavDue(); } break;
        case CMD_PICK: if (closing) break; if (navPend) { pickPend = true; pickLeave = c.a != 0; } else Pick(c.a != 0); break;
        case CMD_DESKS: Install(); break;
        case CMD_DESKSYNC: if (live >= 0 && c.a >= 0 && c.a < deskN && c.a != live) { pic[live].stale = true; live = curDesk = c.a; pic[live].frozen = false; deskS = Spring{}; deskS.x = deskS.target = (float)live; } break;   // switched from outside: the picture is there already
        case CMD_WHEEL: { std::lock_guard<std::mutex> l(setM); float px, py; const bool op = !layout && Unproject(PinPlane(), (float)g_mx, (float)g_my, (float)W, (float)H, px, py) && std::fabs(px) < t.pinW * S * .5f + 8 * S; const int q = layout ? kSetB : op ? kSetPin : curDesk; scroll[q].target = std::clamp(scroll[q].target - c.a / 120.f * 160 * S, 0.f, MaxScroll(q)); break; }
        case CMD_CLICK: { if (closing) break; int s, part = 0; std::shared_ptr<Card> k; bool hit; { std::lock_guard<std::mutex> l(setM); hit = HitCard((float)c.a, (float)c.b, s, k, part); if (hit && !part) selCard = selCard == k && !k->hwnd ? nullptr : k;
              if (part && std::fabs(k->pos.x - k->pos.target) > 6 * S) break; }   // the cards are moving up: this may not be the one that was meant
            if (part == 1) { CloseCard(*k); break; } if (part == 2) { TogglePin(*k); break; }
            if (hit) { if (k->hwnd) Choose(*k); break; } int tp = 0; const int i = HitTile((float)c.a, (float)c.b, &tp); if (i >= 0 && i == deskN) AddDesk(); else if (i >= 0 && tp) RemoveDesk(i); else if (i >= 0) SwitchTo(i); else if (HitDesk((float)c.a, (float)c.b)) close(true); break; }
        }
        Aim(); dirty = true;
    }
    void Warm() {   // everything the first open would otherwise pay for, in the hidden window
        if (!OpenDup()) return; const int r = Capture(100, true); if (r == CAP_NEW || r == CAP_ECHO) { D = t.eye * W; Backdrop(); main.x = .5f; { std::lock_guard<std::mutex> l(setM); for (auto& c : sets[kSetB]) c->in.x = 1; } Draw(); swap->Present(0, 0); mustWait = true; main = Spring{}; std::lock_guard<std::mutex> l(setM); for (auto& c : sets[kSetB]) c->in = Spring{}; }
        dup.Reset();
    }
    void Loop() {
        DWORD ti = 0; AvSetMmThreadCharacteristicsW(L"Games", &ti); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        Warm(); int again = 30;   // started at sign-in, there may be no desktop to capture yet
        while (!g_quit) {
            if (!open) { IF_RECORDING(if (g_rec.On()) RecordDesktop(); else if (g_rec.Busy()) Sleep(5); else) { dup.Reset(); const bool cold = !swap && again > 0; if (WaitForSingleObject(g_wake, cold ? 2000 : INFINITE) == WAIT_TIMEOUT) { --again; Warm(); } } }
            for (;;) { Cmd c; { std::lock_guard<std::mutex> l(g_cmdM); if (g_cmds.empty()) break; c = g_cmds.front(); g_cmds.pop_front(); } if (c.id == CMD_QUIT) return; Handle(c); }
            if (!open) continue; g_renderBeat = NowMs(); CheckSwitch(); EditDue(); NavDue(); Aim(); Hover(); if (poke.exchange(false)) dirty = true;
            if (!dirty) for (int i = 0; i < deskN; ++i) dirty |= !tileHover[i].Rest() || tileX[i].x != tileX[i].target; if (!dirty) dirty = !plus.Rest() || !plusHover.Rest() || plusX.x != plusX.target; if (!dirty) { std::lock_guard<std::mutex> l(setM); for (auto& q : sets) for (auto& c : q) dirty |= !c->hover.Rest() || !c->in.Rest() || !c->dim.Rest() || c->pos.x != c->pos.target || (c->want && c->in.target < .5f); }
            if (dirty) { if (NowMs() - last > 100) { last = NowMs() - period; carry = 0; } Frame(true); if (closing && Landed() && g_hold != 2) Hide(); continue; }
            // settled: draw only for new content, at most idle_max_fps
            rested = true; if (PointerDue()) { Frame(false); if (dirty) last = NowMs(); continue; }   // follows the mouse at full rate
            const bool quick = g_ownPtr && NowMs() - ptrMoved < 200; if (quick) WaitForSingleObject(g_wake, 8);
            bool fresh = false; if (t.live) { const int r = Capture(quick ? 0 : 8, false); fresh = r == CAP_NEW; if (r == CAP_LOST) Sleep(8); } else WaitForSingleObject(g_wake, 8);
            fresh |= Pictures(99);
            pending |= fresh; if (pending && NowMs() - lastRender >= 1000.0 / t.idleFps - .5 * period) { pending = false; Frame(false); }
            if (dirty) last = NowMs();
        }
    }
    bool pending = false, rested = false; int ptrApart = 0, ptrBaked = 0;   // pointer updates: beside the picture / not (hidden or painted into it)
};
static Renderer g_r;

#include "worker.h"
#include "test.h"
#include "shell.h"
