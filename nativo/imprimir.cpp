#include "arquivo.h"
#include "extras.h"
#include "vista.h"
#include <cmath>
#include <d3d11.h>
#include <documenttarget.h>
#include <dxgi1_2.h>
#include <shlwapi.h>

// Pagina e envia para a impressora "Microsoft Print to PDF", que grava direto no arquivo.
HRESULT exportarPdf(const Str& texto, const Str& pasta, const Str& nome, const Str& destino) {
    HRESULT hr;
#define PASSO(x) if (FAILED(hr = (x))) return hr
    wchar_t tp[MAX_PATH];
    GetTempPathW(MAX_PATH, tp);
    Str tmp = Str(tp) + L"lauda-" + std::to_wstring(GetCurrentProcessId()) + L".pdf";
    DeleteFileW(tmp.c_str());

    Com<ID3D11Device> d3;
    PASSO(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, d3.put(), nullptr, nullptr));
    Com<IDXGIDevice> dx;
    PASSO(d3->QueryInterface(__uuidof(IDXGIDevice), (void**)dx.put()));
    Com<ID2D1Device> dev;
    PASSO(G.d2d->CreateDevice(dx, dev.put()));
    Com<ID2D1DeviceContext> dc;
    PASSO(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, dc.put()));
    if (!G.wic) PASSO(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)G.wic.put()));

    Com<IPrintDocumentPackageTargetFactory> pf;
    PASSO(CoCreateInstance(__uuidof(PrintDocumentPackageTargetFactory), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPrintDocumentPackageTargetFactory), (void**)pf.put()));
    {
        Com<IStream> saida;
        PASSO(SHCreateStreamOnFileEx(tmp.c_str(), STGM_CREATE | STGM_READWRITE | STGM_SHARE_DENY_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, saida.put()));
        Com<IPrintDocumentPackageTarget> alvo;
        PASSO(pf->CreateDocumentPackageTargetForPrintJob(L"Microsoft Print to PDF", nome.c_str(), saida, nullptr, alvo.put()));
        Com<ID2D1PrintControl> pc;
        D2D1_PRINT_CONTROL_PROPERTIES pp{D2D1_PRINT_FONT_SUBSET_MODE_DEFAULT, 200, D2D1_COLOR_SPACE_SRGB};
        PASSO(dev->CreatePrintControl(G.wic, alvo, &pp, pc.put()));

        const float PW = 793.7f, PH = 1122.5f, MX = 76, MY = 72, HC = PH - 2 * MY;
        Vista v;
        v.cor = &coresDe(false);
        v.margem = false;
        v.zoom = 14.f / 17;
        v.colX = MX;
        v.colW = PW - 2 * MX;
        v.imgMax = HC - 20;
        v.pasta = pasta;
        dc->QueryInterface(__uuidof(ID2D1RenderTarget), (void**)v.rt.put());
        v.definirTexto(texto);

        Com<ID2D1CommandList> cl;
        auto abre = [&]() -> HRESULT {
            HRESULT r = dc->CreateCommandList(cl.put());
            if (FAILED(r)) return r;
            dc->SetTarget(cl);
            dc->BeginDraw();
            return S_OK;
        };
        auto fecha = [&]() -> HRESULT {
            HRESULT r = dc->EndDraw();
            if (SUCCEEDED(r)) r = cl->Close();
            if (SUCCEEDED(r)) r = pc->AddPage(cl, D2D1::SizeF(PW, PH), nullptr, nullptr, nullptr);
            return r;
        };
        PASSO(abre());
        float y = 0, o = 0;
        for (int i = 0; i < (int)v.ls.size();) {
            auto& D = v.montar(i);
            float h = v.ls[i].h, resta = HC - y;
            if (o == 0 && y == 0 && v.ls[i].info.tipo == Tipo::Vazia) { i++; continue; }
            bool nova = false;
            float corte = h;
            if (o == 0 && v.ls[i].info.tipo == Tipo::Titulo && y > 0) {
                float prox = 0;
                for (int k = i + 1; k < (int)v.ls.size() && k < i + 4; k++) { v.montar(k); prox += std::min(v.ls[k].h, 40.f); if (v.ls[k].info.tipo != Tipo::Vazia) break; }
                nova = h + prox > resta;
            }
            if (!nova && h - o > resta + .5f) {
                bool divide = D.segs.size() == 1 && D.segs[0].lay && !D.img;
                corte = o;
                if (divide) {
                    UINT32 n = 0;
                    D.segs[0].lay->GetLineMetrics(nullptr, 0, &n);
                    std::vector<DWRITE_LINE_METRICS> m(n);
                    D.segs[0].lay->GetLineMetrics(m.data(), n, &n);
                    float b = D.segs[0].y;
                    for (auto& x : m) { b += x.height; if (b - o <= resta) corte = std::max(corte, b); else break; }
                } 
                if (corte <= o) { if (y > 0) nova = true; else corte = o + resta; }
            }
            if (nova) { PASSO(fecha()); PASSO(abre()); y = 0; continue; }
            dc->PushAxisAlignedClip({0, MY + y - 1, PW, MY + y + corte - o + 1}, D2D1_ANTIALIAS_MODE_ALIASED);
            v.desenhar(i, MY + y - o, {}, {}, -1);
            dc->PopAxisAlignedClip();
            y += corte - o;
            if (corte < h - .5f) { o = corte; PASSO(fecha()); PASSO(abre()); y = 0; }
            else { o = 0; v.ls[i].d.reset(); i++; }
        }
        PASSO(fecha());
        PASSO(pc->Close());
        v.soltarAlvo();
    }
    // O spooler termina depois; o arquivo só vale quando tem o fim de PDF.
    for (int i = 0; i < 600; i++) {
        Sleep(50);
        std::string b;
        if (lerBytes(tmp, b) && b.size() > 100 && b.find("%%EOF", b.size() - 32) != std::string::npos) {
            DWORD e = 0;
            bool ok = gravarBytes(destino, b, &e);
            DeleteFileW(tmp.c_str());
            return ok ? S_OK : HRESULT_FROM_WIN32(e);
        }
    }
    DeleteFileW(tmp.c_str());
    return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
