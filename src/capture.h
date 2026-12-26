// Live pictures of windows, taken in a process of their own.
//
// Windows.Graphics.Capture keeps one buffer the size of the window for every capture that has been closed, and gives it
// back only when the process ends. (Windows 11, with different display drivers; the order of closing, emptying or
// shrinking the frame pool first, a device of its own for the captures: nothing changes it. The same is reported as
// robmikh/Win32CaptureSample issue 77.) The overview captures every window each time it opens, so in one process the
// graphics memory grew by about a hundred megabytes an opening and never came back.
//
// So the captures are made by a helper: this same program, started with --capture. It copies each new frame into a
// texture that both processes can open. When the overview has closed the helper is ended, which is what gives the
// memory back, and the next one is started at once, so that it is there and waiting when the overview opens again.
//
// The two talk through a piece of shared memory and two events, all without names and handed down at the start; nothing
// else can reach them. A slot of that memory is one capture: the program asks (SLOT_ASKED), the helper answers
// (SLOT_ON, SLOT_FAILED), the program lets go (SLOT_STOP), the helper clears up (SLOT_FREE).
//
// Windows 10 draws a yellow frame around whatever is being captured, and has no way to turn it off. It would be seen in the
// picture of the desktop. It also refuses to capture the window that holds the wallpaper and the icons. So there the helper
// does not capture the window itself but one of its own (CapStage), that nobody sees and that shows a live DWM thumbnail of the
// window at full size. The frame is then around that one. Windows 10 also has no shortest time between two pictures and hands
// over one for every picture of the screen, changed or not: the helper keeps the time itself, and leaves out what is the same.
#pragma once
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")
static const int kCapSlots = 256;
enum : LONG { SLOT_FREE, SLOT_ASKED, SLOT_ON, SLOT_FAILED, SLOT_STOP };
// gen: odd while the helper writes tex, w and h, and another number for every new texture (the window changed its size).
// frames: counts the frames copied into the texture.
struct CapSlot { volatile LONG state; LONG hdr; volatile LONG interval, err; DWORD pid, tid; UINT64 hwnd, tex; volatile LONG gen; LONG w, h; volatile LONG frames; };
struct CapShare { volatile LONG ready; LONG err, sealed, pad; LUID adapter; CapSlot slot[kCapSlots]; };   // ready: 1 the helper has its device, -1 it could not make one
inline LONG SharedRead(volatile LONG* value) { return InterlockedCompareExchange(value, 0, 0); }
inline bool g_capSealed = false;   // this process loads signed files only (shell.h), and so shall the helper

