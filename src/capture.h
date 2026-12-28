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
struct CapSlot {
    volatile LONG state; LONG hdr, interval, err; UINT64 hwnd, tex; volatile LONG gen; LONG w, h; volatile LONG frames;
    LONG half;   // number of halvings for a window, zero for a monitor
    HMONITOR monitor; volatile LONG paused; double at;   // at: monitor frame time, protected by the texture's keyed mutex
};
struct CapShare { volatile LONG ready; LONG err, sealed, pad; LUID adapter; CapSlot slot[kCapSlots]; };   // ready: 1 the helper has its device, -1 it could not make one
inline bool g_capSealed = false;   // this process loads signed files only (shell.h), and so shall the helper

// ---- the helper, as the program sees it
struct CapHost {
    HANDLE proc = nullptr, map = nullptr, wake = nullptr, done = nullptr; CapShare* sh = nullptr; std::atomic<bool> used{false};
    static std::shared_ptr<CapHost> Launch(LUID adapter) {
        auto h = std::make_shared<CapHost>(); SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; HANDLE self = nullptr;
        h->map = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(CapShare), nullptr); h->wake = CreateEventW(&sa, FALSE, FALSE, nullptr); h->done = CreateEventW(&sa, FALSE, FALSE, nullptr);
        if (h->map) h->sh = (CapShare*)MapViewOfFile(h->map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CapShare));
        if (!h->sh || !h->wake || !h->done || !DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE, TRUE, 0)) { Log(L"capture helper: nothing to talk through (%lu)", GetLastError()); return nullptr; }
        h->sh->adapter = adapter; h->sh->sealed = g_capSealed;
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); wchar_t line[MAX_PATH + 96];
        swprintf_s(line, L"\"%ls\" --capture %llx %llx %llx %llx", exe, (UINT64)(UINT_PTR)h->map, (UINT64)(UINT_PTR)h->wake, (UINT64)(UINT_PTR)h->done, (UINT64)(UINT_PTR)self);
        // These four handles and no others: it is to see this process end (self), not to reach into it.
        HANDLE give[4] = {h->map, h->wake, h->done, self}; SIZE_T n = 0; InitializeProcThreadAttributeList(nullptr, 1, 0, &n); std::vector<BYTE> buf(n); const auto al = (LPPROC_THREAD_ATTRIBUTE_LIST)buf.data();
        STARTUPINFOEXW si{}; si.StartupInfo.cb = sizeof si; PROCESS_INFORMATION pi{}; BOOL ok = FALSE; DWORD e = 0;
        if (InitializeProcThreadAttributeList(al, 1, 0, &n)) { if (UpdateProcThreadAttribute(al, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof give, nullptr, nullptr)) { si.lpAttributeList = al; ok = CreateProcessW(exe, line, nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi); } e = GetLastError(); DeleteProcThreadAttributeList(al); } else e = GetLastError();
        CloseHandle(self); if (!ok) { Log(L"capture helper did not start (%lu): no live pictures of windows", e); return nullptr; }
        CloseHandle(pi.hThread); h->proc = pi.hProcess; return h;
    }
    bool Gone() const { return !proc || WaitForSingleObject(proc, 0) != WAIT_TIMEOUT; }
    bool Ready(double ms) {   // it has its device: at most this long
        for (const double t0 = NowMs(); !sh->ready; ) { if (Gone() || NowMs() - t0 > ms) return false; WaitForSingleObject(done, 5); } return sh->ready == 1;
    }
    void End(DWORD wait = 0) { if (proc) { TerminateProcess(proc, 0); if (wait) WaitForSingleObject(proc, wait); } }   // and with it everything its captures held
    ~CapHost() { End(); if (proc) CloseHandle(proc); if (sh) UnmapViewOfFile(sh); for (HANDLE h : {map, wake, done}) if (h) CloseHandle(h); }
};
// The one in use. The worker thread starts and ends them; kept here for the end of the program.
inline std::mutex g_capM; inline std::shared_ptr<CapHost> g_capHost;
inline void EndCaptureHelper() { std::lock_guard<std::mutex> l(g_capM); if (g_capHost) g_capHost->End(2000); g_capHost = nullptr; }   // gone before the program is: its file can be replaced then

