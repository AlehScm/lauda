#include "vista.h"
#include <cmath>
#include <shlwapi.h>

Graficos G;

const Cores& coresDe(bool escuro) {
    static const Cores claro{0xFFFFFF, 0xE9EEF1, 0x17212B, 0x566573, 0xCFD8DE, 0x1F45C4, 0xDBE3FB, 0x8A2F86, 0x1C6B45, 0xA34A00, 0x1F5F8F, 0xFFE58A, 0xFFB52E, 0xD03A2F};
    static const Cores esc{0x1C242D, 0x161D25, 0xDBE2E8, 0x93A1AE, 0x33404C, 0x93ACFF, 0x2B3A63, 0xDBA0E0, 0x8FD0A8, 0xF0B27A, 0x8CC6EE, 0x6B5A17, 0xA87200, 0xFF8A80};
    return escuro ? esc : claro;
}

bool Graficos::iniciar() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, (void**)d2d.put()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2), (IUnknown**)dw.put()))) return false;
    Com<IDWriteFontCollection> fc;
    dw->GetSystemFontCollection(fc.put());
    auto escolher = [&](std::initializer_list<const wchar_t*> nomes) {
        for (auto n : nomes) { UINT32 i; BOOL tem = FALSE; if (SUCCEEDED(fc->FindFamilyName(n, &i, &tem)) && tem) return Str(n); }
        return Str(L"Segoe UI");
    };
    fTexto = escolher({L"Segoe UI Variable Text", L"Segoe UI"});
    fTitulo = escolher({L"Segoe UI Variable Display", L"Segoe UI"});
    fMono = escolher({L"Cascadia Mono", L"Consolas"});
    fIcone = escolher({L"Segoe Fluent Icons", L"Segoe MDL2 Assets"});
    return true;
}

Com<IDWriteTextFormat> Graficos::formato(const Str& f, float tam, int peso) {
    Com<IDWriteTextFormat> r;
    dw->CreateTextFormat(f.c_str(), nullptr, (DWRITE_FONT_WEIGHT)peso, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, tam, L"pt-BR", r.put());
    return r;
}

ID2D1SolidColorBrush* Vista::pincel(UINT c, float a) {
    if (!pin) rt->CreateSolidColorBrush(corF(c, a), pin.put());
    else pin->SetColor(corF(c, a));
    return pin;
}
ID2D1SolidColorBrush* Vista::efeito(UINT c) {
    auto& b = efeitos[c];
    if (!b) rt->CreateSolidColorBrush(corF(c), b.put());
    return b;
}
void Vista::soltarAlvo() { invalidarTudo(); efeitos.clear(); imagens.clear(); pin.solta(); rt.solta(); }

int Vista::linhaDe(int pos) const {
    int a = 0, b = (int)ls.size() - 1;
    while (a < b) { int m = (a + b + 1) / 2; if (ls[m].ini <= pos) a = m; else b = m - 1; }
    return a;
}

static void quebrar(Vis t, int base, std::vector<Linha>& out) {
    size_t a = 0;
    for (;;) {
        size_t f = t.find(L'\n', a);
        Linha l;
        l.ini = base + (int)a;
        l.len = (int)((f == Vis::npos ? t.size() : f) - a);
        out.push_back(std::move(l));
        if (f == Vis::npos) return;
        a = f + 1;
    }
}

void Vista::definirTexto(Str novo) {
    t = std::move(novo);
    ls.clear();
    quebrar(t, 0, ls);
    tabs.clear();
    cacheA = -1;
    cursor = std::min(cursor, (int)t.size());
    reclassificar();
}

void Vista::trocar(int a, int b, Vis novo) {
    int i = linhaDe(a), j = linhaDe(b), delta = (int)novo.size() - (b - a);
    int ini = ls[i].ini, fim = ls[j].fim() + delta;
    t.replace(a, b - a, novo);
    std::vector<Linha> nv;
    quebrar(Vis(t).substr(ini, fim - ini), ini, nv);
    int extra = (int)nv.size() - (j - i + 1);
    for (int k = 0; k < (int)nv.size() && i + k <= j; k++) { nv[k].info = ls[i + k].info; nv[k].h = 0; }
    if (extra == 0) for (int k = 0; k < (int)nv.size(); k++) ls[i + k] = std::move(nv[k]);
    else {
        ls.erase(ls.begin() + i, ls.begin() + j + 1);
        ls.insert(ls.begin() + i, std::make_move_iterator(nv.begin()), std::make_move_iterator(nv.end()));
    }
    int m = i + (int)nv.size();
    if (delta) for (int k = m; k < (int)ls.size(); k++) {
        ls[k].ini += delta;
        if (ls[k].d) for (auto& s : ls[k].d->segs) {
            s.ini += delta; s.fim += delta;
            for (int& p : s.mapa) p += delta;
            for (auto& e : s.links) { e.ini += delta; e.abre += delta; e.fecha += delta; e.fim += delta; }
        }
    }
    if (extra) tabs.clear();
    cacheA = -1;
    reclassificar();
    invalidar(std::max(0, i - 1));
    for (int k = i; k < m; k++) invalidar(k);
    if (m < (int)ls.size()) invalidar(m);
}