// ---- the helper, as the program sees it
struct CapHost {
    HANDLE proc = nullptr, map = nullptr, wake = nullptr, done = nullptr; CapShare* sh = nullptr; std::atomic<bool> used{false}, dead{false};
    static std::shared_ptr<CapHost> Launch(LUID adapter) {
        auto h = std::make_shared<CapHost>(); SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; HANDLE self = nullptr;
        h->map = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(CapShare), nullptr); h->wake = CreateEventW(&sa, FALSE, FALSE, nullptr); h->done = CreateEventW(&sa, FALSE, FALSE, nullptr);
        if (h->map) h->sh = (CapShare*)MapViewOfFile(h->map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CapShare));
        if (!h->sh || !h->wake || !h->done || !DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0)) { Log(L"capture helper: nothing to talk through (%lu)", GetLastError()); return nullptr; }
        h->sh->adapter = adapter; h->sh->sealed = g_capSealed;
        const std::wstring exe = ExePath(); if (exe.empty()) { CloseHandle(self); return nullptr; } wchar_t handles[128];
        swprintf_s(handles, L" --capture %llx %llx %llx %llx", (UINT64)(UINT_PTR)h->map, (UINT64)(UINT_PTR)h->wake, (UINT64)(UINT_PTR)h->done, (UINT64)(UINT_PTR)self);
        std::wstring line = L"\"" + exe + L"\"" + handles;
        // These four handles and no others: it is to see this process end (self), not to reach into it.
        HANDLE give[4] = {h->map, h->wake, h->done, self}; SIZE_T n = 0; InitializeProcThreadAttributeList(nullptr, 1, 0, &n); std::vector<BYTE> buf(n); const auto al = (LPPROC_THREAD_ATTRIBUTE_LIST)buf.data();
        STARTUPINFOEXW si{}; si.StartupInfo.cb = sizeof si; PROCESS_INFORMATION pi{}; BOOL ok = FALSE; DWORD e = 0;
        if (InitializeProcThreadAttributeList(al, 1, 0, &n)) { if (UpdateProcThreadAttribute(al, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof give, nullptr, nullptr)) { si.lpAttributeList = al; ok = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi); } e = GetLastError(); DeleteProcThreadAttributeList(al); } else e = GetLastError();
        CloseHandle(self); if (!ok) { Log(L"capture helper did not start (%lu): no live pictures of windows", e); return nullptr; }
        CloseHandle(pi.hThread); h->proc = pi.hProcess; return h;
    }
    bool Gone() { if (dead) return true; if (!proc || WaitForSingleObject(proc, 0) != WAIT_TIMEOUT) dead = true; return dead; }
    bool Ready(double ms) {   // it has its device: at most this long
        for (const double t0 = NowMs(); !sh->ready; ) { if (Gone() || NowMs() - t0 > ms) return false; WaitForSingleObject(done, 5); } return sh->ready == 1;
    }
    void End(DWORD wait = 0) { dead = true; if (proc) { TerminateProcess(proc, 0); if (wait) WaitForSingleObject(proc, wait); } }   // and with it everything its captures held
    ~CapHost() { End(); if (proc) CloseHandle(proc); if (sh) UnmapViewOfFile(sh); for (HANDLE h : {map, wake, done}) if (h) CloseHandle(h); }
};
// The one in use. The worker thread starts and ends them; kept here for the end of the program.
inline std::mutex g_capM; inline std::shared_ptr<CapHost> g_capHost;
inline void EndCaptureHelper() { std::lock_guard<std::mutex> l(g_capM); if (g_capHost) g_capHost->End(2000); g_capHost = nullptr; }   // gone before the program is: its file can be replaced then

// ---- live picture of one window, in the program
struct WinCap {
    HWND hwnd = nullptr; WindowId identity{}; std::shared_ptr<CapHost> host; int slot = -1; LONG gen = 0, seen = 0; bool f16 = false, told = false, broken = false;
    ComPtr<ID3D11Texture2D> from, tex; ComPtr<IDXGIKeyedMutex> lock; ComPtr<ID3D11ShaderResourceView> srv; int fw = 0, fh = 0, tw = 0, th = 0; int frames = 0; uint64_t updateEpoch = 0; bool epochFresh = false; double retryAt = 0, healthAt = 0; unsigned openFailures = 0;   // from: the helper's texture. tex: a copy with smaller versions of itself, to draw from

