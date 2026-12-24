// Feasibility probe: is a WDA_EXCLUDEFROMCAPTURE overlay absent from desktop duplication,
// and does the covered desktop keep updating? probe.exe [seconds] [outdir]
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"gdi32.lib")
using Microsoft::WRL::ComPtr;
static double Now(){static LARGE_INTEGER f{};if(!f.QuadPart)QueryPerformanceFrequency(&f);LARGE_INTEGER q;QueryPerformanceCounter(&q);return 1000.0*q.QuadPart/f.QuadPart;}
struct Dev{ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGIOutput5> out;DXGI_OUTPUT_DESC1 od{};};
static bool Make(Dev&v,bool print){
  ComPtr<IDXGIFactory1> f;CreateDXGIFactory1(IID_PPV_ARGS(&f));ComPtr<IDXGIAdapter1> a;
  for(UINT i=0;f->EnumAdapters1(i,&a)==S_OK;++i){DXGI_ADAPTER_DESC1 ad;a->GetDesc1(&ad);ComPtr<IDXGIOutput> o;
    if(print)printf("adapter %u %ls\n",i,ad.Description);
    if(a->EnumOutputs(0,&o)==S_OK){HRESULT hr=D3D11CreateDevice(a.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&v.d,nullptr,&v.c);
      if(FAILED(hr)){printf("device %08X\n",hr);continue;}
      o.As(&v.out);ComPtr<IDXGIOutput6> o6;o.As(&o6);o6->GetDesc1(&v.od);
      if(print)printf("output %ls %ldx%ld colorspace %d bpc %u FL %X\n",v.od.DeviceName,v.od.DesktopCoordinates.right,v.od.DesktopCoordinates.bottom,v.od.ColorSpace,v.od.BitsPerColor,v.d->GetFeatureLevel());return true;}}
  return false;}
static std::atomic<bool> stop{false};static std::atomic<int> presents{0};static HWND H;
static void Overlay(bool animate,int*exitcode){
  WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"DesktopTilt.probe";wc.hInstance=GetModuleHandleW(nullptr);RegisterClassW(&wc);
  Dev v;Make(v,false);int w=v.od.DesktopCoordinates.right,h=v.od.DesktopCoordinates.bottom;
  H=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_NOREDIRECTIONBITMAP,wc.lpszClassName,L"",WS_POPUP,0,0,w,h,nullptr,nullptr,wc.hInstance,nullptr);
  printf("SetWindowDisplayAffinity(EXCLUDE) -> %d err %lu\n",SetWindowDisplayAffinity(H,WDA_EXCLUDEFROMCAPTURE),GetLastError());
  ComPtr<IDXGIDevice> dd;v.d.As(&dd);ComPtr<IDXGIAdapter> a;dd->GetAdapter(&a);ComPtr<IDXGIFactory2> f;a->GetParent(IID_PPV_ARGS(&f));
  DXGI_SWAP_CHAIN_DESC1 sd{};sd.Width=w;sd.Height=h;sd.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sd.SampleDesc.Count=1;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=2;sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
  ComPtr<IDXGISwapChain1> s;HRESULT hr=f->CreateSwapChainForHwnd(v.d.Get(),H,&sd,nullptr,nullptr,&s);if(FAILED(hr)){printf("swap %08X\n",hr);*exitcode=1;return;}
  bool shown=false;
  while(!stop){ComPtr<ID3D11Texture2D> t;s->GetBuffer(0,IID_PPV_ARGS(&t));ComPtr<ID3D11RenderTargetView> r;v.d->CreateRenderTargetView(t.Get(),nullptr,&r);
    float g=animate?(presents%60)/200.f:0;float c[4]={1,g,1,1};v.c->ClearRenderTargetView(r.Get(),c);s->Present(1,0);presents++;
    if(!shown){ShowWindow(H,SW_SHOWNOACTIVATE);shown=true;}
    MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE))DispatchMessageW(&m);
    if(!animate&&presents>5)Sleep(50),presents--;}
  DestroyWindow(H);}
