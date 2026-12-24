// Virtual desktops. Windows documents no way to switch between them, so this talks to the shell's
// private interface. Its IIDs change between Windows releases: when they do not match, Connect()
// fails cleanly and nothing is ever called through a wrong vtable. The ones below are for 24H2 and
// later (checked in the system files of 26300.9457).
//
// Use from one multi-threaded-apartment thread only. The calls go to explorer.exe and can take a while.
#pragma once
#include "util.h"
#include <objectarray.h>
#include <servprov.h>
#include <winstring.h>
#include <wrl/client.h>
#pragma comment(lib, "runtimeobject.lib")

MIDL_INTERFACE("3F07F4BE-B107-441A-AF0F-39D82529072C") IShellDesktop : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IUnknown* view, UINT* visible) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID* id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetName(HSTRING* name) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetWallpaperPath(HSTRING* path) = 0;
};
MIDL_INTERFACE("53F5CA0B-158F-4124-900C-057158060B27") IShellDesktops : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT* n) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveViewToDesktop(IUnknown* view, IShellDesktop* d) = 0;
    virtual HRESULT STDMETHODCALLTYPE CanViewMoveDesktops(IUnknown* view, int* can) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDesktop(IShellDesktop** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDesktops(IObjectArray** a) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAdjacentDesktop(IShellDesktop* from, UINT dir, IShellDesktop** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktop(IShellDesktop* d) = 0;   // no slide animation
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktopAndMoveForegroundView(IShellDesktop* d) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDesktop(IShellDesktop** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveDesktop(IShellDesktop* d, UINT index) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveDesktop(IShellDesktop* d, IShellDesktop* fallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindDesktop(const GUID* id, IShellDesktop** d) = 0;
};

struct DeskInfo { GUID id{}; std::wstring name, wallpaper; };   // name is empty unless the user gave one
struct DeskList { std::vector<DeskInfo> d; int current = -1; };

struct VDesk {
    Microsoft::WRL::ComPtr<IShellDesktops> m; HRESULT last = S_OK;

    bool Connect() {
        static const GUID shell = {0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}};
        static const GUID svc = {0xC5E0CDCA, 0x7B6E, 0x41B2, {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}};
        m.Reset(); Microsoft::WRL::ComPtr<IServiceProvider> sp;
        if (FAILED(last = CoCreateInstance(shell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sp)))) return false;
        return SUCCEEDED(last = sp->QueryService(svc, IID_PPV_ARGS(&m))) && m;
    }
    // Runs a call; explorer may have been restarted since the last one, so a dead connection is
    // renewed once.
    template <class F> bool Call(F f) {
        for (int i = 0; i < 2; ++i) {
            if (!m && !Connect()) return false;
            if (SUCCEEDED(last = f())) return true;
            if (last != RPC_E_DISCONNECTED && last != RPC_E_SERVER_DIED && last != RPC_E_SERVER_DIED_DNE && last != CO_E_OBJNOTCONNECTED && last != HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) && last != HRESULT_FROM_WIN32(RPC_S_CALL_FAILED)) return false;
            m.Reset();
        }
        return false;
    }
    static std::wstring Take(HSTRING h) { UINT32 n = 0; const wchar_t* p = WindowsGetStringRawBuffer(h, &n); std::wstring s(p, n); WindowsDeleteString(h); return s; }
    bool List(DeskList& out) {
        out = DeskList{};
        return Call([&]() -> HRESULT {
            out = DeskList{}; Microsoft::WRL::ComPtr<IObjectArray> a; HRESULT hr = m->GetDesktops(&a); if (FAILED(hr)) return hr; if (!a) return E_POINTER;
            Microsoft::WRL::ComPtr<IShellDesktop> cur; if (FAILED(hr = m->GetCurrentDesktop(&cur))) return hr; if (!cur) return E_POINTER; GUID cid{}; if (FAILED(hr = cur->GetId(&cid))) return hr;
            UINT n = 0; if (FAILED(hr = a->GetCount(&n))) return hr;
            for (UINT i = 0; i < n; ++i) {
                Microsoft::WRL::ComPtr<IShellDesktop> d; if (FAILED(hr = a->GetAt(i, IID_PPV_ARGS(&d)))) return hr;
                DeskInfo k; if (FAILED(hr = d->GetId(&k.id))) return hr; HSTRING s = nullptr; if (SUCCEEDED(d->GetName(&s))) k.name = Take(s); s = nullptr; if (SUCCEEDED(d->GetWallpaperPath(&s))) k.wallpaper = Take(s);
                if (k.id == cid) out.current = (int)i; out.d.push_back(std::move(k));
            }
            return out.current >= 0 ? S_OK : E_UNEXPECTED;
        });
    }
    bool Switch(const GUID& id) {
        return Call([&]() -> HRESULT { Microsoft::WRL::ComPtr<IShellDesktop> d; HRESULT hr = m->FindDesktop(&id, &d); if (FAILED(hr)) return hr; return d ? m->SwitchDesktop(d.Get()) : E_POINTER; });
    }
    bool Create() { return Call([&]() -> HRESULT { Microsoft::WRL::ComPtr<IShellDesktop> d; return m->CreateDesktop(&d); }); }   // at the end of the row; the user stays where they are
    // Its windows go to the desktop on its left, or to the second one when it is the first, as in Task
    // View; the shell goes there too when it is the one on screen. The last desktop stays, and one that
    // is no longer there is not an error.
    bool Remove(const GUID& id) {
        return Call([&]() -> HRESULT {
            Microsoft::WRL::ComPtr<IObjectArray> a; HRESULT hr = m->GetDesktops(&a); if (FAILED(hr)) return hr; if (!a) return E_POINTER; UINT n = 0; if (FAILED(hr = a->GetCount(&n))) return hr; if (n < 2) return S_FALSE;
            for (UINT i = 0; i < n; ++i) {
                Microsoft::WRL::ComPtr<IShellDesktop> d, to; GUID g{}; if (FAILED(hr = a->GetAt(i, IID_PPV_ARGS(&d)))) return hr; if (FAILED(hr = d->GetId(&g))) return hr; if (g != id) continue;
                if (FAILED(hr = a->GetAt(i ? i - 1 : 1, IID_PPV_ARGS(&to)))) return hr; return m->RemoveDesktop(d.Get(), to.Get());
            }
            return S_FALSE;
        });
    }
};