void Vista::reclassificar() {

    std::vector<Faixa> fs(ls.size());
    for (size_t i = 0; i < ls.size(); i++) fs[i] = {ls[i].ini, ls[i].len};
    Refs antes = refs;
    auto in = classificar(t, fs, refs);
    bool tudo = antes != refs;
    for (size_t i = 0; i < ls.size(); i++)
        if (tudo || !(in[i] == ls[i].info)) {
            ls[i].info = in[i];
            if (ls[i].d) { ls[i].d.reset(); }
            ls[i].h = 0;
            if (in[i].tipo == Tipo::Tabela) tabs.clear();
        }
}

void Vista::invalidarTudo() { for (auto& l : ls) { l.d.reset(); l.h = 0; } tabs.clear(); cacheA = -1; }

void Vista::invalidar(int l) {
    if (l < 0 || l >= (int)ls.size()) return;
    auto solta = [&](int k) { ls[k].d.reset(); };
    Tipo tp = ls[l].info.tipo;
    if (tp == Tipo::Tabela || tp == Tipo::TabelaDelim) {
        auto [a, b] = tabelaDe(l);
        tabs.erase(a);
        for (int k = a; k <= b; k++) solta(k);
        return;
    }
    int a = l, b = l;
    while (a > 0 && ls[a].info.continua) a--;
    while (b + 1 < (int)ls.size() && ls[b + 1].info.continua) b++;
    for (int k = a; k <= b; k++) solta(k);
}

void Vista::descartarLonge(int a, int b) {
    for (int i = 0; i < (int)ls.size(); i++) if ((i < a || i > b) && ls[i].d) ls[i].d.reset();
    if (imagens.size() > 40) imagens.clear();
}

std::pair<int, int> Vista::tabelaDe(int l) const {
    auto e = [&](int k) { return ls[k].info.tipo == Tipo::Tabela || ls[k].info.tipo == Tipo::TabelaDelim; };
    int a = l, b = l;
    while (a > 0 && ls[a].info.nivel != 1 && e(a - 1)) a--;
    while (b + 1 < (int)ls.size() && e(b + 1) && ls[b + 1].info.nivel != 1) b++;
    return {a, b};
}

Str Vista::linguaDe(int l) const {
    while (l > 0 && ls[l].info.tipo == Tipo::Codigo) l--;
    if (ls[l].info.tipo != Tipo::CercaAbre) return L"";
    Vis s = Vis(t).substr(ls[l].ini, ls[l].len);
    size_t p = s.find_first_not_of(L"`~ \t", std::min((size_t)ls[l].info.prefixo, s.size()));
    if (p == Vis::npos) return L"";
    size_t f = s.find_first_of(L" \t{,\r", p);
    return minusculas(s.substr(p, f == Vis::npos ? Vis::npos : f - p));
}

// O parágrafo inteiro é analisado junto: negrito pode começar numa linha e acabar na outra.
const std::vector<Elem>& Vista::elems(int l, int cel) {
    int a, b;
    Str buf;
    if (cel >= 0) {
        Vis s = Vis(t).substr(contIni(l), ls[l].fim() - contIni(l));
        auto cs = celulas(s);
        if (cel >= (int)cs.size()) { cacheE.clear(); cacheA = -1; return cacheE; }
        a = contIni(l) + cs[cel].first;
        b = contIni(l) + cs[cel].second;
        buf = t.substr(a, b - a);
    } else {
        int i = l, j = l;
        while (i > 0 && ls[i].info.continua && l - i < 400) i--;
        while (j + 1 < (int)ls.size() && ls[j + 1].info.continua && j - l < 400) j++;
        a = ls[i].ini;
        b = ls[j].fim();
        if (a == cacheA && b == cacheB) return cacheE;
        buf = t.substr(a, b - a);
        for (int k = i; k <= j; k++) {
            int p = std::min(ls[k].len, ls[k].info.prefixo);
            for (int z = 0; z < p; z++) buf[ls[k].ini - a + z] = L' ';
        }
    }
    cacheE = analisar(buf, refs);
    for (auto& e : cacheE) { e.ini += a; e.abre += a; e.fecha += a; e.fim += a; }
    cacheA = cel >= 0 ? -1 : a;
    cacheB = b;
    return cacheE;
}

