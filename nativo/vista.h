#pragma once
#include "md.h"
#include <d2d1_1.h>
#include <dwrite_2.h>
#include <wincodec.h>
#ifdef __MINGW32__
__CRT_UUID_DECL(ID2D1HwndRenderTarget, 0x2cd90698, 0x12e2, 0x11dc, 0x9f, 0xed, 0x00, 0x11, 0x43, 0xa0, 0x55, 0xf9)
#endif

struct Cores {
    UINT papel, mesa, tinta, fraca, linha, lapis, lapisFraco, palavra, texto, numero, nome, achado, achadoAtual, erro;
};
const Cores& coresDe(bool escuro);
inline D2D1_COLOR_F corF(UINT c, float a = 1) { return D2D1::ColorF(c, a); }

struct Graficos {
    Com<ID2D1Factory1> d2d;
    Com<IDWriteFactory2> dw;
    Com<IWICImagingFactory> wic;
    Str fTexto, fTitulo, fMono, fIcone;
    bool iniciar();
    Com<IDWriteTextFormat> formato(const Str& familia, float tam, int peso = 400);
};
extern Graficos G;

struct Seg {
    int ini = 0, fim = 0;          // trecho do texto-fonte
    Com<IDWriteTextLayout> lay;
    std::vector<int> mapa;         // índice exibido -> posição no fonte (n+1 itens)
    float x = 0, y = 0, w = 0, h = 0;
    std::vector<std::pair<int, int>> codigos;
    std::vector<Elem> links;
    int n() const { return (int)mapa.size() - 1; }
    int exib(int p) const { return std::min(n(), int(std::lower_bound(mapa.begin(), mapa.end(), p) - mapa.begin())); }
};

struct Desenho {
    std::vector<Seg> segs;
    float baseLinha = 0;
    Com<ID2D1Bitmap> img;
    D2D1_RECT_F imgR{};
    bool ativa = false;
    std::vector<std::pair<int, int>> erros;
    bool conferida = false;
};

struct Linha {
    int ini = 0, len = 0;
    Info info;
    float h = 0;
    std::unique_ptr<Desenho> d;
    int fim() const { return ini + len; }
};

struct Selecao { int a = 0, b = 0; };

class Vista {
public:
    Str t;
    std::vector<Linha> ls;
    Refs refs;
    bool bruto = false;
    bool revela = false;           // mostra os símbolos onde está o cursor
    bool margem = true;            // # na margem
    int cursor = 0;
    float zoom = 1;
    float colX = 0, colW = 600;
    float imgMax = 1e9f;
    Str pasta;
    const Cores* cor = nullptr;
    Com<ID2D1RenderTarget> rt;

    void definirTexto(Str novo);
    void trocar(int a, int b, Vis novo);
    void invalidarTudo();
    void invalidar(int linha);
    void soltarAlvo();             // recursos presos ao rt
    void descartarLonge(int a, int b);

    int linhaDe(int pos) const;
    int contIni(int l) const { return ls[l].ini + (bruto ? 0 : std::min(ls[l].len, ls[l].info.prefixo)); }
    int contFim(int l) const { return std::max(contIni(l), ls[l].fim() - (bruto ? 0 : ls[l].info.sufixo)); }
    const std::vector<Elem>& elems(int l, int cel = -1);
    Desenho& montar(int l);
    float altura(int l) { return ls[l].d ? ls[l].h : (ls[l].h > 0 ? ls[l].h : estimar(l)); }
    void desenhar(int l, float y, const Selecao& sel, const std::vector<Selecao>& achados, int achadoAtual);
    std::pair<int, int> tabelaDe(int l) const;
    Str linguaDe(int l) const;
    float em() const { return 17 * zoom; }

    ID2D1SolidColorBrush* pincel(UINT c, float a = 1);
    static Com<ID2D1Bitmap> carregarImagem(ID2D1RenderTarget* rt, const Str& caminho);

private:
    struct Tab { std::vector<float> w; std::vector<int> al; };
    std::map<int, Tab> tabs;       // chave: primeira linha
    std::map<UINT, Com<ID2D1SolidColorBrush>> efeitos;
    Com<ID2D1SolidColorBrush> pin;
    std::map<Str, Com<ID2D1Bitmap>> imagens;
    std::vector<Elem> cacheE;
    int cacheA = -1, cacheB = -1;

    float estimar(int l);
    void reclassificar();
    void segmento(Seg& s, const std::vector<Elem>& es, float w, const Str& fam, float tam, int peso, UINT cor, float linha, int alinha, bool esconder);
    const Tab& tabela(int l);
    Str imagemDe(int l);
    ID2D1SolidColorBrush* efeito(UINT c);
};