    // Worker thread. Waits for the helper's answer, which takes as long as starting the capture did here.
    bool Start(const std::shared_ptr<CapHost>& to, WindowId id, bool hdr, int minIntervalMs) {
        if (!id.Matches() || !to || to->Gone() || !to->Ready(3000)) return false; identity = id; hwnd = id.h; f16 = hdr; int at = -1;
        for (int i = 0; i < kCapSlots && at < 0; ++i) if (SharedRead(&to->sh->slot[i].state) == SLOT_FREE) at = i;
        if (at < 0) return false; CapSlot& s = to->sh->slot[at];
        s.hwnd = (UINT64)(UINT_PTR)id.h; s.pid = id.pid; s.tid = id.tid; s.hdr = hdr; InterlockedExchange(&s.interval, minIntervalMs); InterlockedExchange(&s.err, 0); gen = SharedRead(&s.gen); seen = SharedRead(&s.frames); InterlockedExchange(&s.state, SLOT_ASKED); SetEvent(to->wake);
        for (const double t0 = NowMs(); SharedRead(&s.state) == SLOT_ASKED; ) { if (to->Gone() || NowMs() - t0 > 1500) break; WaitForSingleObject(to->done, 5); }
        if (InterlockedCompareExchange(&s.state, SLOT_STOP, SLOT_ASKED) == SLOT_ASKED) { SetEvent(to->wake); Log(L"window capture: no answer from the helper"); return false; }   // it clears up when it gets there
        const LONG state = SharedRead(&s.state);
        if (state != SLOT_ON) {
            Log(L"window capture failed 0x%08X", (unsigned)SharedRead(&s.err));
            // Failed startup has no active capture; STOP is still owned by the helper.
            InterlockedCompareExchange(&s.state, SLOT_FREE, SLOT_FAILED);
            return false;
        }
        host = to; slot = at; to->used = true;
        if (!identity.Matches() || to->Gone()) { Stop(); return false; }
        return true;
    }
    void SetInterval(int ms) {
        if (slot < 0 || !host || host->dead) return;
        auto& interval = host->sh->slot[slot].interval;
        if (SharedRead(&interval) != ms && InterlockedExchange(&interval, ms) != ms) SetEvent(host->wake);
    }
    // Render thread. True when there is a new picture.
    bool Update(ID3D11Device* d, ID3D11DeviceContext* c) {
        if (broken || slot < 0 || !host || host->dead) return false; CapSlot& s = host->sh->slot[slot];
        const double now = NowMs(); if (now < retryAt) return false;
        const LONG f = SharedRead(&s.frames);
        // A static window usually has no new frame. Periodically check generation/state
        // anyway so a dead/closed capture or invalidated surface is not missed.
        if (f == seen && now < healthAt) return false;
        healthAt = now + 250;
        if (SharedRead(&s.state) != SLOT_ON) { broken = true; return false; }
        const LONG g = SharedRead(&s.gen);
        if (g != gen && !(g & 1)) {
            if (NowMs() < retryAt) return false;
            const HANDLE t = (HANDLE)(UINT_PTR)s.tex; const int w = s.w, h = s.h;
            if (SharedRead(&s.gen) != g) return false;
            if (!t || w <= 0 || h <= 0) { gen = g; from.Reset(); lock.Reset(); openFailures = 0; return false; }
            ComPtr<ID3D11Texture2D> x; ComPtr<IDXGIKeyedMutex> keyed;
            HRESULT hr = d->OpenSharedResource(t, IID_PPV_ARGS(&x)); if (SUCCEEDED(hr)) hr = x.As(&keyed);
            if (FAILED(hr)) {
                if (!told) { told = true; Log(L"window picture: shared texture unavailable 0x%08X", (unsigned)hr); }
                retryAt = NowMs() + 100;
                if (++openFailures >= 4) broken = true;
                return false;
            }
            // A new resize can invalidate a handle during OpenSharedResource. Only publish a
            // consistently described texture, and validate dimensions independently.
            D3D11_TEXTURE2D_DESC sd{}; x->GetDesc(&sd);
            if (SharedRead(&s.gen) != g) return false;
            if (sd.Width != (UINT)w || sd.Height != (UINT)h) { broken = true; return false; }
            gen = g; from = x; lock = keyed; fw = w; fh = h; openFailures = 0; retryAt = 0; told = false;
        }
        if (!from || f == seen) return false;
        if (!tex || tw != fw || th != fh) {
            tex.Reset(); srv.Reset(); tw = th = 0;
            CD3D11_TEXTURE2D_DESC td(f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_TYPELESS, fw, fh, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1);
            if (FAILED(d->CreateTexture2D(&td, nullptr, &tex)) || FAILED(d->CreateShaderResourceView(tex.Get(), &vd, &srv))) { tex.Reset(); srv.Reset(); retryAt = NowMs() + 250; if (++openFailures >= 4) broken = true; return false; } openFailures = 0; tw = fw; th = fh;
        }
        // Not while the helper is writing it: then the next time. (Abandoned: the helper ended while it had it.)
        if (const HRESULT hr = lock->AcquireSync(0, 0); hr != S_OK) { if (hr == (HRESULT)WAIT_ABANDONED || FAILED(hr)) broken = true; return false; }
        D3D11_BOX b{0, 0, 0, (UINT)fw, (UINT)fh, 1}; c->CopySubresourceRegion(tex.Get(), 0, 0, 0, 0, from.Get(), 0, &b); if (FAILED(lock->ReleaseSync(0))) { broken = true; return false; } c->GenerateMips(srv.Get()); seen = f; ++frames; return true;
    }
    void Stop() {
        if (slot >= 0 && host) {
            auto& state = host->sh->slot[slot].state;
            const LONG old = InterlockedCompareExchange(&state, SLOT_STOP, SLOT_ON);
            if (old == SLOT_ON) SetEvent(host->wake);
            else if (old == SLOT_FAILED) InterlockedCompareExchange(&state, SLOT_FREE, SLOT_FAILED);
        }
        slot = -1; from.Reset(); lock.Reset(); host = nullptr;
    }
    ~WinCap() { Stop(); }
};