void Vista::segmento(Seg& s, const std::vector<Elem>& es, float w, const Str& fam, float tam, int peso, UINT c, float linha, int alinha, bool esconder) {
    std::vector<std::pair<int, int>> oc;
    if (esconder)
        for (auto& e : es) {
            if (e.fim <= s.ini || e.ini > s.fim) continue;
            if (revela && cursor >= e.ini && cursor <= e.fim && cursor >= s.ini - 1 && cursor <= s.fim + 1) continue;
            if (e.abre > e.ini) oc.push_back({e.ini, e.abre});
            if (e.fim > e.fecha) oc.push_back({e.fecha, e.fim});
        }
    std::sort(oc.begin(), oc.end());
    Str d;
    d.reserve(s.fim - s.ini);
    s.mapa.clear();
    size_t k = 0;
    for (int p = s.ini; p < s.fim; p++) {
        while (k < oc.size() && oc[k].second <= p) k++;
        if (k < oc.size() && oc[k].first <= p) { p = std::min(oc[k].second, s.fim) - 1; continue; }
        d += t[p] == L'\r' ? L' ' : t[p];
        s.mapa.push_back(p);
    }
    s.mapa.push_back(s.fim);
    auto f = G.formato(fam, tam, peso);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, linha, linha * .74f);
    f->SetIncrementalTabStop(tam * 2.2f);
    if (alinha) f->SetTextAlignment(alinha == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_TRAILING);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK);
    G.dw->CreateTextLayout(d.data(), (UINT32)d.size(), f, std::max(20.f, w), 1e6f, s.lay.put());
    if (!s.lay) { G.dw->CreateTextLayout(L"", 0, f, std::max(20.f, w), 1e6f, s.lay.put()); s.mapa.assign(1, s.fim); }
    s.lay->SetDrawingEffect(efeito(c), {0, (UINT32)d.size()});
    for (auto& e : es) {
        if (e.fim <= s.ini || e.ini >= s.fim) continue;
        int a = s.exib(e.abre), b = s.exib(e.fecha);
        DWRITE_TEXT_RANGE r{(UINT32)a, (UINT32)std::max(0, b - a)};
        if (r.length) {
            if (e.est & Negrito) s.lay->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r);
            if (e.est & Italico) s.lay->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r);
            if (e.est & Riscado) s.lay->SetStrikethrough(TRUE, r);
            if (e.est & CodigoI) { s.lay->SetFontFamilyName(G.fMono.c_str(), r); s.lay->SetFontSize(tam * .88f, r); s.codigos.push_back({a, b}); }
            if (e.est & HtmlI) { s.lay->SetFontFamilyName(G.fMono.c_str(), r); s.lay->SetFontSize(tam * .82f, r); s.lay->SetDrawingEffect(efeito(cor->fraca), r); }
            if (e.est & Link) { s.lay->SetUnderline(TRUE, r); s.lay->SetDrawingEffect(efeito(cor->lapis), r); }
            if (e.est & Imagem) { s.lay->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r); s.lay->SetDrawingEffect(efeito(cor->fraca), r); }
        }
        if (e.est & (Link | Imagem)) s.links.push_back(e);
        for (auto [x, y] : {std::pair{e.ini, e.abre}, std::pair{e.fecha, e.fim}}) {
            int xa = s.exib(x), xb = s.exib(y);
            if (xb > xa) s.lay->SetDrawingEffect(efeito(cor->fraca), {(UINT32)xa, (UINT32)(xb - xa)});
        }
    }
    DWRITE_TEXT_METRICS m{};
    s.lay->GetMetrics(&m);
    s.w = w;
    s.h = std::max(linha, m.height);
}

