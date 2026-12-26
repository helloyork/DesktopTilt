// Test-only GPU readback and PNG dump. Included inside Renderer.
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
