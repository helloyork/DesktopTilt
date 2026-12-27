// Virtual desktops. Windows documents no way to switch between them, so this talks to the shell's
// private interface. Its IIDs change between Windows releases: when they do not match, Connect()
// fails cleanly and nothing is ever called through a wrong vtable. There are two sets below: for Windows
// 11 24H2 and later (checked in the system files of 26300.9457), and for Windows 10 2004 to 22H2 (tried
// on 19045.2965). The Windows 11 versions between them have others and are not covered.
//
// Use from one multi-threaded-apartment thread only. The calls go to explorer.exe and can take a while.
#pragma once
#include "util.h"
#include <objectarray.h>
#include <servprov.h>
#include <type_traits>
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
// The windows as the shell knows them: what is moved to another desktop is the "view" of a window. The IID and the order are
// the same since Windows 10 1809; here only the methods up to the one that is used.
MIDL_INTERFACE("1841C6D7-4F9D-42C0-AF41-8747538F10E5") IShellViews : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetViews(IObjectArray** a) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByZOrder(IObjectArray** a) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByAppUserModelId(PCWSTR id, IObjectArray** a) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewForHwnd(HWND h, IUnknown** view) = 0;
};

// Windows 10. A desktop has no wallpaper of its own there, and its name is on a second interface.
MIDL_INTERFACE("FF72FFDD-BE7E-43FC-9C03-AD81681E88E4") IShellDesktop10 : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IUnknown* view, UINT* visible) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID* id) = 0;
};
MIDL_INTERFACE("31EBDE3F-6EC3-4CBD-B9FB-0EF6D09B41F4") IShellDesktopName10 : public IShellDesktop10 {
    virtual HRESULT STDMETHODCALLTYPE GetName(HSTRING* name) = 0;
};
MIDL_INTERFACE("F31574D6-B682-4CDC-BD56-1827860ABEC6") IShellDesktops10 : public IUnknown {   // as above, without MoveDesktop
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT* n) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveViewToDesktop(IUnknown* view, IShellDesktop10* d) = 0;
    virtual HRESULT STDMETHODCALLTYPE CanViewMoveDesktops(IUnknown* view, int* can) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDesktop(IShellDesktop10** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDesktops(IObjectArray** a) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAdjacentDesktop(IShellDesktop10* from, UINT dir, IShellDesktop10** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktop(IShellDesktop10* d) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDesktop(IShellDesktop10** d) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveDesktop(IShellDesktop10* d, IShellDesktop10* fallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindDesktop(const GUID* id, IShellDesktop10** d) = 0;
};

struct DeskInfo { GUID id{}; std::wstring name, wallpaper; };   // name is empty unless the user gave one
struct DeskList { std::vector<DeskInfo> d; int current = -1; };

struct VDesk {
    Microsoft::WRL::ComPtr<IShellDesktops> m; Microsoft::WRL::ComPtr<IShellDesktops10> m10; HRESULT last = S_OK;   // one of the two, or neither

    bool Connect() {
        static const GUID shell = {0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}};
        static const GUID svc = {0xC5E0CDCA, 0x7B6E, 0x41B2, {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}};
        m.Reset(); m10.Reset(); Microsoft::WRL::ComPtr<IServiceProvider> sp;
        if (FAILED(last = CoCreateInstance(shell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sp)))) return false;
        if (SUCCEEDED(last = sp->QueryService(svc, IID_PPV_ARGS(&m))) && m) return true;
        return SUCCEEDED(sp->QueryService(svc, IID_PPV_ARGS(&m10))) && m10 ? (last = S_OK, true) : false;
    }
    // f(the manager, a null pointer that says what a desktop is to it)
    template <class F> HRESULT With(F& f) { return m ? f(m.Get(), (IShellDesktop*)nullptr) : f(m10.Get(), (IShellDesktop10*)nullptr); }
    // Runs a call; explorer may have been restarted since the last one, so a dead connection is
    // renewed once.
    template <class F> bool Call(F f) {
        for (int i = 0; i < 2; ++i) {
            if (!m && !m10 && !Connect()) return false;
            if (SUCCEEDED(last = With(f))) return true;
            if (last != RPC_E_DISCONNECTED && last != RPC_E_SERVER_DIED && last != RPC_E_SERVER_DIED_DNE && last != CO_E_OBJNOTCONNECTED && last != HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) && last != HRESULT_FROM_WIN32(RPC_S_CALL_FAILED)) return false;
            m.Reset(); m10.Reset();
        }
        return false;
    }
    static std::wstring Take(HSTRING h) { UINT32 n = 0; const wchar_t* p = WindowsGetStringRawBuffer(h, &n); std::wstring s(p, n); WindowsDeleteString(h); return s; }
    static void Describe(IShellDesktop* d, DeskInfo& k) { HSTRING s = nullptr; if (SUCCEEDED(d->GetName(&s))) k.name = Take(s); s = nullptr; if (SUCCEEDED(d->GetWallpaperPath(&s))) k.wallpaper = Take(s); }
    static void Describe(IShellDesktop10* d, DeskInfo& k) { Microsoft::WRL::ComPtr<IShellDesktopName10> n; HSTRING s = nullptr; if (SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&n))) && SUCCEEDED(n->GetName(&s))) k.name = Take(s); }
    template <class P> using Desk = Microsoft::WRL::ComPtr<std::remove_pointer_t<P>>;
    bool List(DeskList& out) {
        out = DeskList{};
        return Call([&](auto* m, auto kind) -> HRESULT { using D = Desk<decltype(kind)>;
            out = DeskList{}; Microsoft::WRL::ComPtr<IObjectArray> a; HRESULT hr = m->GetDesktops(&a); if (FAILED(hr)) return hr; if (!a) return E_POINTER;
            D cur; if (FAILED(hr = m->GetCurrentDesktop(&cur))) return hr; if (!cur) return E_POINTER; GUID cid{}; if (FAILED(hr = cur->GetId(&cid))) return hr;
            UINT n = 0; if (FAILED(hr = a->GetCount(&n))) return hr;
            for (UINT i = 0; i < n; ++i) {
                D d; if (FAILED(hr = a->GetAt(i, IID_PPV_ARGS(&d)))) return hr;
                DeskInfo k; if (FAILED(hr = d->GetId(&k.id))) return hr; Describe(d.Get(), k);
                if (k.id == cid) out.current = (int)i; out.d.push_back(std::move(k));
            }
            return out.current >= 0 ? S_OK : E_UNEXPECTED;
        });
    }
    bool Switch(const GUID& id) {
        return Call([&](auto* m, auto kind) -> HRESULT { using D = Desk<decltype(kind)>; D d; HRESULT hr = m->FindDesktop(&id, &d); if (FAILED(hr)) return hr; return d ? m->SwitchDesktop(d.Get()) : E_POINTER; });
    }
    bool Create(GUID* id = nullptr) { return Call([&](auto* m, auto kind) -> HRESULT { using D = Desk<decltype(kind)>; D d; const HRESULT hr = m->CreateDesktop(&d); return FAILED(hr) || !id ? hr : d ? d->GetId(id) : E_POINTER; }); }   // at the end of the row; the user stays where they are
    // Its windows go to the desktop on its left, or to the second one when it is the first, as in Task
    // View; the shell goes there too when it is the one on screen. The last desktop stays, and one that
    // is no longer there is not an error.
    bool Remove(const GUID& id) {
        return Call([&](auto* m, auto kind) -> HRESULT { using D = Desk<decltype(kind)>;
            Microsoft::WRL::ComPtr<IObjectArray> a; HRESULT hr = m->GetDesktops(&a); if (FAILED(hr)) return hr; if (!a) return E_POINTER; UINT n = 0; if (FAILED(hr = a->GetCount(&n))) return hr; if (n < 2) return S_FALSE;
            for (UINT i = 0; i < n; ++i) {
                D d, to; GUID g{}; if (FAILED(hr = a->GetAt(i, IID_PPV_ARGS(&d)))) return hr; if (FAILED(hr = d->GetId(&g))) return hr; if (g != id) continue;
                if (FAILED(hr = a->GetAt(i ? i - 1 : 1, IID_PPV_ARGS(&to)))) return hr; return m->RemoveDesktop(d.Get(), to.Get());
            }
            return S_FALSE;
        });
    }
    // A connection of its own each time: windows are moved seldom, and it has nothing to renew then.
    static Microsoft::WRL::ComPtr<IShellViews> Views() {
        static const GUID shell = {0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}}; Microsoft::WRL::ComPtr<IServiceProvider> sp; Microsoft::WRL::ComPtr<IShellViews> v;
        if (SUCCEEDED(CoCreateInstance(shell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sp)))) sp->QueryService(__uuidof(IShellViews), IID_PPV_ARGS(&v)); return v;
    }
    // Moves a window of any program to a desktop; the user stays where they are. The documented IVirtualDesktopManager does this
    // for the windows of the calling process only.
    bool Move(HWND h, const GUID& to) {
        return Call([&](auto* m, auto kind) -> HRESULT { using D = Desk<decltype(kind)>;
            D d; HRESULT hr = m->FindDesktop(&to, &d); if (FAILED(hr)) return hr; if (!d) return E_POINTER;
            const auto all = Views(); if (!all) return E_NOINTERFACE; Microsoft::WRL::ComPtr<IUnknown> view; if (FAILED(hr = all->GetViewForHwnd(h, &view))) return hr; if (!view) return E_POINTER;
            int can = 0; if (FAILED(hr = m->CanViewMoveDesktops(view.Get(), &can))) return hr; return can ? m->MoveViewToDesktop(view.Get(), d.Get()) : E_ACCESSDENIED;
        });
    }
};
