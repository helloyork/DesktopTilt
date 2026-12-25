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
#pragma once
static const int kCapSlots = 256;
enum : LONG { SLOT_FREE, SLOT_ASKED, SLOT_ON, SLOT_FAILED, SLOT_STOP };
// gen: odd while the helper writes tex, w and h, and another number for every new texture (the window changed its size).
// frames: counts the frames copied into the texture.
struct CapSlot { volatile LONG state; LONG hdr, interval, err; UINT64 hwnd, tex; volatile LONG gen; LONG w, h; volatile LONG frames; };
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
    bool Start(const std::shared_ptr<CapHost>& to, HWND h, bool hdr, int minIntervalMs) {
        if (!to || !to->Ready(3000)) return false; hwnd = h; f16 = hdr; int at = -1;
        for (int i = 0; i < kCapSlots && at < 0; ++i) if (to->sh->slot[i].state == SLOT_FREE) at = i;
        if (at < 0) return false; CapSlot& s = to->sh->slot[at];
        s.hwnd = (UINT64)(UINT_PTR)h; s.hdr = hdr; s.interval = minIntervalMs; s.err = 0; gen = s.gen; seen = s.frames; s.state = SLOT_ASKED; SetEvent(to->wake);
        for (const double t0 = NowMs(); s.state == SLOT_ASKED; ) { if (to->Gone() || NowMs() - t0 > 1500) break; WaitForSingleObject(to->done, 5); }
        if (InterlockedCompareExchange(&s.state, SLOT_STOP, SLOT_ASKED) == SLOT_ASKED) { SetEvent(to->wake); Log(L"window capture: no answer from the helper"); return false; }   // it clears up when it gets there
        if (s.state != SLOT_ON) { Log(L"window capture failed 0x%08X", (unsigned)s.err); s.state = SLOT_FREE; return false; }
        host = to; slot = at; to->used = true; return true;
    }
    // Render thread. True when there is a new picture.
    bool Update(ID3D11Device* d, ID3D11DeviceContext* c) {
        if (slot < 0) return false; CapSlot& s = host->sh->slot[slot];
        if (const LONG g = s.gen; g != gen && !(g & 1)) {
            const HANDLE t = (HANDLE)(UINT_PTR)s.tex; const int w = s.w, h = s.h; if (s.gen != g) return false;   // being written: the next time
            gen = g; from.Reset(); lock.Reset(); ComPtr<ID3D11Texture2D> x; HRESULT hr = t && w > 0 && h > 0 ? d->OpenSharedResource(t, IID_PPV_ARGS(&x)) : E_HANDLE; if (SUCCEEDED(hr)) hr = x.As(&lock);
            if (SUCCEEDED(hr)) { from = x; fw = w; fh = h; } else if (!told) { told = true; Log(L"window picture: the helper's texture cannot be opened 0x%08X", (unsigned)hr); }
        }
        const LONG f = s.frames; if (!from || f == seen) return false;
        if (!tex || tw != fw || th != fh) {
            tex.Reset(); srv.Reset(); tw = th = 0;
            CD3D11_TEXTURE2D_DESC td(f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_TYPELESS, fw, fh, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            CD3D11_SHADER_RESOURCE_VIEW_DESC vd(D3D11_SRV_DIMENSION_TEXTURE2D, f16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 0, (UINT)-1);
            if (FAILED(d->CreateTexture2D(&td, nullptr, &tex)) || FAILED(d->CreateShaderResourceView(tex.Get(), &vd, &srv))) { tex.Reset(); srv.Reset(); return false; } tw = fw; th = fh;
        }
        // Not while the helper is writing it: then the next time. (Abandoned: the helper ended while it had it.)
        if (const HRESULT hr = lock->AcquireSync(0, 0); hr != S_OK && hr != (HRESULT)WAIT_ABANDONED) return false;
        D3D11_BOX b{0, 0, 0, (UINT)fw, (UINT)fh, 1}; c->CopySubresourceRegion(tex.Get(), 0, 0, 0, 0, from.Get(), 0, &b); lock->ReleaseSync(0); c->GenerateMips(srv.Get()); seen = f; ++frames; return true;
    }
    void Stop() {
        if (slot >= 0 && host && InterlockedCompareExchange(&host->sh->slot[slot].state, SLOT_STOP, SLOT_ON) == SLOT_ON) SetEvent(host->wake);
        slot = -1; from.Reset(); lock.Reset(); host = nullptr;
    }
    ~WinCap() { Stop(); }
};

