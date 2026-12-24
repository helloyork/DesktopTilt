// Records to an MP4 (H.264, constant frame rate, no sound). The render thread hands in finished
// pictures; a thread of its own encodes them and repeats the last one while nothing changes. Encoding
// has its own Direct3D device: sharing one makes the animation wait for the encoder, for seconds when
// that runs on the CPU. A few textures go back and forth; when they are all taken a picture is skipped.
#pragma once
#include "util.h"
#include <condition_variable>
#include <d3d11_4.h>
#include <deque>
#include <functional>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>
#include <thread>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

struct Recorder {
    template <class T> using P = Microsoft::WRL::ComPtr<T>;
    struct Item { int i; LONGLONG slot; };
    struct Shared { P<ID3D11Texture2D> mine, theirs; P<IDXGIKeyedMutex> lock, theirLock; };   // mine: the encoder's side
    std::function<void(bool ok, const std::wstring& path)> done;   // on the encoder thread

    // Any thread. True when a recording is under way, from the request to the finished file.
    bool Busy() const { return state != 0; }
    bool On() const { return state == 2; }
    void Start(ID3D11Device* d, int w, int h, int fps_, double mbps, const std::wstring& file) {
        int no = 0; if (!state.compare_exchange_strong(no, 1)) return; from = d; W = w; H = h; fps = fps_; bits = (UINT32)(mbps * 1e6); path = file; stop = false; pushed = last = -1; repeated = dropped = 0; if (th.joinable()) th.join(); q.clear(); th = std::thread([this] { Run(); });
    }
    void Stop() { { std::lock_guard<std::mutex> l(m); stop = true; } cv.notify_all(); }
    bool Finish(int ms) { Stop(); for (const double s = NowMs(); Busy();) { if (NowMs() - s > ms) return false; Sleep(10); } if (th.joinable()) th.join(); return true; }

    // Render thread. Wants: is a picture due. Push: takes a B8G8R8A8 texture of W x H.
    bool Wants() const { return On() && Slot(NowMs()) > pushed; }
    bool Fits(int w, int h) const { return w == W && h == H; }
    void Push(ID3D11DeviceContext* c, ID3D11Texture2D* src) {
        const LONGLONG s = Slot(NowMs()); if (!On() || s <= pushed) return; pushed = s; int i = -1; { std::lock_guard<std::mutex> l(m); if (!idle.empty()) { i = idle.back(); idle.pop_back(); } } if (i < 0) { ++dropped; return; }
        Shared& k = ring[i]; const bool ok = k.theirLock->AcquireSync(0, 2) == S_OK; if (ok) { c->CopySubresourceRegion(k.theirs.Get(), 0, 0, 0, 0, src, 0, nullptr); k.theirLock->ReleaseSync(1); } else ++dropped;
        { std::lock_guard<std::mutex> l(m); if (ok) q.push_back({i, s}); else idle.push_back(i); } cv.notify_all();
    }

private:
    std::atomic<int> state{0}; std::thread th; std::mutex m; std::condition_variable cv; std::deque<Item> q; std::vector<int> idle; Shared ring[6]; bool stop = false;
    P<ID3D11Device> from, dev; P<IMFSinkWriter> wr; P<IMFVideoSampleAllocatorEx> pool; int W = 0, H = 0, fps = 60; UINT32 bits = 0; DWORD stream = 0; double t0 = 0; std::wstring path;
    std::atomic<LONGLONG> pushed{-1}; LONGLONG last = -1; int repeated = 0; std::atomic<int> dropped{0};

    LONGLONG Slot(double t) const { return (LONGLONG)std::floor((t - t0) * fps / 1000); }
    P<IMFSample> Blank() { P<IMFSample> s; return SUCCEEDED(pool->AllocateSample(&s)) ? s : nullptr; }   // fails when the encoder is far behind
    static void Texture(IMFSample* s, P<ID3D11Texture2D>& t, UINT& sub) { P<IMFMediaBuffer> b; P<IMFDXGIBuffer> x; if (SUCCEEDED(s->GetBufferByIndex(0, &b)) && SUCCEEDED(b.As(&x))) { x->GetResource(IID_PPV_ARGS(&t)); x->GetSubresourceIndex(&sub); } }
    static void Copy(ID3D11DeviceContext* c, IMFSample* to, ID3D11Texture2D* src, UINT srcSub = 0) { P<ID3D11Texture2D> t; UINT sub = 0; Texture(to, t, sub); if (t) c->CopySubresourceRegion(t.Get(), sub, 0, 0, 0, src, srcSub, nullptr); }