// ---- live picture of one window, in the program
struct WinCap {
    HWND hwnd = nullptr; std::shared_ptr<CapHost> host; int slot = -1; LONG gen = 0, seen = 0; bool f16 = false, told = false;
    ComPtr<ID3D11Texture2D> from, tex; ComPtr<IDXGIKeyedMutex> lock; ComPtr<ID3D11ShaderResourceView> srv; int fw = 0, fh = 0, tw = 0, th = 0; int frames = 0;   // from: the helper's texture. tex: a copy with smaller versions of itself, to draw from

    // Worker thread. Waits for the helper's answer, which takes as long as starting the capture did here.
    bool Start(const std::shared_ptr<CapHost>& to, HWND h, bool hdr, int minIntervalMs, int half = 0, HMONITOR monitor = nullptr) {
        if (!to || !to->Ready(3000)) return false; hwnd = h; f16 = hdr; int at = -1;
        for (int i = 0; i < kCapSlots && at < 0; ++i) if (to->sh->slot[i].state == SLOT_FREE) at = i;
        if (at < 0) return false; CapSlot& s = to->sh->slot[at];
        s.monitor = monitor; s.paused = monitor != nullptr;
        s.hwnd = (UINT64)(UINT_PTR)h; s.hdr = hdr; s.interval = minIntervalMs; s.err = 0; s.half = half; gen = s.gen; seen = s.frames; s.state = SLOT_ASKED; SetEvent(to->wake);
        for (const double t0 = NowMs(); s.state == SLOT_ASKED; ) { if (to->Gone() || NowMs() - t0 > 1500) break; WaitForSingleObject(to->done, 5); }
        if (InterlockedCompareExchange(&s.state, SLOT_STOP, SLOT_ASKED) == SLOT_ASKED) { SetEvent(to->wake); Log(L"window capture: no answer from the helper"); return false; }   // it clears up when it gets there
        if (s.state != SLOT_ON) { Log(L"window capture failed 0x%08X", (unsigned)s.err); s.state = SLOT_FREE; return false; }
        host = to; slot = at; to->used = true; return true;
    }
    int Half() const { return slot >= 0 ? (int)host->sh->slot[slot].half : 0; }
    void Pause() const { host->sh->slot[slot].paused = 1; }
    bool MonitorActive(HANDLE wake, DWORD timeout) const {
        CapSlot& s = host->sh->slot[slot];
        if (s.err || host->Gone()) return false;
        if (s.paused) { s.paused = 0; SetEvent(host->wake); }
        if (timeout && s.frames == seen) { HANDLE wait[] = {wake, host->done}; WaitForMultipleObjects(2, wait, FALSE, timeout); }
        return true;
    }
    // Render thread. True when there is a new picture.
    bool Update(ID3D11Device* d, ID3D11DeviceContext* c, double after = 0) {
        if (slot < 0) return false; CapSlot& s = host->sh->slot[slot];
        if (const LONG g = s.gen; g != gen && !(g & 1)) {
            const HANDLE t = (HANDLE)(UINT_PTR)s.tex; const int w = s.w, h = s.h; if (s.gen != g) return false;   // being written: the next time
            gen = g; from.Reset(); lock.Reset(); ComPtr<ID3D11Texture2D> x; HRESULT hr = t && w > 0 && h > 0 ? d->OpenSharedResource(t, IID_PPV_ARGS(&x)) : E_HANDLE; if (SUCCEEDED(hr)) hr = x.As(&lock);
            if (SUCCEEDED(hr)) { from = x; fw = w; fh = h; } else if (!told) { told = true; Log(L"window picture: the helper's texture cannot be opened 0x%08X", (unsigned)hr); }
        }
        const LONG f = s.frames; if (!from || f == seen) return false;
        if (!tex || tw != fw || th != fh) {
            if (s.monitor) return false;   // the view closes on a display change
            tex.Reset(); srv.Reset(); tw = th = 0;
            CD3D11_TEXTURE2D_DESC td(f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_TYPELESS, fw, fh, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1);
            if (FAILED(d->CreateTexture2D(&td, nullptr, &tex)) || FAILED(d->CreateShaderResourceView(tex.Get(), &vd, &srv))) { tex.Reset(); srv.Reset(); return false; } tw = fw; th = fh;
        }
        // Not while the helper is writing it: then the next time. (Abandoned: the helper ended while it had it.)
        if (const HRESULT hr = lock->AcquireSync(0, 0); hr != S_OK && hr != (HRESULT)WAIT_ABANDONED) return false;
        if (after && s.at < after) { lock->ReleaseSync(0); seen = f; return false; }
        D3D11_BOX b{0, 0, 0, (UINT)fw, (UINT)fh, 1}; c->CopySubresourceRegion(tex.Get(), 0, 0, 0, 0, from.Get(), 0, &b); lock->ReleaseSync(0); c->GenerateMips(srv.Get()); seen = f; ++frames; return true;
    }
    void Stop() {
        if (slot >= 0 && host && InterlockedCompareExchange(&host->sh->slot[slot].state, SLOT_STOP, SLOT_ON) == SLOT_ON) SetEvent(host->wake);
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
        SetWindowPos(own, HWND_BOTTOM, 0, 0, z.cx, z.cy, SWP_NOACTIVATE); at = z; DWM_THUMBNAIL_PROPERTIES p{}; p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY; p.rcDestination = {0, 0, z.cx, z.cy}; p.opacity = 255; p.fVisible = TRUE;
        return SUCCEEDED(DwmUpdateThumbnailProperties(th, &p));
    }
    bool Resized() { const double now = NowMs(); if (now - looked < 100) return false; looked = now; const SIZE was = at; return Fit() && (was.cx != at.cx || was.cy != at.cy); }
    // Only an ordinary window can be made an item to capture. It is one for that moment; cloaked, so the taskbar and Alt+Tab do not notice.
    void Plain(bool yes) { SetWindowLongPtrW(own, GWL_EXSTYLE, yes ? kEx & ~(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE) : kEx); }
    void Close() { if (th) DwmUnregisterThumbnail(th); if (own) DestroyWindow(own); th = nullptr; own = nullptr; at = {}; }   // on the thread that opened it
};
struct CapSame {   // Windows 10 checks all pixels. On a monitor, sample the change in coverage to choose the cheaper copy.
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps; ComPtr<ID3D11Texture2D> t; ComPtr<ID3D11RenderTargetView> rt; UINT tw = 0, th = 0;
    ComPtr<ID3D11ComputeShader> delta; ComPtr<ID3D11Predicate> large;
    bool Init(ID3D11Device* d, bool monitor = false) {
        static const char code[] = "Texture2D<float4> a : register(t0); Texture2D<float4> b : register(t1);"
            "float4 V(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }"
            "float4 P(float4 p : SV_Position) : SV_Target { int2 o = int2(p.xy) * 8; float d = 0; for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { int3 k = int3(o + int2(x, y), 0); d += dot(abs(a.Load(k) - b.Load(k)), 1); } if (d == 0) discard; return 1; }"
            R"(
float4 Large(float4 p : SV_Position) : SV_Target {
    uint w, h; b.GetDimensions(w, h); uint n = 0;
    // 73 permutes the 120 rows, giving one sample in each row and column.
    [loop] for (uint i = 0; i < 120; ++i) {
        uint2 k = uint2((2 * i + 1) * w / 240, (2 * (i * 73 % 120) + 1) * h / 240);
        n += any(a[k] != b[k]);
    }
    if (n < 72) discard;   // choose a full copy at 60% coverage
    return 1;
}
// The sample only selects the copy path. Check every pixel, even if the sample missed the change.
RWTexture2D<float4> image : register(u0);
[numthreads(16,16,1)] void update(uint3 p : SV_DispatchThreadID) {
    float4 next = a[p.xy];
    if (any(next != image[p.xy])) image[p.xy] = next;
})";
        auto compile = [&](const char* entry, const char* model, ID3DBlob** out, UINT flags = 0) {
            return SUCCEEDED(D3DCompile(code, sizeof code - 1, nullptr, nullptr, nullptr, entry, model, flags, 0, out, nullptr));
        };
        if (monitor) {
            D3D11_FEATURE_DATA_FORMAT_SUPPORT2 support{DXGI_FORMAT_R16G16B16A16_FLOAT};
            CD3D11_QUERY_DESC pred(D3D11_QUERY_OCCLUSION_PREDICATE); ComPtr<ID3DBlob> cs;
            if (FAILED(d->CheckFeatureSupport(D3D11_FEATURE_FORMAT_SUPPORT2, &support, sizeof support)) || !(support.OutFormatSupport2 & D3D11_FORMAT_SUPPORT2_UAV_TYPED_LOAD)
                || FAILED(d->CreatePredicate(&pred, &large)) || !compile("update", "cs_5_0", &cs, D3DCOMPILE_OPTIMIZATION_LEVEL3)
                || FAILED(d->CreateComputeShader(cs->GetBufferPointer(), cs->GetBufferSize(), nullptr, &delta))) return false;
        }
        ComPtr<ID3DBlob> v, p; return compile("V", "vs_4_0", &v) && compile(monitor ? "Large" : "P", "ps_4_0", &p) &&
            SUCCEEDED(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs)) && SUCCEEDED(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
    }
    bool Ask(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* a, ID3D11Texture2D* b, int w, int h, ComPtr<ID3D11Query>& q, ID3D11ShaderResourceView** source = nullptr) {   // false: it cannot be told
        const UINT cw = (w + 7) / 8, ch = (h + 7) / 8; if (!ps) return false; CD3D11_QUERY_DESC qd(D3D11_QUERY_OCCLUSION); if (!q && FAILED(d->CreateQuery(&qd, &q))) return false;
        if (cw > tw || ch > th) { tw = std::max(tw, cw); th = std::max(th, ch); t.Reset(); rt.Reset(); CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_R8_UNORM, tw, th, 1, 1, D3D11_BIND_RENDER_TARGET); if (FAILED(d->CreateTexture2D(&td, nullptr, &t)) || FAILED(d->CreateRenderTargetView(t.Get(), nullptr, &rt))) { tw = th = 0; return false; } }
        ComPtr<ID3D11ShaderResourceView> s[2]; if (FAILED(d->CreateShaderResourceView(a, nullptr, &s[0])) || FAILED(d->CreateShaderResourceView(b, nullptr, &s[1]))) return false;
        ID3D11RenderTargetView* r = rt.Get(); ID3D11ShaderResourceView *sv[2] = {s[0].Get(), s[1].Get()}, *none[2] = {}; CD3D11_VIEWPORT vp(0.f, 0.f, (float)cw, (float)ch);
        c->OMSetRenderTargets(1, &r, nullptr); c->RSSetViewports(1, &vp); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs.Get(), nullptr, 0); c->PSSetShader(ps.Get(), nullptr, 0); c->PSSetShaderResources(0, 2, sv);
        if (source) *source = s[0].Detach();   // also used by the compute shader
        c->Begin(q.Get()); c->Draw(3, 0); c->End(q.Get()); c->PSSetShaderResources(0, 2, none); return true;
    }
    static bool Differs(ID3D11DeviceContext* c, ID3D11Query* q) {   // waits for the answer; without one: yes
        UINT64 n = 0; for (const double t0 = NowMs(); NowMs() - t0 < 60; Sleep(NowMs() - t0 < 2 ? 0 : 1)) if (const HRESULT hr = c->GetData(q, &n, sizeof n, 0); hr != S_FALSE) return FAILED(hr) || n > 0; return true;
    }
};
// A card shows its window much smaller than it is, so the program is handed a smaller picture and keeps no large one. (The frames Windows
// sends stay as large as the window: a smaller pool cuts them off.) One halving after the other, each pixel the mean of four and in linear
// light, as the smaller versions of a texture are made: that way no thin line and no stroke of a letter is left out.
struct CapHalf {
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps[2]; ComPtr<ID3D11Texture2D> mid[2][2]; bool ok = false;   // ps, mid: [1] for HDR. mid: between two halvings, for all windows
    bool Init(ID3D11Device* d) {
        static const char code[] = "Texture2D<float4> t : register(t0);"
            "float4 V(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }"
            "float3 L(float3 c) { return c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4); } float3 G(float3 c) { return c <= .0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - .055; }"
            "float4 M(float4 p, bool g) { float4 s = 0; for (int i = 0; i < 4; ++i) { float4 c = t.Load(int3(int2(p.xy) * 2 + int2(i & 1, i >> 1), 0)); if (g) c.rgb = L(saturate(c.rgb)); s += c * .25; } if (g) s.rgb = G(s.rgb); return s; }"
            "float4 P(float4 p : SV_Position) : SV_Target { return M(p, true); } float4 H(float4 p : SV_Position) : SV_Target { return M(p, false); }";
        auto comp = [&](const char* e, const char* m) { ComPtr<ID3DBlob> b; D3DCompile(code, sizeof code - 1, nullptr, nullptr, nullptr, e, m, 0, 0, &b, nullptr); return b; }; const auto v = comp("V", "vs_4_0"), p = comp("P", "ps_4_0"), h = comp("H", "ps_4_0");
        return ok = v && p && h && SUCCEEDED(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs)) && SUCCEEDED(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps[0])) && SUCCEEDED(d->CreatePixelShader(h->GetBufferPointer(), h->GetBufferSize(), nullptr, &ps[1]));
    }
    static bool Need(ID3D11Device* d, ComPtr<ID3D11Texture2D>& t, DXGI_FORMAT f, UINT w, UINT h, bool exact) {
        if (t) { D3D11_TEXTURE2D_DESC o; t->GetDesc(&o); if (exact ? o.Width == w && o.Height == h && o.Format == f : o.Width >= w && o.Height >= h) return true; if (!exact) { w = std::max(w, o.Width); h = std::max(h, o.Height); } }
        t.Reset(); CD3D11_TEXTURE2D_DESC td(f, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); return SUCCEEDED(d->CreateTexture2D(&td, nullptr, &t));
    }
    // src, w and h become those of the small picture, which is in out. False: they are as they were.
    bool Make(ID3D11Device* d, ID3D11DeviceContext* c, DXGI_FORMAT f, int half, ComPtr<ID3D11Texture2D>& src, int& w, int& h, ComPtr<ID3D11Texture2D>& out) {
        if (!ok || half < 1 || (w >> half) < 1 || (h >> half) < 1) return false; const int k = f == DXGI_FORMAT_R16G16B16A16_FLOAT ? 1 : 0; ComPtr<ID3D11Texture2D> from = src;
        for (int i = 1; i <= half; ++i) {
            const int nw = w >> i, nh = h >> i; auto& to = i == half ? out : mid[k][i - 1]; if (!Need(d, to, f, nw, nh, i == half)) return false; ComPtr<ID3D11ShaderResourceView> sv; ComPtr<ID3D11RenderTargetView> rt; if (FAILED(d->CreateShaderResourceView(from.Get(), nullptr, &sv)) || FAILED(d->CreateRenderTargetView(to.Get(), nullptr, &rt))) return false;
            ID3D11ShaderResourceView *s = sv.Get(), *none = nullptr; ID3D11RenderTargetView *r = rt.Get(), *off = nullptr; CD3D11_VIEWPORT vp(0.f, 0.f, (float)nw, (float)nh);
            c->OMSetRenderTargets(1, &r, nullptr); c->RSSetViewports(1, &vp); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs.Get(), nullptr, 0); c->PSSetShader(ps[k].Get(), nullptr, 0); c->PSSetShaderResources(0, 1, &s); c->Draw(3, 0); c->PSSetShaderResources(0, 1, &none); c->OMSetRenderTargets(1, &off, nullptr); from = to;
        }
        src = out; w >>= half; h >>= half; return true;
    }
};
struct CapShot {   // one capture
    wgc::Direct3D11CaptureFrame held{nullptr};   // keep the only monitor buffer checked out during a slide
    void ReleaseHeld() { if (held) { held.Close(); held = nullptr; } }
    CapStage stage; ComPtr<ID3D11Query> same; double last = -1e9;   // last: when a picture was taken
    ComPtr<ID3D11UnorderedAccessView> pixels;   // differential writes to an FP16 monitor texture
    CapSlot* s = nullptr; wgc::GraphicsCaptureItem item{nullptr}; wgc::Direct3D11CaptureFramePool pool{nullptr}; wgc::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{}; DXGI_FORMAT fmt{}; ComPtr<ID3D11Texture2D> tex, low; ComPtr<IDXGIKeyedMutex> lock; int tw = 0, th = 0;   // tex: what the program reads. low: the halved picture, before it goes there
    // Without the lock: on Windows 10 closing waits for a frame that is just being handed over, and that one waits for the lock.
    // So what is to be closed is taken out with it first. A frame that comes after that finds no pool and leaves.
    void Halt(std::mutex& m) {
        wgc::Direct3D11CaptureFramePool p{nullptr}; wgc::GraphicsCaptureSession c{nullptr}; { std::lock_guard<std::mutex> l(m); std::swap(p, pool); std::swap(c, session); item = nullptr; }
        try { ReleaseHeld(); } catch (...) {} try { if (c) c.Close(); } catch (...) {} try { if (p) p.Close(); } catch (...) {}
    }
    void Close(std::mutex& m) { Halt(m); { std::lock_guard<std::mutex> l(m); tex.Reset(); low.Reset(); lock.Reset(); } stage.Close(); }
};
inline int CaptureMain(const std::wstring& args) {
    HANDLE hs[4] = {}; { const wchar_t* p = args.c_str() + 9; for (HANDLE& h : hs) { wchar_t* e = nullptr; h = (HANDLE)(UINT_PTR)wcstoull(p, &e, 16); p = e; } }
    const HANDLE wake = hs[1], done = hs[2], parent = hs[3]; CapShare* sh = hs[0] ? (CapShare*)MapViewOfFile(hs[0], FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CapShare)) : nullptr;
    if (!sh || !wake || !done || !parent || WaitForSingleObject(parent, 0) != WAIT_TIMEOUT) return 2;   // not started by the program
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    FullSpeed();   // it has no window, and is not to be slowed down for that
    if (sh->sealed) { PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY sp{}; sp.MicrosoftSignedOnly = 1; SetProcessMitigationPolicy(ProcessSignaturePolicy, &sp, sizeof sp); }
    auto fail = [&](HRESULT hr) { sh->err = hr; sh->ready = -1; SetEvent(done); return 3; };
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
    CapHalf halves; if (!halves.Init(dev.Get())) Log(L"capture helper: the pictures are handed over as large as the windows");
    struct Got { std::shared_ptr<CapShot> k; wgc::Direct3D11CaptureFrame f{nullptr}; ComPtr<ID3D11Texture2D> src; int w = 0, h = 0; bool asked = false; };
    auto fetch = [&](CapShot& k, Got& g) {   // the newest frame there is
        if (k.s->paused) { if (!k.held) k.held = k.pool.TryGetNextFrame(); return false; }
        wgc::Direct3D11CaptureFrame n{nullptr}; while ((n = k.pool.TryGetNextFrame())) { if (g.f) g.f.Close(); g.f = n; } if (!g.f) return false; k.last = NowMs();
        const auto cs = g.f.ContentSize(); winrt::check_hresult(g.f.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(IID_PPV_ARGS(&g.src)));
        D3D11_TEXTURE2D_DESC sd; g.src->GetDesc(&sd); g.w = std::min<int>(cs.Width, sd.Width); g.h = std::min<int>(cs.Height, sd.Height); halves.Make(dev.Get(), ctx.Get(), k.fmt, k.s->half, g.src, g.w, g.h, k.low); return true;
    };
    // Into the texture the program reads, and a new one of those when the window has another size.
    auto publish = [&](CapShot& k, Got& g) {
        const int w = g.w, h = g.h; bool fresh = false; HANDLE share = nullptr; if (w < 1 || h < 1) return;
        if (!k.tex || k.tw != w || k.th != h) {
            CD3D11_TEXTURE2D_DESC td(k.fmt, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            if (k.s->monitor && k.s->hdr && same.delta) td.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
            ComPtr<ID3D11Texture2D> t; ComPtr<IDXGIResource> r; ComPtr<IDXGIKeyedMutex> l; winrt::check_hresult(dev->CreateTexture2D(&td, nullptr, &t)); winrt::check_hresult(t.As(&r)); winrt::check_hresult(t.As(&l)); winrt::check_hresult(r->GetSharedHandle(&share));
            if (td.BindFlags & D3D11_BIND_UNORDERED_ACCESS) { k.same = same.large; dev->CreateUnorderedAccessView(t.Get(), nullptr, &k.pixels); }
            k.tex = t; k.lock = l; k.tw = w; k.th = h; fresh = true;
        }
        D3D11_BOX b{0, 0, 0, (UINT)w, (UINT)h, 1};
        const double at = k.s->monitor ? g.f.SystemRelativeTime().count() / 10000. : 0;
        if (const HRESULT hr = k.lock->AcquireSync(0, 250); hr == S_OK || hr == (HRESULT)WAIT_ABANDONED) {
            ComPtr<ID3D11ShaderResourceView> source;
            if (!fresh && k.pixels) same.Ask(dev.Get(), ctx.Get(), g.src.Get(), k.tex.Get(), 1, 1, k.same, &source);
            if (source) ctx->SetPredication(same.large.Get(), FALSE);   // skip the copy when few samples changed
            ctx->CopySubresourceRegion(k.tex.Get(), 0, 0, 0, 0, g.src.Get(), 0, &b);
            if (source) {
                ctx->SetPredication(same.large.Get(), TRUE);
                ctx->CSSetShader(same.delta.Get(), nullptr, 0); ctx->CSSetShaderResources(0, 1, source.GetAddressOf()); ctx->CSSetUnorderedAccessViews(0, 1, k.pixels.GetAddressOf(), nullptr);
                ctx->Dispatch((w + 15) / 16, (h + 15) / 16, 1);
                ID3D11ShaderResourceView* input = nullptr; ID3D11UnorderedAccessView* output = nullptr;
                ctx->CSSetShaderResources(0, 1, &input); ctx->CSSetUnorderedAccessViews(0, 1, &output, nullptr);
                ctx->SetPredication(nullptr, FALSE);
            }
            k.s->at = at; k.lock->ReleaseSync(0); ctx->Flush();
            if (fresh) { InterlockedIncrement(&k.s->gen); k.s->tex = (UINT64)(UINT_PTR)share; k.s->w = w; k.s->h = h; InterlockedIncrement(&k.s->gen); }
            InterlockedIncrement(&k.s->frames); if (k.s->monitor) SetEvent(done);
        } else if (fresh) { k.tex.Reset(); k.lock.Reset(); k.tw = k.th = 0; }   // made again with the next frame
    };
    auto finish = [&](CapShot& k, Got& g) {
        const auto cs = g.f.ContentSize(); g.f.Close(); if ((cs.Width != k.size.Width || cs.Height != k.size.Height) && cs.Width > 0 && cs.Height > 0) { k.size = cs; k.pool.Recreate(wdev, (wgd::DirectXPixelFormat)k.fmt, k.s->monitor ? 1 : 2, k.size); }
    };
    auto frame = [&](CapShot& k) { try { Got g; if (fetch(k, g)) { publish(k, g); finish(k, g); } } catch (winrt::hresult_error const& e) { k.s->err = e.code(); } };
    auto open = [&](const std::shared_ptr<CapShot>& k) {   // throws
        CapSlot& s = *k->s;
        auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        HWND from = stages ? k->stage.own : (HWND)(UINT_PTR)s.hwnd; if (stages) k->stage.Plain(true);
        HRESULT got = E_FAIL; const double t0 = NowMs();
        if (s.monitor) got = interop->CreateForMonitor(s.monitor, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(k->item));
        else do { if (got != E_FAIL) Sleep(3); got = interop->CreateForWindow(from, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(k->item)); } while (FAILED(got) && stages && NowMs() - t0 < 1000);   // a window made a moment ago may not be known yet: some 20 ms, and more on a busy computer
        if (stages) k->stage.Plain(false); winrt::check_hresult(got);
        k->size = k->item.Size(); winrt::check_hresult(k->size.Width < 1 || k->size.Height < 1 ? E_INVALIDARG : S_OK);
        k->fmt = s.hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
        k->pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(wdev, (wgd::DirectXPixelFormat)k->fmt, s.monitor ? 1 : 2, k->size);
        // Paced: only a call to the thread below. Were the frame taken here, the two could wait for each other, this one in Windows 10's lock of the pool.
        if (paced) k->pool.FrameArrived([come](auto&&, auto&&) { SetEvent(come); });
        else k->pool.FrameArrived([&, weak = std::weak_ptr<CapShot>(k)](auto&&, auto&&) { const auto p = weak.lock(); if (!p) return; std::lock_guard<std::mutex> l(m); if (p->pool) frame(*p); });
        k->session = k->pool.CreateCaptureSession(k->item);
        k->session.IsCursorCaptureEnabled(false);
        // The yellow frame would be drawn on the real window and so show up in the desktop picture.
        // If it cannot be turned off, do without the live picture.
        if (!stages) k->session.IsBorderRequired(false);
        if (!paced) k->session.MinUpdateInterval(std::chrono::milliseconds(s.interval));
        k->session.StartCapture();
    };
    auto start = [&](CapSlot& s) -> std::shared_ptr<CapShot> {
        auto k = std::make_shared<CapShot>(); k->s = &s;
        try {
            if (stages) winrt::check_hresult(k->stage.Open((HWND)(UINT_PTR)s.hwnd));
            if (!s.monitor) open(k);
            else if (s.hdr && !same.delta) same.Init(dev.Get(), true);   // compile only when a monitor is requested
            return k;
        } catch (winrt::hresult_error const& e) { s.err = e.code(); k->Close(m); return nullptr; }
    };
    auto stop = [&](int i) { std::shared_ptr<CapShot> k; { std::lock_guard<std::mutex> l(m); k.swap(shots[i]); } if (k) k->Close(m); CapSlot& s = sh->slot[i]; InterlockedIncrement(&s.gen); s.tex = 0; s.w = s.h = 0; InterlockedIncrement(&s.gen); };
    sh->ready = 1; SetEvent(done);
    const HANDLE w[3] = {parent, wake, come}; const DWORD hn = paced ? 3 : 2;
    // Paced: every window whose time has come. All are asked about first and answered after that, so there is one wait for the graphics card and not one each.
    auto take = [&] {
        std::vector<Got> got; for (int i = 0; i < kCapSlots; ++i) if (const auto k = shots[i]) try {
            if (stages && k->stage.Resized()) { k->Halt(m); open(k); k->last = -1e9; }   // Windows 10 sends no more frames of a window like this one once it has another size
            if (!k->pool) continue; if (NowMs() - k->last < k->s->interval) continue; Got g; g.k = k; if (!fetch(*k, g)) continue;
            if (stages && k->tex && k->tw == g.w && k->th == g.h && k->lock->AcquireSync(0, 250) == S_OK) { g.asked = same.Ask(dev.Get(), ctx.Get(), g.src.Get(), k->tex.Get(), g.w, g.h, k->same); k->lock->ReleaseSync(0); } got.push_back(std::move(g));
        } catch (winrt::hresult_error const& e) { k->s->err = e.code(); if (!k->pool || !k->session) { k->Halt(m); k->stage.at = SIZE{}; } }   // tried again
        for (Got& g : got) try { if (!g.asked || CapSame::Differs(ctx.Get(), g.k->same.Get())) publish(*g.k, g); finish(*g.k, g); } catch (winrt::hresult_error const& e) { g.k->s->err = e.code(); }
    };
    for (;;) {
        // Windows of its own need their messages taken; and when paced, there may be a picture whose time has come.
        int most = 0; if (paced) for (int i = 0; i < kCapSlots; ++i) if (shots[i]) most = most ? std::min<int>(most, sh->slot[i].interval) : std::max<int>(1, sh->slot[i].interval);
        const DWORD r = MsgWaitForMultipleObjects(hn, w, FALSE, most ? std::clamp(most / 2, 5, 50) : INFINITE, stages ? QS_ALLINPUT : 0);
        if (r == WAIT_OBJECT_0 || r == WAIT_FAILED) break; for (MSG q; stages && PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE); ) DispatchMessageW(&q);
        if (paced) take();
        if (r != WAIT_OBJECT_0 + 1) continue;
        for (int i = 0; i < kCapSlots; ++i) {
            CapSlot& s = sh->slot[i]; const LONG st = s.state;
            if (st == SLOT_ASKED) {
                auto k = start(s); { std::lock_guard<std::mutex> l(m); shots[i] = k; }
                if (InterlockedCompareExchange(&s.state, k ? SLOT_ON : SLOT_FAILED, SLOT_ASKED) != SLOT_ASKED) { stop(i); s.state = SLOT_FREE; }   // the program has stopped waiting for it
                SetEvent(done); if (paced) take();   // those that are running do not wait for the others to start
            } else if (st == SLOT_STOP) { stop(i); s.state = SLOT_FREE; }
            else if (st == SLOT_ON && s.monitor && !s.paused && !s.err) try {
                auto& k = shots[i];
                if (!k->pool) open(k);
                else { std::lock_guard<std::mutex> l(m); k->ReleaseHeld(); }
            } catch (winrt::hresult_error const& e) { s.err = e.code(); }
        }
        SetEvent(done);
    }
    TerminateProcess(GetCurrentProcess(), 0); return 0;   // the program is gone
}