static void SaveBmp(Dev&v,ID3D11Texture2D*t,const std::string&p,int*magenta){
  D3D11_TEXTURE2D_DESC d;t->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.MiscFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ComPtr<ID3D11Texture2D> s;v.d->CreateTexture2D(&d,nullptr,&s);v.c->CopyResource(s.Get(),t);
  D3D11_MAPPED_SUBRESOURCE m;if(FAILED(v.c->Map(s.Get(),0,D3D11_MAP_READ,0,&m)))return;
  std::vector<unsigned char> b(size_t(d.Width)*d.Height*4);int n=0;for(UINT y=0;y<d.Height;++y)memcpy(&b[size_t(y)*d.Width*4],(char*)m.pData+y*m.RowPitch,d.Width*4);v.c->Unmap(s.Get(),0);
  for(size_t i=0;i<b.size();i+=4)if(b[i]>250&&b[i+2]>250&&b[i+1]<90)n++;*magenta=n;
  if(p.empty()||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)return;
  BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};ih.biSize=40;ih.biWidth=d.Width;ih.biHeight=-(LONG)d.Height;ih.biPlanes=1;ih.biBitCount=32;fh.bfType=0x4D42;fh.bfOffBits=54;fh.bfSize=54+(DWORD)b.size();
  FILE*f=fopen(p.c_str(),"wb");if(f){fwrite(&fh,14,1,f);fwrite(&ih,40,1,f);fwrite(b.data(),1,b.size(),f);fclose(f);}}
static void Run(Dev&v,const char*name,int secs,const std::string&out){
  double t0=Now();const DXGI_FORMAT fm[]={DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_B8G8R8A8_UNORM};ComPtr<IDXGIOutputDuplication> dup;
  HRESULT hr=v.out->DuplicateOutput1(v.d.Get(),0,2,fm,&dup);double t1=Now();
  if(FAILED(hr)){printf("[%s] DuplicateOutput1 %08X\n",name,hr);hr=v.out->DuplicateOutput(v.d.Get(),&dup);if(FAILED(hr)){printf("  DuplicateOutput %08X\n",hr);return;}}
  DXGI_OUTDUPL_DESC dd;dup->GetDesc(&dd);int frames=0,img=0,pointer=0,dirtyFrames=0;double first=0;ComPtr<ID3D11Texture2D> keep;int p0=presents;double e=Now()+secs*1000;
  while(Now()<e){DXGI_OUTDUPL_FRAME_INFO fi;ComPtr<IDXGIResource> r;hr=dup->AcquireNextFrame(50,&fi,&r);if(hr==DXGI_ERROR_WAIT_TIMEOUT)continue;if(FAILED(hr)){printf("  acquire %08X\n",hr);break;}
    if(!first)first=Now()-t1;frames++;if(fi.LastPresentTime.QuadPart){img++;if(fi.TotalMetadataBufferSize)dirtyFrames++;}else pointer++;
    if(img>10&&img<16){std::vector<char> b(fi.TotalMetadataBufferSize+64);UINT n=0;dup->GetFrameDirtyRects((UINT)b.size(),(RECT*)b.data(),&n);printf("   dirty:");for(UINT i=0;i<n/sizeof(RECT)&&i<4;++i){RECT q=((RECT*)b.data())[i];printf(" (%ld,%ld,%ld,%ld)",q.left,q.top,q.right,q.bottom);}printf(" n=%zu acc=%u\n",n/sizeof(RECT),fi.AccumulatedFrames);}
    ComPtr<ID3D11Texture2D> t;r.As(&t);if(!keep){D3D11_TEXTURE2D_DESC d;t->GetDesc(&d);d.BindFlags=0;d.MiscFlags=0;d.Usage=D3D11_USAGE_DEFAULT;v.d->CreateTexture2D(&d,nullptr,&keep);}
    v.c->CopyResource(keep.Get(),t.Get());dup->ReleaseFrame();}
  int mg=-1;if(keep)SaveBmp(v,keep.Get(),out.empty()?"":out+"\\probe-"+name+".bmp",&mg);
  printf("[%s] format %d %ux%u refresh %u/%u create %.1fms first %.1fms | acquired %d image %d (dirty %d) pointer %d in %ds | overlay presents %d | magenta px %d\n",name,dd.ModeDesc.Format,dd.ModeDesc.Width,dd.ModeDesc.Height,dd.ModeDesc.RefreshRate.Numerator,dd.ModeDesc.RefreshRate.Denominator,t1-t0,first,frames,img,dirtyFrames,pointer,secs,(int)presents-p0,mg);fflush(stdout);}