// ---- the helper itself
struct CapShot {   // one capture
    CapSlot* s = nullptr; wgc::GraphicsCaptureItem item{nullptr}; wgc::Direct3D11CaptureFramePool pool{nullptr}; wgc::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{}; DXGI_FORMAT fmt{}; ComPtr<ID3D11Texture2D> tex; ComPtr<IDXGIKeyedMutex> lock; int tw = 0, th = 0;
    void Close() { try { if (session) session.Close(); } catch (...) {} try { if (pool) pool.Close(); } catch (...) {} session = nullptr; pool = nullptr; item = nullptr; tex.Reset(); lock.Reset(); }
};
inline int CaptureMain(const std::wstring& args) {
    HANDLE hs[4] = {}; { const wchar_t* p = args.c_str() + 9; for (HANDLE& h : hs) { wchar_t* e = nullptr; h = (HANDLE)(UINT_PTR)wcstoull(p, &e, 16); p = e; } }
    const HANDLE wake = hs[1], done = hs[2], parent = hs[3]; CapShare* sh = hs[0] ? (CapShare*)MapViewOfFile(hs[0], FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CapShare)) : nullptr;
    if (!sh || !wake || !done || !parent || WaitForSingleObject(parent, 0) != WAIT_TIMEOUT) return 2;   // not started by the program
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    PROCESS_POWER_THROTTLING_STATE pt{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0}; SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt);   // it has no window, and is not to be slowed down for that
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
    // A new frame: into the texture the program reads, and a new one of those when the window has another size.
    auto frame = [&](CapShot& k) {
        try {
            wgc::Direct3D11CaptureFrame f{nullptr}, n{nullptr}; while ((n = k.pool.TryGetNextFrame())) { if (f) f.Close(); f = n; } if (!f) return;
            const auto cs = f.ContentSize(); ComPtr<ID3D11Texture2D> src; winrt::check_hresult(f.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(IID_PPV_ARGS(&src)));
            D3D11_TEXTURE2D_DESC sd; src->GetDesc(&sd); const int w = std::min<int>(cs.Width, sd.Width), h = std::min<int>(cs.Height, sd.Height); bool fresh = false; HANDLE share = nullptr;
            if (w > 0 && h > 0) {
                if (!k.tex || k.tw != w || k.th != h) {
                    CD3D11_TEXTURE2D_DESC td(k.fmt, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET); td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
                    ComPtr<ID3D11Texture2D> t; ComPtr<IDXGIResource> r; ComPtr<IDXGIKeyedMutex> l; winrt::check_hresult(dev->CreateTexture2D(&td, nullptr, &t)); winrt::check_hresult(t.As(&r)); winrt::check_hresult(t.As(&l)); winrt::check_hresult(r->GetSharedHandle(&share));
                    k.tex = t; k.lock = l; k.tw = w; k.th = h; fresh = true;
                }
                if (const HRESULT hr = k.lock->AcquireSync(0, 250); hr == S_OK || hr == (HRESULT)WAIT_ABANDONED) {
                    D3D11_BOX b{0, 0, 0, (UINT)w, (UINT)h, 1}; ctx->CopySubresourceRegion(k.tex.Get(), 0, 0, 0, 0, src.Get(), 0, &b); k.lock->ReleaseSync(0); ctx->Flush();
                    if (fresh) { InterlockedIncrement(&k.s->gen); k.s->tex = (UINT64)(UINT_PTR)share; k.s->w = w; k.s->h = h; InterlockedIncrement(&k.s->gen); }
                    InterlockedIncrement(&k.s->frames);
                } else if (fresh) { k.tex.Reset(); k.lock.Reset(); k.tw = k.th = 0; }   // made again with the next frame
            }
            f.Close();
            if ((cs.Width != k.size.Width || cs.Height != k.size.Height) && cs.Width > 0 && cs.Height > 0) { k.size = cs; k.pool.Recreate(wdev, (wgd::DirectXPixelFormat)k.fmt, 2, k.size); }
        } catch (winrt::hresult_error const& e) { k.s->err = e.code(); }
    };
    auto start = [&](CapSlot& s) -> std::shared_ptr<CapShot> {
        auto k = std::make_shared<CapShot>(); k->s = &s;
        try {
            auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
            winrt::check_hresult(interop->CreateForWindow((HWND)(UINT_PTR)s.hwnd, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(k->item)));
            k->size = k->item.Size(); if (k->size.Width < 1 || k->size.Height < 1) { s.err = E_INVALIDARG; return nullptr; }
            k->fmt = s.hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
            k->pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(wdev, (wgd::DirectXPixelFormat)k->fmt, 2, k->size);
            k->pool.FrameArrived([&, weak = std::weak_ptr<CapShot>(k)](auto&&, auto&&) { const auto p = weak.lock(); if (!p) return; std::lock_guard<std::mutex> l(m); if (p->pool) frame(*p); });
            k->session = k->pool.CreateCaptureSession(k->item);
            k->session.IsCursorCaptureEnabled(false);
            // The yellow frame would be drawn on the real window and so show up in the desktop picture.
            // If it cannot be turned off, do without the live picture.
            k->session.IsBorderRequired(false);
            using winrt::Windows::Foundation::Metadata::ApiInformation;
            if (ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"MinUpdateInterval"))
                k->session.MinUpdateInterval(std::chrono::milliseconds(s.interval));
            k->session.StartCapture(); return k;
        } catch (winrt::hresult_error const& e) { s.err = e.code(); std::lock_guard<std::mutex> l(m); k->Close(); return nullptr; }
    };
    auto stop = [&](int i) { std::shared_ptr<CapShot> k; { std::lock_guard<std::mutex> l(m); k.swap(shots[i]); if (k) k->Close(); } CapSlot& s = sh->slot[i]; InterlockedIncrement(&s.gen); s.tex = 0; s.w = s.h = 0; InterlockedIncrement(&s.gen); };
    sh->ready = 1; SetEvent(done);
    for (const HANDLE w[2] = {parent, wake}; WaitForMultipleObjects(2, w, FALSE, INFINITE) == WAIT_OBJECT_0 + 1; SetEvent(done))
        for (int i = 0; i < kCapSlots; ++i) {
            CapSlot& s = sh->slot[i]; const LONG st = s.state;
            if (st == SLOT_ASKED) {
                auto k = start(s); { std::lock_guard<std::mutex> l(m); shots[i] = k; }
                if (InterlockedCompareExchange(&s.state, k ? SLOT_ON : SLOT_FAILED, SLOT_ASKED) != SLOT_ASKED) { stop(i); s.state = SLOT_FREE; }   // the program has stopped waiting for it
            } else if (st == SLOT_STOP) { stop(i); s.state = SLOT_FREE; }
        }
    TerminateProcess(GetCurrentProcess(), 0); return 0;   // the program is gone
}