// ---- the helper itself
struct CapStage {   // Windows 10: the window that is captured in place of the real one
    HWND own = nullptr; HTHUMBNAIL th = nullptr; SIZE at{}; double looked = 0;
    static bool Needed() { using winrt::Windows::Foundation::Metadata::ApiInformation; static const bool b = !ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsBorderRequired"); return b; }
    static constexpr DWORD kEx = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP;
    HRESULT Open(HWND real) {
        static const ATOM cls = [] { WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"DesktopTilt.stage"; return RegisterClassW(&c); }(); if (!cls) return E_FAIL;
        own = CreateWindowExW(kEx, L"DesktopTilt.stage", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); if (!own) return HRESULT_FROM_WIN32(GetLastError());
        // Cloaked before it is shown: never on the screen, but composed all the same. It has to lie on a monitor, though, or it counts as 0x0.
        BOOL on = TRUE; HRESULT hr = DwmSetWindowAttribute(own, DWMWA_CLOAK, &on, sizeof on); if (FAILED(hr)) return hr;
        if (FAILED(hr = DwmRegisterThumbnail(own, real, &th))) return hr; if (!Fit()) return E_INVALIDARG; ShowWindow(own, SW_SHOWNA); return S_OK;
    }
    bool Fit() {   // as large as the real one is now. False: there is nothing to show
        SIZE z{}; if (!th || FAILED(DwmQueryThumbnailSourceSize(th, &z)) || z.cx < 1 || z.cy < 1) return false; if (z.cx == at.cx && z.cy == at.cy) return true;
        if (!SetWindowPos(own, HWND_BOTTOM, 0, 0, z.cx, z.cy, SWP_NOACTIVATE)) return false; DWM_THUMBNAIL_PROPERTIES p{}; p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY; p.rcDestination = {0, 0, z.cx, z.cy}; p.opacity = 255; p.fVisible = TRUE;
        if (FAILED(DwmUpdateThumbnailProperties(th, &p))) return false; at = z; return true;
    }
    bool Resized() { const double now = NowMs(); if (now - looked < 100) return false; looked = now; const SIZE was = at; return Fit() && (was.cx != at.cx || was.cy != at.cy); }
    // Only an ordinary window can be made an item to capture. It is one for that moment; cloaked, so the taskbar and Alt+Tab do not notice.
    void Plain(bool yes) { SetWindowLongPtrW(own, GWL_EXSTYLE, yes ? kEx & ~(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE) : kEx); }
    void Close() { if (th) DwmUnregisterThumbnail(th); if (own) DestroyWindow(own); th = nullptr; own = nullptr; at = {}; }   // on the thread that opened it
};
struct CapSame {   // Windows 10: is a new picture any different from the last one. Asked of the graphics card, which counts the blocks of 8 x 8 pixels that differ
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps; ComPtr<ID3D11Texture2D> t; ComPtr<ID3D11RenderTargetView> rt; UINT tw = 0, th = 0;
    bool Init(ID3D11Device* d) {
        static const char code[] = "Texture2D<float4> a : register(t0); Texture2D<float4> b : register(t1);"
            "float4 V(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }"
            "float4 P(float4 p : SV_Position) : SV_Target { int2 o = int2(p.xy) * 8; float d = 0; for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { int3 k = int3(o + int2(x, y), 0); d += dot(abs(a.Load(k) - b.Load(k)), 1); } if (d == 0) discard; return 1; }";
        ComPtr<ID3DBlob> v, p; return SUCCEEDED(D3DCompile(code, sizeof code - 1, nullptr, nullptr, nullptr, "V", "vs_4_0", 0, 0, &v, nullptr)) && SUCCEEDED(D3DCompile(code, sizeof code - 1, nullptr, nullptr, nullptr, "P", "ps_4_0", 0, 0, &p, nullptr)) &&
            SUCCEEDED(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs)) && SUCCEEDED(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
    }
    bool Ask(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* a, ID3D11Texture2D* b, int w, int h, ComPtr<ID3D11Query>& q) {   // false: it cannot be told
        const UINT cw = (w + 7) / 8, ch = (h + 7) / 8; if (!ps) return false; CD3D11_QUERY_DESC qd(D3D11_QUERY_OCCLUSION); if (!q && FAILED(d->CreateQuery(&qd, &q))) return false;
        if (cw > tw || ch > th) { tw = std::max(tw, cw); th = std::max(th, ch); t.Reset(); rt.Reset(); CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_R8_UNORM, tw, th, 1, 1, D3D11_BIND_RENDER_TARGET); if (FAILED(d->CreateTexture2D(&td, nullptr, &t)) || FAILED(d->CreateRenderTargetView(t.Get(), nullptr, &rt))) { tw = th = 0; return false; } }
        ComPtr<ID3D11ShaderResourceView> s[2]; if (FAILED(d->CreateShaderResourceView(a, nullptr, &s[0])) || FAILED(d->CreateShaderResourceView(b, nullptr, &s[1]))) return false;
        ID3D11RenderTargetView* r = rt.Get(); ID3D11ShaderResourceView *sv[2] = {s[0].Get(), s[1].Get()}, *none[2] = {}; CD3D11_VIEWPORT vp(0.f, 0.f, (float)cw, (float)ch);
        c->OMSetRenderTargets(1, &r, nullptr); c->RSSetViewports(1, &vp); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs.Get(), nullptr, 0); c->PSSetShader(ps.Get(), nullptr, 0); c->PSSetShaderResources(0, 2, sv);
        c->Begin(q.Get()); c->Draw(3, 0); c->End(q.Get()); c->PSSetShaderResources(0, 2, none); return true;
    }
    static bool Differs(ID3D11DeviceContext* c, ID3D11Query* q, double deadline) {   // unknown means draw new frame
        UINT64 n = 0; do { const HRESULT hr = c->GetData(q, &n, sizeof n, D3D11_ASYNC_GETDATA_DONOTFLUSH); if (hr != S_FALSE) return FAILED(hr) || n > 0; if (NowMs() >= deadline) break; Sleep(0); } while (NowMs() < deadline); return true;
    }
};
struct CapShot {   // one capture
    CapStage stage; ComPtr<ID3D11Query> same; double last = -1e9; LONG interval = -1; std::atomic<bool> closed{false};   // last: when a picture was taken
    CapSlot* s = nullptr; wgc::GraphicsCaptureItem item{nullptr}; wgc::Direct3D11CaptureFramePool pool{nullptr}; wgc::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{}; DXGI_FORMAT fmt{}; ComPtr<ID3D11Texture2D> tex; ComPtr<IDXGIKeyedMutex> lock; int tw = 0, th = 0;
    // Without the lock: on Windows 10 closing waits for a frame that is just being handed over, and that one waits for the lock.
    // So what is to be closed is taken out with it first. A frame that comes after that finds no pool and leaves.
    void Halt(std::mutex& m) {
        wgc::Direct3D11CaptureFramePool p{nullptr}; wgc::GraphicsCaptureSession c{nullptr}; { std::lock_guard<std::mutex> l(m); std::swap(p, pool); std::swap(c, session); item = nullptr; }
        try { if (c) c.Close(); } catch (...) {} try { if (p) p.Close(); } catch (...) {}
    }
    void ClearSurface() {
        InterlockedIncrement(&s->gen); s->tex = 0; s->w = s->h = 0; InterlockedIncrement(&s->gen);
        lock.Reset(); tex.Reset(); tw = th = 0;
    }
    void Close(std::mutex& m) { Halt(m); { std::lock_guard<std::mutex> l(m); tex.Reset(); lock.Reset(); } stage.Close(); }
};
inline int CaptureMain(const std::wstring& args) {
    HANDLE hs[4] = {}; { const wchar_t* p = args.c_str() + 9; for (HANDLE& h : hs) { wchar_t* e = nullptr; h = (HANDLE)(UINT_PTR)wcstoull(p, &e, 16); p = e; } }
    const HANDLE wake = hs[1], done = hs[2], parent = hs[3]; CapShare* sh = hs[0] ? (CapShare*)MapViewOfFile(hs[0], FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CapShare)) : nullptr;
    if (!sh || !wake || !done || !parent || !SameProgram(parent) || WaitForSingleObject(parent, 0) != WAIT_TIMEOUT) return 2;   // not started by the program
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto fail = [&](HRESULT hr) { sh->err = hr; InterlockedExchange(&sh->ready, -1); SetEvent(done); return 3; };
    if (sh->sealed) { PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY sp{}; sp.MicrosoftSignedOnly = 1; if (!SetProcessMitigationPolicy(ProcessSignaturePolicy, &sp, sizeof sp)) return fail(HRESULT_FROM_WIN32(GetLastError())); }
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; wgd::Direct3D11::IDirect3DDevice wdev{nullptr};
    {   // on the adapter the program draws with: only there can it open the textures
        ComPtr<IDXGIFactory1> f; ComPtr<IDXGIAdapter1> a, use; HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&f)); if (FAILED(hr)) return fail(hr);
        for (UINT i = 0; !use && f->EnumAdapters1(i, &a) == S_OK; ++i) { DXGI_ADAPTER_DESC1 d{}; if (SUCCEEDED(a->GetDesc1(&d)) && d.AdapterLuid.LowPart == sh->adapter.LowPart && d.AdapterLuid.HighPart == sh->adapter.HighPart) use = a; }
        if (!use) return fail(DXGI_ERROR_NOT_FOUND); hr = D3D11CreateDevice(use.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx); if (FAILED(hr)) return fail(hr);
        ComPtr<ID3D11Multithread> mt; if (SUCCEEDED(ctx.As(&mt))) mt->SetMultithreadProtected(TRUE);
        try { ComPtr<IDXGIDevice> dx; dev.As(&dx); winrt::com_ptr<::IInspectable> insp; winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dx.Get(), insp.put())); wdev = insp.as<wgd::Direct3D11::IDirect3DDevice>(); } catch (winrt::hresult_error const& e) { return fail(e.code()); }
    }
    std::mutex m; std::shared_ptr<CapShot> shots[kCapSlots];   // m: the frames come in on threads of their own
    using winrt::Windows::Foundation::Metadata::ApiInformation;
    const bool stages = CapStage::Needed(), paced = !ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"MinUpdateInterval");   // paced: the shortest time between two pictures is kept here
    const HANDLE come = CreateEventW(nullptr, FALSE, FALSE, nullptr);   // paced: there is a frame
    CapSame same; if (stages && !same.Init(dev.Get())) Log(L"capture helper: pictures that have not changed are not left out");
    struct Got { std::shared_ptr<CapShot> k; wgc::Direct3D11CaptureFrame f{nullptr}; ComPtr<ID3D11Texture2D> src; int w = 0, h = 0; bool asked = false; };
    auto fetch = [&](CapShot& k, Got& g) {   // the newest frame there is
        wgc::Direct3D11CaptureFrame n{nullptr}; for (int i = 0; i < 4 && (n = k.pool.TryGetNextFrame()); ++i) { if (g.f) g.f.Close(); g.f = n; } if (!g.f) return false; k.last = NowMs();
        const auto cs = g.f.ContentSize(); winrt::check_hresult(g.f.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(IID_PPV_ARGS(&g.src)));
        D3D11_TEXTURE2D_DESC sd; g.src->GetDesc(&sd); g.w = std::min<int>(cs.Width, sd.Width); g.h = std::min<int>(cs.Height, sd.Height); return true;
    };
    // Into the texture the program reads, and a new one of those when the window has another size.
    auto publish = [&](CapShot& k, Got& g) {
        const int w = g.w, h = g.h; bool fresh = false; HANDLE share = nullptr; if (w < 1 || h < 1) return;
        if (!k.tex || k.tw != w || k.th != h) {
            CD3D11_TEXTURE2D_DESC td(k.fmt, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            ComPtr<ID3D11Texture2D> t; ComPtr<IDXGIResource> r; ComPtr<IDXGIKeyedMutex> l; winrt::check_hresult(dev->CreateTexture2D(&td, nullptr, &t)); winrt::check_hresult(t.As(&r)); winrt::check_hresult(t.As(&l)); winrt::check_hresult(r->GetSharedHandle(&share));
            k.tex = t; k.lock = l; k.tw = w; k.th = h; fresh = true;
        }
        const HRESULT hr = k.lock->AcquireSync(0, 0); if (hr == S_OK) {
            D3D11_BOX b{0, 0, 0, (UINT)w, (UINT)h, 1}; ctx->CopySubresourceRegion(k.tex.Get(), 0, 0, 0, 0, g.src.Get(), 0, &b); if (FAILED(k.lock->ReleaseSync(0))) { k.ClearSurface(); return; } ctx->Flush();
            if (fresh) { InterlockedIncrement(&k.s->gen); k.s->tex = (UINT64)(UINT_PTR)share; k.s->w = w; k.s->h = h; InterlockedIncrement(&k.s->gen); }
            InterlockedIncrement(&k.s->frames);
        } else if (fresh || hr == (HRESULT)WAIT_ABANDONED || FAILED(hr)) { k.ClearSurface(); }   // made again with the next frame
    };
    auto finish = [&](CapShot& k, Got& g) {
        const auto cs = g.f.ContentSize(); g.f.Close(); if ((cs.Width != k.size.Width || cs.Height != k.size.Height) && cs.Width > 0 && cs.Height > 0) { k.pool.Recreate(wdev, (wgd::DirectXPixelFormat)k.fmt, 2, cs); k.size = cs; }
    };
    auto frame = [&](CapShot& k) { try { Got g; if (fetch(k, g)) { publish(k, g); finish(k, g); } } catch (winrt::hresult_error const& e) { InterlockedExchange(&k.s->err, e.code()); } };
    auto open = [&](const std::shared_ptr<CapShot>& k) {   // throws
        CapSlot& s = *k->s;
        auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        const WindowId id{(HWND)(UINT_PTR)s.hwnd, s.pid, s.tid}; if (!id.Matches()) winrt::throw_hresult(E_HANDLE); HWND from = stages ? k->stage.own : id.h; if (stages) k->stage.Plain(true);
        HRESULT got = E_FAIL; const double t0 = NowMs(); do { got = interop->CreateForWindow(from, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(k->item)); if (FAILED(got) && stages) Sleep(5); } while (FAILED(got) && stages && NowMs() - t0 < 1000);   // a window made a moment ago may not be known yet: some 20 ms, and more on a busy computer
        if (stages) k->stage.Plain(false); winrt::check_hresult(got); if (!id.Matches()) winrt::throw_hresult(E_HANDLE);
        k->closed = false; k->item.Closed([wake, weak = std::weak_ptr<CapShot>(k)](auto&&, auto&&) { if (auto p = weak.lock()) { p->closed = true; SetEvent(wake); } });
        k->size = k->item.Size(); winrt::check_hresult(k->size.Width < 1 || k->size.Height < 1 ? E_INVALIDARG : S_OK);
        k->fmt = s.hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
        k->pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(wdev, (wgd::DirectXPixelFormat)k->fmt, 2, k->size);
        // Paced: only a call to the thread below. Were the frame taken here, the two could wait for each other, this one in Windows 10's lock of the pool.
        if (paced) k->pool.FrameArrived([come](auto&&, auto&&) { SetEvent(come); });
        else k->pool.FrameArrived([&, weak = std::weak_ptr<CapShot>(k)](auto&&, auto&&) { const auto p = weak.lock(); if (!p) return; std::lock_guard<std::mutex> l(m); if (p->pool) frame(*p); });
        k->session = k->pool.CreateCaptureSession(k->item);
        k->session.IsCursorCaptureEnabled(false);
        // The yellow frame would be drawn on the real window and so show up in the desktop picture.
        // If it cannot be turned off, do without the live picture.
        if (!stages) k->session.IsBorderRequired(false);
        k->interval = SharedRead(&s.interval); if (!paced) k->session.MinUpdateInterval(std::chrono::milliseconds(k->interval));
        k->session.StartCapture();
    };
    auto start = [&](CapSlot& s) -> std::shared_ptr<CapShot> {
        auto k = std::make_shared<CapShot>(); k->s = &s;
        try {
            if (!WindowId{(HWND)(UINT_PTR)s.hwnd, s.pid, s.tid}.Matches()) winrt::throw_hresult(E_HANDLE); if (stages) winrt::check_hresult(k->stage.Open((HWND)(UINT_PTR)s.hwnd)); open(k); return k;
        } catch (winrt::hresult_error const& e) { InterlockedExchange(&s.err, e.code()); k->Close(m); return nullptr; }
    };
    auto stop = [&](int i) { std::shared_ptr<CapShot> k; { std::lock_guard<std::mutex> l(m); k.swap(shots[i]); } if (k) k->Close(m); CapSlot& s = sh->slot[i]; InterlockedIncrement(&s.gen); s.tex = 0; s.w = s.h = 0; InterlockedIncrement(&s.gen); };
    InterlockedExchange(&sh->ready, 1); SetEvent(done);
    const HANDLE w[3] = {parent, wake, come}; const DWORD hn = paced ? 3 : 2;
    // Paced: every window whose time has come. All are asked about first and answered after that, so there is one wait for the graphics card and not one each.
    auto take = [&] {
        std::vector<Got> got; for (int i = 0; i < kCapSlots; ++i) if (const auto k = shots[i]) try {
            if (stages && k->stage.Resized()) { k->Halt(m); open(k); k->last = -1e9; }   // Windows 10 sends no more frames of a window like this one once it has another size
            if (!k->pool) continue; if (NowMs() - k->last < SharedRead(&k->s->interval)) continue; Got g; g.k = k; if (!fetch(*k, g)) continue;
            if (stages && k->tex && k->tw == g.w && k->th == g.h && k->lock->AcquireSync(0, 0) == S_OK) { g.asked = same.Ask(dev.Get(), ctx.Get(), g.src.Get(), k->tex.Get(), g.w, g.h, k->same); k->lock->ReleaseSync(0); } got.push_back(std::move(g));
        } catch (winrt::hresult_error const& e) { InterlockedExchange(&k->s->err, e.code()); if (!k->pool || !k->session) { k->Halt(m); k->stage.at = SIZE{}; } }   // tried again
        const double queryDeadline = NowMs() + 2; if (std::any_of(got.begin(), got.end(), [](const Got& g) { return g.asked; })) ctx->Flush();
        for (Got& g : got) try { if (!g.asked || CapSame::Differs(ctx.Get(), g.k->same.Get(), queryDeadline)) publish(*g.k, g); finish(*g.k, g); } catch (winrt::hresult_error const& e) { InterlockedExchange(&g.k->s->err, e.code()); }
    };
    for (;;) {
        // Windows of its own need their messages taken; and when paced, there may be a picture whose time has come.
        int most = 0; if (paced) for (int i = 0; i < kCapSlots; ++i) if (shots[i]) { const int interval = std::max<int>(1, SharedRead(&sh->slot[i].interval)); most = most ? std::min(most, interval) : interval; }
        const DWORD r = MsgWaitForMultipleObjects(hn, w, FALSE, most ? std::clamp(most / 2, 5, 50) : INFINITE, stages ? QS_ALLINPUT : 0);
        if (r == WAIT_OBJECT_0 || r == WAIT_FAILED) break; for (MSG q; stages && PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE); ) DispatchMessageW(&q);
        if (paced) take();
        if (r != WAIT_OBJECT_0 + 1) continue;
        for (int i = 0; i < kCapSlots; ++i) {
            CapSlot& s = sh->slot[i]; const LONG st = SharedRead(&s.state);
            if (st == SLOT_ASKED) {
                auto k = start(s); { std::lock_guard<std::mutex> l(m); shots[i] = k; }
                if (InterlockedCompareExchange(&s.state, k ? SLOT_ON : SLOT_FAILED, SLOT_ASKED) != SLOT_ASKED) { stop(i); InterlockedExchange(&s.state, SLOT_FREE); }   // the program has stopped waiting for it
                SetEvent(done); if (paced) take();   // those that are running do not wait for the others to start
            } else if (st == SLOT_STOP) { stop(i); InterlockedExchange(&s.state, SLOT_FREE); }
            else if (st == SLOT_ON && shots[i]) {
                auto k = shots[i];
                if (k->closed || !WindowId{(HWND)(UINT_PTR)s.hwnd, s.pid, s.tid}.Matches()) {
                    stop(i);
                    InterlockedExchange(&s.err, E_HANDLE);
                    if (InterlockedCompareExchange(&s.state, SLOT_FAILED, SLOT_ON) == SLOT_STOP) InterlockedCompareExchange(&s.state, SLOT_FREE, SLOT_STOP);
                } else if (!paced) {
                    const LONG interval = SharedRead(&s.interval);
                    if (interval != k->interval && k->session) {
                        try { k->session.MinUpdateInterval(std::chrono::milliseconds(interval)); }
                        catch (winrt::hresult_error const& e) { Log(L"capture interval update failed 0x%08X", (unsigned)e.code()); }
                        k->interval = interval;
                    }
                }
            }
        }
        SetEvent(done);
    }
    TerminateProcess(GetCurrentProcess(), 0); return 0;   // the program is gone
}