    HRESULT Device() {   // same graphics card as the caller's
        HRESULT hr; P<IDXGIDevice> x; P<IDXGIAdapter> a; if (FAILED(hr = from.As(&x)) || FAILED(hr = x->GetAdapter(&a))) return hr; const UINT f = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        if (FAILED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, f | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr)) && FAILED(hr = D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, f, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr))) return hr;
        P<ID3D11Multithread> mt; if (SUCCEEDED(dev.As(&mt))) mt->SetMultithreadProtected(TRUE); std::lock_guard<std::mutex> l(m); idle.clear();
        for (int i = 0; i < 6; ++i) { Shared& k = ring[i]; k = Shared{}; CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, W, H, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE); td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX; P<IDXGIResource> r; HANDLE h = nullptr;
            if (FAILED(hr = dev->CreateTexture2D(&td, nullptr, &k.mine)) || FAILED(hr = k.mine.As(&r)) || FAILED(hr = r->GetSharedHandle(&h)) || FAILED(hr = from->OpenSharedResource(h, IID_PPV_ARGS(&k.theirs))) || FAILED(hr = k.mine.As(&k.lock)) || FAILED(hr = k.theirs.As(&k.theirLock))) return hr; idle.push_back(i); }
        return S_OK;
    }
    HRESULT Open(bool gpu) {
        HRESULT hr; wr.Reset(); pool.Reset(); P<IMFDXGIDeviceManager> mgr; UINT token = 0; if (FAILED(hr = MFCreateDXGIDeviceManager(&token, &mgr)) || FAILED(hr = mgr->ResetDevice(dev.Get(), token))) return hr;
        P<IMFAttributes> a; MFCreateAttributes(&a, 4); a->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE); a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, gpu); a->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4); if (gpu) a->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, mgr.Get());
        if (FAILED(hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, a.Get(), &wr))) return hr;
        auto type = [&](const GUID& sub) { P<IMFMediaType> t; MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, sub); MFSetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, W, H); MFSetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, fps, 1); MFSetAttributeRatio(t.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1); t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); return t; };
        auto out = type(MFVideoFormat_H264), in = type(MFVideoFormat_ARGB32); out->SetUINT32(MF_MT_AVG_BITRATE, bits); out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High); out->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); out->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        in->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_0_255); in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE); in->SetUINT32(MF_MT_DEFAULT_STRIDE, W * 4);
        if (FAILED(hr = wr->AddStream(out.Get(), &stream)) || FAILED(hr = wr->SetInputMediaType(stream, in.Get(), nullptr))) return hr;
        P<IMFAttributes> p; MFCreateAttributes(&p, 2); p->SetUINT32(MF_SA_D3D11_BINDFLAGS, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE); p->SetUINT32(MF_SA_D3D11_USAGE, D3D11_USAGE_DEFAULT);
        if (FAILED(hr = MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(&pool))) || FAILED(hr = pool->SetDirectXManager(mgr.Get())) || FAILED(hr = pool->InitializeSampleAllocatorEx(4, 24, p.Get(), in.Get()))) return hr;
        return wr->BeginWriting();
    }
    HRESULT Write(IMFSample* s, LONGLONG slot) {
        P<IMFMediaBuffer> b; P<IMF2DBuffer> d; DWORD n = 0; s->GetBufferByIndex(0, &b); if (b && SUCCEEDED(b.As(&d)) && SUCCEEDED(d->GetContiguousLength(&n))) b->SetCurrentLength(n);
        const LONGLONG at = slot * 10000000 / fps; s->SetSampleTime(at); s->SetSampleDuration((slot + 1) * 10000000 / fps - at); return wr->WriteSample(stream, s);
    }
    void Run() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); HRESULT hr = MFStartup(MF_VERSION); bool gpu = true; if (SUCCEEDED(hr)) hr = Device(); if (SUCCEEDED(hr) && FAILED(hr = Open(true))) { Log(L"recording: no hardware encoder 0x%08X, using the CPU", (unsigned)hr); gpu = false; hr = Open(false); }
        P<ID3D11DeviceContext> c; if (dev) dev->GetImmediateContext(&c); P<IMFSample> cur;
        if (SUCCEEDED(hr)) { Log(L"recording %dx%d at %d fps, %u Mbps, %ls", W, H, fps, bits / 1000000, gpu ? L"hardware allowed" : L"CPU"); t0 = NowMs(); state = 2; }
        // Fill the gap before a new picture with the previous one, so every frame has its place.
        auto fill = [&](LONGLONG to) { while (SUCCEEDED(hr) && cur && last < to) { auto s = Blank(); if (!s) { if (to - last > fps) ++last; else break; continue; } P<ID3D11Texture2D> t; UINT sub = 0; Texture(cur.Get(), t, sub); Copy(c.Get(), s.Get(), t.Get(), sub); hr = Write(s.Get(), ++last); cur = s; ++repeated; } };
        for (bool end = false; SUCCEEDED(hr) && !end;) {
            Item i{-1, -1}; { std::unique_lock<std::mutex> l(m); cv.wait_for(l, std::chrono::milliseconds(20), [&] { return stop || !q.empty(); }); if (!q.empty()) { i = std::move(q.front()); q.pop_front(); } else if (stop) end = true; if (stop) state = 3; }
            if (i.i >= 0) {
                fill(i.slot - 1); Shared& k = ring[i.i]; P<IMFSample> s; for (int n = 0; n < 100 && !(s = Blank()); ++n) Sleep(5);   // a slow encoder: wait here, not in the animation
                if (k.lock->AcquireSync(1, 500) == S_OK) { if (s && i.slot > last) Copy(c.Get(), s.Get(), k.mine.Get()); else s.Reset(); k.lock->ReleaseSync(0); } else s.Reset();
                { std::lock_guard<std::mutex> l(m); idle.push_back(i.i); } if (s) { last = i.slot; cur = s; hr = Write(cur.Get(), last); } else ++dropped;
            } else fill(Slot(NowMs()) - (end ? 0 : fps / 8));
        }
        state = 3; cur.Reset(); if (wr) { const HRESULT f = last >= 0 && SUCCEEDED(hr) ? wr->Finalize() : E_ABORT; if (SUCCEEDED(hr)) hr = f; } { std::lock_guard<std::mutex> l(m); q.clear(); idle.clear(); } wr.Reset(); pool.Reset(); if (FAILED(hr)) DeleteFileW(path.c_str());
        Log(L"recording finished 0x%08X: %.1f s, %lld frames, %d repeated, %d dropped", (unsigned)hr, (last + 1.0) / fps, last + 1, repeated, (int)dropped); MFShutdown(); for (auto& k : ring) k = Shared{}; c.Reset(); dev.Reset(); from.Reset(); CoUninitialize(); state = 0; if (done) done(SUCCEEDED(hr), path);
    }
};