const Vista::Tab& Vista::tabela(int l) {
    auto [a, b] = tabelaDe(l);
    auto it = tabs.find(a);
    if (it != tabs.end()) return it->second;
    Tab T;
    float disp = colW - ls[a].info.citacao * 20 * zoom - ls[a].info.recuo * 26 * zoom;
    auto f = G.formato(G.fTexto, em() * .95f);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    std::vector<float> nat;
    size_t cols = 0;
    for (int k = a, vistos = 0; k <= b && vistos < 300; k++, vistos++) {
        Vis s = Vis(t).substr(contIni(k), ls[k].fim() - contIni(k));
        if (ls[k].info.tipo == Tipo::TabelaDelim) { T.al = alinhamentos(s); continue; }
        auto cs = celulas(s);
        if (k == a) cols = cs.size();
        nat.resize(cols, 0);
        for (size_t c = 0; c < cs.size() && c < cols; c++) {
            Com<IDWriteTextLayout> y;
            Str limpo;
            auto es = analisar(s.substr(cs[c].first, cs[c].second - cs[c].first), refs);
            int corte = 0;
            for (int p = cs[c].first; p < cs[c].second; p++) {
                bool oculto = false;
                for (auto& e : es) { int q = p - cs[c].first; if ((q >= e.ini && q < e.abre) || (q >= e.fecha && q < e.fim)) { oculto = true; break; } }
                if (!oculto && ++corte < 400) limpo += s[p];
            }
            G.dw->CreateTextLayout(limpo.data(), (UINT32)limpo.size(), f, 1e5f, 100, y.put());
            if (!y) continue;
            if (k == a) y->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {0, (UINT32)limpo.size()});
            DWRITE_TEXT_METRICS m{};
            y->GetMetrics(&m);
            nat[c] = std::max(nat[c], m.widthIncludingTrailingWhitespace + 30 * zoom);
        }
    }
    float soma = 0;
    for (float& x : nat) { x = std::max(x, 64 * zoom); soma += x; }
    if (soma > disp) {
        // Encolhe só as colunas largas: acha o teto comum que cabe.
        float lo = 0, hi = disp;
        for (int i = 0; i < 24; i++) { float m = (lo + hi) / 2, q = 0; for (float x : nat) q += std::min(x, m); (q > disp ? hi : lo) = m; }
        for (float& x : nat) x = std::min(x, lo);
    }
    T.w = nat;
    T.al.resize(cols, 0);
    return tabs[a] = T;
}