// mean colour of the taskbar strip and of a wallpaper strip over time, bare -> overlay -> bare
static void Acrylic(Dev&v){
  const DXGI_FORMAT fm[]={DXGI_FORMAT_B8G8R8A8_UNORM};ComPtr<IDXGIOutputDuplication> dup;if(FAILED(v.out->DuplicateOutput1(v.d.Get(),0,1,fm,&dup)))return;
  int H=v.od.DesktopCoordinates.bottom,W=v.od.DesktopCoordinates.right;CD3D11_TEXTURE2D_DESC d(DXGI_FORMAT_B8G8R8A8_UNORM,W,H,1,1,0,D3D11_USAGE_STAGING,D3D11_CPU_ACCESS_READ);ComPtr<ID3D11Texture2D> s;v.d->CreateTexture2D(&d,nullptr,&s);
  double t0=Now();std::string last;int ec=0,phase=0;std::thread th;
  while(Now()-t0<14000){double t=Now()-t0;
    if(phase==0&&t>2000){phase=1;stop=false;printf("%6.0f overlay animating on\n",t);th=std::thread(Overlay,true,&ec);}
    if(phase==1&&t>5000){phase=2;stop=true;th.join();printf("%6.0f overlay off\n",t);}
    if(phase==2&&t>7000){phase=3;stop=false;printf("%6.0f overlay still on\n",t);th=std::thread(Overlay,false,&ec);}
    if(phase==3&&t>10000){phase=4;stop=true;th.join();printf("%6.0f overlay off\n",t);}
    DXGI_OUTDUPL_FRAME_INFO fi;ComPtr<IDXGIResource> r;if(FAILED(dup->AcquireNextFrame(50,&fi,&r)))continue;ComPtr<ID3D11Texture2D> x;r.As(&x);v.c->CopyResource(s.Get(),x.Get());dup->ReleaseFrame();
    D3D11_MAPPED_SUBRESOURCE m;if(FAILED(v.c->Map(s.Get(),0,D3D11_MAP_READ,0,&m)))continue;auto mean=[&](int x0,int y0,int x1,int y1){double q[3]={};int n=0;for(int y=y0;y<y1;y+=2)for(int x=x0;x<x1;x+=2,++n){auto*p=(unsigned char*)m.pData+y*m.RowPitch+x*4;q[0]+=p[2];q[1]+=p[1];q[2]+=p[0];}char b[64];sprintf_s(b,"(%.0f,%.0f,%.0f)",q[0]/n,q[1]/n,q[2]/n);return std::string(b);};
    std::string l="taskbar L"+mean(20,H-50,800,H-6)+" R"+mean(1800,H-50,2100,H-6)+" wall "+mean(2200,200,2500,600);v.c->Unmap(s.Get(),0);
    if(l!=last){printf("%6.0f %s\n",Now()-t0,l.c_str());last=l;}}
  if(th.joinable()){stop=true;th.join();}}
int main(int c,char**a){if(c>1&&!strcmp(a[1],"acrylic")){SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);keybd_event(VK_ESCAPE,0,0,0);keybd_event(VK_ESCAPE,0,2,0);Sleep(1200);Dev v;if(Make(v,true))Acrylic(v);return 0;}
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);int s=c>1?atoi(a[1]):4;std::string o=c>2?a[2]:"";Dev v;if(!Make(v,true))return 1;
  Run(v,"bare",s,o);int ec=0;
  {std::thread t(Overlay,true,&ec);Sleep(700);Run(v,"overlay-animating",s,o);stop=true;t.join();}
  stop=false;presents=0;{std::thread t(Overlay,false,&ec);Sleep(700);Run(v,"overlay-still",s,o);stop=true;t.join();}
  return ec;}