Com<ID2D1Bitmap> Vista::carregarImagem(ID2D1RenderTarget* rt, const Str& c) {
    Com<ID2D1Bitmap> r;
    if (!G.wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)G.wic.put()))) return r;
    Com<IWICBitmapDecoder> dec;
    Com<IWICBitmapFrameDecode> q;
    if (FAILED(G.wic->CreateDecoderFromFilename(c.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put())) || FAILED(dec->GetFrame(0, q.put()))) return r;
    UINT w = 0, h = 0;
    q->GetSize(&w, &h);
    if (!w || !h) return r;
    Com<IWICBitmapSource> src;
    q->QueryInterface(__uuidof(IWICBitmapSource), (void**)src.put());
    const UINT lim = 1800;
    if (w > lim || h > lim) {
        float k = std::min((float)lim / w, (float)lim / h);
        Com<IWICBitmapScaler> e;
        G.wic->CreateBitmapScaler(e.put());
        if (SUCCEEDED(e->Initialize(src, std::max(1u, UINT(w * k)), std::max(1u, UINT(h * k)), WICBitmapInterpolationModeFant))) e->QueryInterface(__uuidof(IWICBitmapSource), (void**)src.put());
    }
    Com<IWICFormatConverter> cv;
    G.wic->CreateFormatConverter(cv.put());
    if (FAILED(cv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return r;
    auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    rt->CreateBitmapFromWicBitmap(cv, &props, r.put());
    return r;
}

Str Vista::imagemDe(int l) {
    if (pasta.empty() || ls[l].info.tipo != Tipo::Texto) return L"";
    int a = contIni(l), b = contFim(l);
    while (b > a && t[b - 1] == L' ') b--;
    for (auto& e : elems(l)) {
        if (!(e.est & Imagem)) continue;
        bool sozinha = e.ini == a && e.fim == b;
        if (!sozinha) for (auto& k : cacheE) if ((k.est & Link) && k.ini == a && k.fim == b && k.abre == e.ini && k.fecha == e.fim) sozinha = true;
        if (!sozinha) return L"";
        Str u = e.url;
        if (u.find(L"://") != Str::npos && !u.starts_with(L"file:///")) return L"";
        if (u.starts_with(L"file:///")) u = u.substr(8);
        DWORD n = (DWORD)u.size() + 1;
        std::string b8 = utf8(u), dec;
        for (size_t i = 0; i < b8.size(); i++) {
            if (b8[i] == '%' && i + 2 < b8.size() && isxdigit((unsigned char)b8[i + 1]) && isxdigit((unsigned char)b8[i + 2])) { dec += (char)strtol(b8.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
            else dec += b8[i];
        }
        (void)n;
        u = largo(dec);
        for (auto& c : u) if (c == L'/') c = L'\\';
        if (u.starts_with(L"\\\\")) return L"";  // endereço de rede entregaria a credencial do Windows
        Str c = u.size() > 1 && u[1] == L':' ? u : pasta + L"\\" + u;
        if (existe(c)) return c;
        if (existe(pasta + L"\\imagens\\" + nomeDe(u))) return pasta + L"\\imagens\\" + nomeDe(u);
        return L"";
    }
    return L"";
}

float Vista::estimar(int l) {
    auto& L = ls[l];
    float e = em(), lin = e * 1.62f;
    if (bruto) return e * .88f * 1.6f * std::max(1.f, std::ceil(L.len * e * .52f / colW));
    float cols = std::ceil(std::max(1, L.len - L.info.prefixo) * e * .5f / std::max(80.f, colW));
    switch (L.info.tipo) {
    case Tipo::Vazia: return lin * .8f;
    case Tipo::Titulo: return e * 2.6f;
    case Tipo::Codigo: case Tipo::Recuado: return e * 1.35f * cols;
    case Tipo::TabelaDelim: case Tipo::Sublinhado: return 1;
    case Tipo::Tabela: return e * 2.5f;
    default: return lin * cols;
    }
}

Desenho& Vista::montar(int l) {
    auto& L = ls[l];
    if (L.d) return *L.d;
    L.d = std::make_unique<Desenho>();
    Desenho& D = *L.d;
    const Info& I = L.info;
    float e = em(), lin = e * 1.62f;
    D.ativa = revela && cursor >= L.ini && cursor <= L.fim();

    if (bruto) {
        Seg s;
        s.ini = L.ini;
        s.fim = L.fim();
        s.x = colX;
        UINT c = cor->tinta;
        int peso = 400;
        std::vector<Elem> nada;
        bool cod = I.tipo == Tipo::Codigo;
        if (I.tipo == Tipo::Titulo) { c = cor->lapis; peso = 700; }
        else if (I.tipo == Tipo::CercaAbre || I.tipo == Tipo::CercaFecha || I.tipo == Tipo::Regua || I.tipo == Tipo::TabelaDelim || I.tipo == Tipo::Sublinhado || I.tipo == Tipo::FrenteMarca || I.tipo == Tipo::Definicao || I.tipo == Tipo::Html) c = cor->fraca;
        segmento(s, nada, colW, G.fMono, e * .88f, peso, c, e * 1.42f, 0, false);
        if (I.prefixo && !cod && I.tipo != Tipo::Titulo) s.lay->SetDrawingEffect(efeito(cor->lapis), {0, (UINT32)std::min(I.prefixo, L.len)});
        if (I.tipo == Tipo::Texto || I.tipo == Tipo::Tabela) {
            for (auto& k : elems(l)) {
                int a = std::max(k.ini, L.ini), b = std::min(k.fim, L.fim());
                if (a >= b) continue;
                DWRITE_TEXT_RANGE r{(UINT32)(a - L.ini), (UINT32)(b - a)};
                if (k.est & Negrito) s.lay->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r);
                if (k.est & Italico) s.lay->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r);
                if (k.est & (Link | Imagem)) s.lay->SetDrawingEffect(efeito(cor->lapis), r);
                if (k.est & CodigoI) s.lay->SetDrawingEffect(efeito(cor->texto), r);
            }
        }
        if (cod) for (auto& r : realcar(Vis(t).substr(L.ini, L.len), linguaDe(l), I.comentario)) {
            UINT cs[] = {cor->palavra, cor->texto, cor->numero, cor->fraca, cor->nome};
            s.lay->SetDrawingEffect(efeito(cs[(int)r.cor]), {(UINT32)r.ini, (UINT32)(r.fim - r.ini)});
        }
        L.h = s.h;
        D.segs.push_back(std::move(s));
        return D;
    }

    float x = colX + I.citacao * 20 * zoom + I.recuo * 26 * zoom, w = colX + colW - x;
    Seg s;
    s.ini = contIni(l);
    s.fim = contFim(l);
    s.x = x;
    static const std::vector<Elem> nada;
    auto simples = [&](const Str& fam, float tam, UINT c, float alt, float padX = 0, float topo = 0, float base = 0) {
        s.x += padX;
        s.y = topo;
        segmento(s, nada, w - padX * 2, fam, tam, 400, c, alt, 0, false);
        L.h = s.h + topo + base;
        D.segs.push_back(std::move(s));
    };
    switch (I.tipo) {
    case Tipo::Vazia: simples(G.fTexto, e, cor->tinta, lin * .8f); break;
    case Tipo::Titulo: {
        static const float tams[] = {2.1f, 1.5f, 1.22f, 1.f, 1.f, 1.f}, topos[] = {.5f, 1.4f, 1.f, .7f, .6f, .6f};
        int k = std::clamp(I.nivel - 1, 0, 5);
        float tam = e * tams[k];
        s.y = l == 0 || I.continua ? 0 : e * topos[k];
        segmento(s, elems(l), w, G.fTitulo, tam, 700, k > 3 ? cor->fraca : cor->tinta, tam * (k == 0 ? 1.22f : 1.36f), 0, true);
        L.h = s.y + s.h + e * .25f;
        D.segs.push_back(std::move(s));
        break;
    }
    case Tipo::Sublinhado: case Tipo::TabelaDelim:
        if (D.ativa && I.tipo == Tipo::Sublinhado) simples(G.fMono, e * .8f, cor->fraca, e * 1.2f);
        else L.h = I.tipo == Tipo::Sublinhado ? 2 * zoom : 0;
        break;
    case Tipo::Regua:
        if (D.ativa) simples(G.fMono, e * .88f, cor->fraca, lin);
        else { L.h = lin; s.lay.solta(); }
        break;
    case Tipo::CercaAbre: case Tipo::CercaFecha: {
        bool abre = I.tipo == Tipo::CercaAbre;
        if (D.ativa) simples(G.fMono, e * .82f, cor->fraca, e * 1.5f, 16 * zoom, abre ? 4 * zoom : 0);
        else if (abre && !linguaDe(l).empty()) {
            size_t p = t.find_first_not_of(L"`~ \t", s.ini);
            if (p != Str::npos && (int)p < s.fim) s.ini = (int)p;
            simples(G.fTexto, e * .76f, cor->fraca, e * 1.4f, 16 * zoom, 5 * zoom);
        } else L.h = e * .7f;
        break;
    }
    case Tipo::Codigo: case Tipo::Recuado: {
        simples(G.fMono, e * .83f, cor->tinta, e * 1.35f, 16 * zoom);
        if (I.tipo == Tipo::Codigo) {
            auto& q = D.segs[0];
            for (auto& r : realcar(Vis(t).substr(q.ini, q.fim - q.ini), linguaDe(l), I.comentario)) {
                UINT cs[] = {cor->palavra, cor->texto, cor->numero, cor->fraca, cor->nome};
                q.lay->SetDrawingEffect(efeito(cs[(int)r.cor]), {(UINT32)r.ini, (UINT32)(r.fim - r.ini)});
            }
        }
        break;
    }
    case Tipo::Frente: case Tipo::FrenteMarca: simples(G.fMono, e * .8f, cor->fraca, e * 1.3f, 16 * zoom); break;
    case Tipo::Html: simples(G.fMono, e * .8f, cor->fraca, e * 1.35f); break;
    case Tipo::Definicao: simples(G.fTexto, e * .85f, cor->fraca, e * 1.4f); break;
    case Tipo::Tabela: {
        Tab T = tabela(l);
        Vis linha = Vis(t).substr(s.ini, L.fim() - s.ini);
        auto cs = celulas(linha);
        float px = x, alt = 0, pad = 9 * zoom;
        for (size_t c = 0; c < T.w.size(); c++) {
            if (c < cs.size()) {
                Seg q;
                q.ini = s.ini + cs[c].first;
                q.fim = s.ini + cs[c].second;
                q.x = px + 14 * zoom;
                q.y = pad;
                segmento(q, elems(l, (int)c), T.w[c] - 28 * zoom, G.fTexto, e * .95f, I.nivel ? 700 : 400, cor->tinta, e * 1.5f, T.al[c], true);
                alt = std::max(alt, q.h);
                D.segs.push_back(std::move(q));
            }
            px += T.w[c];
        }
        L.h = alt + pad * 2;
        break;
    }
    case Tipo::Texto: {
        Str arq = imagemDe(l);
        if (!arq.empty()) {
            auto it = imagens.find(arq);
            if (it == imagens.end()) it = imagens.emplace(arq, carregarImagem(rt, arq)).first;
            D.img = it->second;
        }
        float topo = 0;
        if (D.img) {
            auto z = D.img->GetSize();
            float k = std::min({1.f, w / (z.width * zoom), imgMax / (z.height * zoom)}) * zoom;
            D.imgR = {x, 6 * zoom, x + z.width * k, 6 * zoom + z.height * k};
            topo = D.imgR.bottom + 6 * zoom;
            if (!D.ativa) { L.h = topo; break; }
        }
        UINT c = I.citacao ? cor->fraca : cor->tinta;
        s.y = topo;
        segmento(s, elems(l), w, G.fTexto, e, 400, c, lin, 0, true);
        L.h = topo + s.h;
        if (I.marca == Marca::Feita && s.n()) s.lay->SetDrawingEffect(efeito(cor->fraca), {0, (UINT32)s.n()});
        D.segs.push_back(std::move(s));
        break;
    }
    }
    return D;
}

static void retangulos(IDWriteTextLayout* l, int a, int b, float x, float y, const std::function<void(D2D1_RECT_F)>& f) {
    if (b <= a) return;
    DWRITE_HIT_TEST_METRICS m[64];
    std::vector<DWRITE_HIT_TEST_METRICS> v;
    UINT32 n = 0;
    auto* p = m;
    HRESULT h = l->HitTestTextRange(a, b - a, x, y, m, 64, &n);
    if (h == E_NOT_SUFFICIENT_BUFFER) { v.resize(n); p = v.data(); if (FAILED(l->HitTestTextRange(a, b - a, x, y, p, n, &n))) return; }
    else if (FAILED(h)) return;
    for (UINT32 i = 0; i < n; i++) f({p[i].left, p[i].top, p[i].left + p[i].width, p[i].top + p[i].height});
}

void Vista::desenhar(int l, float y, const Selecao& sel, const std::vector<Selecao>& ach, int achAtual) {
    Desenho& D = montar(l);
    auto& L = ls[l];
    const Info& I = L.info;
    float e = em(), lin = e * 1.62f, z = zoom;
    if (!bruto) {
        for (int k = 0; k < I.citacao; k++) { float qx = colX + k * 20 * z; rt->FillRectangle({qx, y, qx + 3 * z, y + L.h}, pincel(cor->lapis)); }
        float x = colX + I.citacao * 20 * z + I.recuo * 26 * z, dir = colX + colW;
        bool painel = I.tipo == Tipo::Codigo || I.tipo == Tipo::CercaAbre || I.tipo == Tipo::CercaFecha || I.tipo == Tipo::Recuado || I.tipo == Tipo::Frente || I.tipo == Tipo::FrenteMarca;
        if (painel) rt->FillRectangle({x, y, dir, y + L.h + .6f}, pincel(cor->mesa));
        if (I.tipo == Tipo::Regua && !D.ativa) rt->FillRectangle({x, std::round(y + L.h / 2), dir, std::round(y + L.h / 2) + std::max(1.f, z)}, pincel(cor->linha));
        if (I.tipo == Tipo::Titulo && margem && !I.continua && !D.segs.empty() && !I.citacao && !I.recuo) {
            auto f = G.formato(G.fMono, e * .8f, 500);
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            Str m(I.nivel, L'#');
            DWRITE_LINE_METRICS lm[1];
            UINT32 n = 0;
            float base = D.segs[0].h * .74f;
            if (D.segs[0].lay->GetLineMetrics(lm, 1, &n) != E_NOT_SUFFICIENT_BUFFER && n) base = lm[0].baseline;
            else base = e * (I.nivel == 1 ? 2.1f * 1.22f : I.nivel == 2 ? 1.5f * 1.36f : 1.22f * 1.36f) * .74f;
            float by = y + D.segs[0].y + base;
            f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, e, e * .8f);
            rt->DrawText(m.c_str(), (UINT32)m.size(), f, {colX - 72 * z, by - e * .8f, colX - 12 * z, by + e}, pincel(cor->lapis, .75f));
        }
        if (I.marca != Marca::Nada) {
            float topo = D.img ? D.imgR.top : 0, cx = x - 14 * z, cy = y + topo + lin * .53f;
            if (I.marca == Marca::Ponto) {
                if (I.recuo % 2) rt->FillEllipse({{cx, cy}, 2.6f * z, 2.6f * z}, pincel(cor->fraca));
                else rt->DrawEllipse({{cx, cy}, 2.6f * z, 2.6f * z}, pincel(cor->fraca), 1.1f * z);
            } else if (I.marca == Marca::Numero) {
                int a = L.ini + I.marcaIni, b = a;
                while (b < L.fim() && t[b] != L' ' && t[b] != L'\t') b++;
                auto f = G.formato(G.fTexto, e);
                f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lin, lin * .74f);
                rt->DrawText(t.data() + a, b - a, f, {x - 60 * z, y + topo, x - 7 * z, y + topo + lin}, pincel(cor->fraca));
            } else {
                float q = 7.5f * z;
                D2D1_ROUNDED_RECT r{{cx - q - 2 * z, cy - q, cx + q - 2 * z, cy + q}, 3 * z, 3 * z};
                if (I.marca == Marca::Feita) {
                    rt->FillRoundedRectangle(r, pincel(cor->lapis));
                    float ox = cx - 2 * z;
                    rt->DrawLine({ox - 3.8f * z, cy + .2f * z}, {ox - 1.1f * z, cy + 3 * z}, pincel(cor->papel), 1.8f * z);
                    rt->DrawLine({ox - 1.1f * z, cy + 3 * z}, {ox + 4 * z, cy - 3 * z}, pincel(cor->papel), 1.8f * z);
                } else rt->DrawRoundedRectangle(r, pincel(cor->fraca), 1.4f * z);
            }
        }
        if (I.tipo == Tipo::Tabela) {
            const Tab& T = tabela(l);
            float px = x, soma = 0, g = std::max(1.f, std::floor(z));
            for (float w : T.w) soma += w;
            if (I.nivel) { rt->FillRectangle({x, y, x + soma, y + L.h}, pincel(cor->mesa, .6f)); rt->FillRectangle({x, y, x + soma, y + g}, pincel(cor->linha)); }
            rt->FillRectangle({x, y + L.h - g, x + soma, y + L.h}, pincel(cor->linha));
            for (size_t c = 0; c <= T.w.size(); c++) { rt->FillRectangle({px, y, px + g, y + L.h}, pincel(cor->linha)); if (c < T.w.size()) px += T.w[c]; }
        }
        if (D.img) {
            D2D1_RECT_F r{D.imgR.left, y + D.imgR.top, D.imgR.right, y + D.imgR.bottom};
            rt->DrawBitmap(D.img, r, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            if (sel.a < sel.b && sel.a <= L.ini && sel.b >= L.fim()) rt->FillRectangle(r, pincel(cor->lapis, .3f));
        }
    }
    for (auto& s : D.segs) {
        if (!s.lay) continue;
        for (auto [a, b] : s.codigos) retangulos(s.lay, a, b, s.x, y + s.y, [&](D2D1_RECT_F r) {
            float m = (r.bottom - r.top - e * 1.25f) / 2;
            rt->FillRoundedRectangle({{r.left - 2.5f * z, r.top + m, r.right + 2.5f * z, r.bottom - m}, 4 * z, 4 * z}, pincel(cor->linha, .5f));
        });
        auto it = std::lower_bound(ach.begin(), ach.end(), s.ini, [](const Selecao& q, int p) { return q.b <= p; });
        for (; it != ach.end() && it->a < s.fim; ++it) {
            bool at = int(it - ach.begin()) == achAtual;
            retangulos(s.lay, s.exib(it->a), s.exib(it->b), s.x, y + s.y, [&](D2D1_RECT_F r) { rt->FillRectangle(r, pincel(at ? cor->achadoAtual : cor->achado)); });
        }
        if (sel.a < sel.b && sel.a <= s.fim && sel.b >= s.ini) {
            int a = s.exib(std::max(sel.a, s.ini)), b = s.exib(std::min(sel.b, s.fim));
            retangulos(s.lay, a, b, s.x, y + s.y, [&](D2D1_RECT_F r) { rt->FillRectangle({r.left, r.top, r.right, r.bottom + .5f}, pincel(cor->lapis, .26f)); });
            if (sel.b > L.fim() && I.tipo != Tipo::Tabela) {
                float cx, cy;
                DWRITE_HIT_TEST_METRICS m{};
                s.lay->HitTestTextPosition(s.n(), FALSE, &cx, &cy, &m);
                rt->FillRectangle({s.x + cx, y + s.y + cy, s.x + cx + 6 * z, y + s.y + cy + m.height}, pincel(cor->lapis, .26f));
            }
        }
        rt->DrawTextLayout({s.x, y + s.y}, s.lay, pincel(cor->tinta), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        for (auto [a, b] : D.erros) {
            if (a < s.ini || b > s.fim) continue;
            retangulos(s.lay, s.exib(a), s.exib(b), s.x, y + s.y, [&](D2D1_RECT_F r) {
                float by = r.top + (r.bottom - r.top) * .74f + 3 * z;
                for (float px = r.left; px + 2 * z <= r.right; px += 4 * z) {
                    rt->DrawLine({px, by + 1.5f * z}, {px + 2 * z, by}, pincel(cor->erro), z);
                    rt->DrawLine({px + 2 * z, by}, {px + 4 * z, by + 1.5f * z}, pincel(cor->erro), z);
                }
            });
        }
    }
}
