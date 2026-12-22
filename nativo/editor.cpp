#include "editor.h"
#include <cmath>
#include <imm.h>
#include <shellapi.h>
#include <uxtheme.h>

static bool alfa(wchar_t c) { return IsCharAlphaNumericW(c) || c == L'_' || (c >= 0xD800 && c < 0xE000); }
static bool esp(wchar_t c) { return c == L' ' || c == L'\t'; }
static bool junta(wchar_t c) { return (c >= 0xDC00 && c < 0xE000) || c == 0x200D || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0x300 && c < 0x370) || c == 0x20E3; }

bool Editor::criar(HWND pai) {
    static bool reg = [] {
        WNDCLASSW c{};
        c.style = CS_DBLCLKS;
        c.lpfnWndProc = proc;
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = L"LaudaEditor";
        return RegisterClassW(&c) != 0;
    }();
    (void)reg;
    CreateWindowExW(WS_EX_ACCEPTFILES, L"LaudaEditor", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP, 0, 0, 10, 10, pai, nullptr, GetModuleHandleW(nullptr), this);
    if (!h) return false;
    definirTexto(L"");
    return true;
}

LRESULT CALLBACK Editor::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto e = (Editor*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        e = (Editor*)((CREATESTRUCTW*)l)->lpCreateParams;
        e->h = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)e);
    }
    return e ? e->msg(m, w, l) : DefWindowProcW(h, m, w, l);
}

void Editor::tema(bool esc) {
    escuro = esc;
    cor = &coresDe(esc);
    SetWindowTheme(h, esc ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    invalidarTudo();
    redesenhar();
}

void Editor::ajustarEscala(float z) { zUser = z; geometria(); }

void Editor::geometria() {
    RECT r;
    GetClientRect(h, &r);
    W = r.right;
    H = r.bottom;
    float z = zUser * GetDpiForWindow(h) / 96.f;
    float cw, cx;
    if (bruto) { cx = 28 * z; cw = std::max(80.f, W - 56 * z); }
    else {
        float esq = W < 760 * z ? 54 * z : 72 * z, dir = W < 760 * z ? 24 * z : 40 * z;
        cw = std::clamp(W - esq - dir, 80.f, 690 * z);
        cx = std::max(esq, (W - cw) / 2);
    }
    cx = std::floor(cx);
    cw = std::floor(cw);
    if (z != zoom || cw != colW || cx != colX) { zoom = z; colW = cw; colX = cx; invalidarTudo(); }
    redesenhar();
}

bool Editor::alvo() {
    if (rt) return true;
    Com<ID2D1HwndRenderTarget> r;
    auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    if (FAILED(G.d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(h, D2D1::SizeU(std::max(1, W), std::max(1, H)), D2D1_PRESENT_OPTIONS_IMMEDIATELY), r.put()))) return false;
    r->QueryInterface(__uuidof(ID2D1RenderTarget), (void**)rt.put());
    return true;
}

void Editor::carregar(Str texto, bool manter) {
    int l = ti;
    float o = off;
    alvo();
    definirTexto(std::move(texto));
    desf.clear();
    refa.clear();
    if (manter) { cursor = anc = ajustar(std::min(cursor, (int)t.size())); ti = std::min(l, (int)ls.size() - 1); off = o; }
    else { cursor = anc = 0; cursor = anc = ajustar(0); ti = 0; off = -padTopo(); }
    invalidarTudo();
    refazerBusca();
    normalizar();
    redesenhar();
}

void Editor::modoBruto(bool b) {
    if (b == bruto) return;
    int l = ti;
    bruto = b;
    invalidarTudo();
    geometria();
    ti = l;
    off = l ? 0 : -padTopo();
    cursor = anc = ajustar(cursor);
    normalizar();
    mostrarCursor();
    redesenhar();
}

// ---------------------------------------------------------------- rolagem

void Editor::normalizar() {
    alvo();
    ti = std::clamp(ti, 0, (int)ls.size() - 1);
    int n = (int)ls.size();
    for (int volta = 0; volta < 2; volta++) {
        while (off < 0 && ti > 0) { ti--; montar(ti); off += ls[ti].h; }
        while (ti + 1 < n) { montar(ti); if (off < ls[ti].h) break; off -= ls[ti].h; ti++; }
        if (ti == 0) off = std::max(off, -padTopo());
        if (volta) break;
        float y = -off, lim = H * .65f;
        int k = ti;
        for (; k < n && y <= lim; k++) { montar(k); y += ls[k].h; }
        if (k < n || y > lim) break;
        off -= lim - y;
    }
}

void Editor::rolar(float dy) { off += dy; normalizar(); redesenhar(); }

void Editor::barra() {
    double tot = padTopo() + H * .35, pos = padTopo() + off;
    for (int i = 0; i < (int)ls.size(); i++) { float a = altura(i); tot += a; if (i < ti) pos += a; }
    SCROLLINFO s{sizeof s, SIF_ALL | SIF_DISABLENOSCROLL, 0, (int)tot, (UINT)H, (int)pos, 0};
    SetScrollInfo(h, SB_VERT, &s, TRUE);
}

bool Editor::yDe(int l, float& y) {
    y = -off;
    if (l < ti) { y = -1e9f; return false; }
    for (int k = ti; k < l; k++) { montar(k); y += ls[k].h; if (y > H * 2) { y = 1e9f; return false; } }
    return true;
}

void Editor::mostrarCursor() {
    if (!H) return;
    Loc c = localizar(cursor);
    float y, m = std::min(40 * zoom, H * .15f);
    if (yDe(c.l, y)) {
        if (y + c.y < m) off -= m - (y + c.y);
        else if (y + c.y + c.h > H - m) off += y + c.y + c.h - (H - m);
        else { redesenhar(); return; }
    } else if (y < 0) {
        float d = 0;
        int k = ti;
        for (; k > c.l && d < H; k--) { montar(k - 1); d += ls[k - 1].h; }
        ti = c.l;
        off = c.y - (d < H ? m : H * .35f);
    } else { ti = c.l; off = c.y - H * .35f; }
    normalizar();
    redesenhar();
}

void Editor::irPara(int pos, bool noTopo) {
    int antes = cursor;
    cursor = anc = ajustar(pos);
    invalidar(linhaDe(std::min(antes, (int)t.size())));
    invalidar(linhaDe(cursor));
    if (noTopo) { ti = linhaDe(cursor); off = -16 * zoom; normalizar(); }
    else mostrarCursor();
    redesenhar();
    if (aoMover) aoMover();
}

void Editor::pintar() {
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    if (alvo() && cor) {
        normalizar();
        rt->BeginDraw();
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        rt->Clear(corF(cor->papel));
        float y = -off;
        int i = ti;
        Selecao s = sel();
        for (; i < (int)ls.size() && y < H; i++) { desenhar(i, y, s, achados, achadoAtual); y += ls[i].h; }
        if (t.empty() && !bruto) {
            auto f = G.formato(G.fTexto, em());
            Vis d = L"Escreva aqui ou abra um arquivo com Ctrl+O";
            f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, em() * 1.3f, em() * 1.3f * .74f);
            rt->DrawText(d.data(), (UINT32)d.size(), f, {colX, -off, colX + colW, -off + 80 * zoom}, pincel(cor->fraca));
        }
        if (foco && pisca) {
            Loc c = localizar(cursor);
            float cy;
            if (yDe(c.l, cy) && cy < H) {
                float w = std::max(1.f, std::round(1.4f * zoom)), x = std::round(c.x), a = c.h * .08f;
                rt->FillRectangle({x, cy + c.y + a, x + w, cy + c.y + c.h - a}, pincel(cor->tinta));
            }
        }
        if (rt->EndDraw() == D2DERR_RECREATE_TARGET) { soltarAlvo(); redesenhar(); }
        descartarLonge(ti - 150, i + 150);
        barra();
        SetTimer(h, 2, 350, nullptr);
    }
    EndPaint(h, &ps);
}

// ---------------------------------------------------------------- posições

Editor::Loc Editor::localizar(int p) {
    Loc c;
    c.l = linhaDe(p);
    Desenho& D = montar(c.l);
    if (D.segs.empty()) { c.x = colX; c.h = std::max(ls[c.l].h, 4 * zoom); return c; }
    c.s = 0;
    for (int k = 0; k < (int)D.segs.size(); k++) if (D.segs[k].ini <= p) c.s = k;
    auto& s = D.segs[c.s];
    c.i = s.exib(p);
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    s.lay->HitTestTextPosition(c.i, FALSE, &x, &y, &m);
    c.x = s.x + x;
    c.y = s.y + y;
    c.h = m.height;
    return c;
}

int Editor::ajustar(int p) {
    p = std::clamp(p, 0, (int)t.size());
    int l = linhaDe(p);
    if (!navegavel(l)) { l = std::max(0, l - 1); p = ls[l].fim(); }
    if (bruto) return p;
    if (ls[l].info.tipo == Tipo::Tabela) {
        auto& D = montar(l);
        if (D.segs.empty()) return contIni(l);
        int melhor = D.segs[0].ini, dist = 1 << 30;
        for (auto& s : D.segs) {
            int q = std::clamp(p, s.ini, s.fim), d = std::abs(q - p);
            if (d < dist) { dist = d; melhor = q; }
        }
        return melhor;
    }
    return std::clamp(p, contIni(l), contFim(l));
}

int Editor::noSegmento(const Seg& s, float x, float y) {
    BOOL dep = FALSE, den = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    s.lay->HitTestPoint(x - s.x, y, &dep, &den, &m);
    int i = std::clamp((int)(m.textPosition + (dep ? m.length : 0)), 0, s.n());
    return s.mapa[i];
}

static const Seg* segEm(const Desenho& D, float x) {
    const Seg* r = nullptr;
    float d = 1e9f;
    for (auto& s : D.segs) {
        float q = x < s.x ? s.x - x : x > s.x + s.w ? x - s.x - s.w : 0;
        if (q < d) { d = q; r = &s; }
    }
    return r;
}

int Editor::doPonto(float x, float y) {
    float yy = -off;
    int l = ti, n = (int)ls.size();
    if (y < yy && ti > 0) { while (l > 0 && y < yy) { l--; montar(l); yy -= ls[l].h; } }
    else for (; l < n - 1; l++) { montar(l); if (y < yy + ls[l].h) break; yy += ls[l].h; }
    if (!navegavel(l)) l++;
    l = std::min(l, n - 1);
    auto& D = montar(l);
    const Seg* s = segEm(D, x);
    if (!s) return contIni(l);
    return noSegmento(*s, x, std::clamp(y - yy - s->y, 0.f, s->h - 1));
}

int Editor::esquerda(int p) {
    Loc c = localizar(p);
    auto& D = *ls[c.l].d;
    if (c.s >= 0 && c.i > 0) {
        auto& s = D.segs[c.s];
        int i = c.i - 1;
        while (i > 0 && (junta(t[s.mapa[i]]) || t[s.mapa[i] - 1] == 0x200D)) i--;
        return s.mapa[i];
    }
    if (c.s > 0) return D.segs[c.s - 1].fim;
    for (int l = c.l - 1; l >= 0; l--) if (navegavel(l)) return ajustar(ls[l].fim());
    return p;
}

int Editor::direita(int p) {
    Loc c = localizar(p);
    auto& D = *ls[c.l].d;
    if (c.s >= 0 && c.i < D.segs[c.s].n()) {
        auto& s = D.segs[c.s];
        int i = c.i + 1;
        while (i < s.n() && (junta(t[s.mapa[i]]) || t[s.mapa[i] - 1] == 0x200D)) i++;
        return s.mapa[i];
    }
    if (c.s >= 0 && c.s + 1 < (int)D.segs.size()) return D.segs[c.s + 1].ini;
    for (int l = c.l + 1; l < (int)ls.size(); l++) if (navegavel(l)) return ajustar(ls[l].ini);
    return p;
}

int Editor::vertical(int p, int dir, float passo) {
    Loc c = localizar(p);
    if (querX < 0) querX = c.x;
    float resto = passo;
    int l = c.l;
    float y = c.y + c.h / 2;
    for (;;) {
        auto& D = montar(l);
        const Seg* s = l == c.l && c.s >= 0 ? &D.segs[c.s] : segEm(D, querX);
        if (s) {
            float ny = y + dir * resto;
            if (ny >= s->y && ny < s->y + s->h) return noSegmento(*s, querX, ny - s->y);
            resto -= dir > 0 ? s->y + s->h - y : y - s->y;
            resto = std::max(resto, 0.f);
        }
        int k = l + dir;
        while (k >= 0 && k < (int)ls.size() && !navegavel(k)) k += dir;
        if (k < 0) return ajustar(0);
        if (k >= (int)ls.size()) return ajustar((int)t.size());
        l = k;
        auto& E = montar(l);
        const Seg* q = segEm(E, querX);
        if (!q) { if (passo < H * .4f) return ajustar(dir > 0 ? ls[l].ini : ls[l].fim()); continue; }
        y = dir > 0 ? q->y : q->y + q->h - 1;
        if (passo < H * .4f) return noSegmento(*q, querX, y + dir * 2 - q->y);
    }
}

int Editor::ladoVisual(int p, bool fim) {
    Loc c = localizar(p);
    if (c.s < 0) return fim ? contFim(c.l) : contIni(c.l);
    auto& s = ls[c.l].d->segs[c.s];
    if (fim && s.h - (c.y - s.y) <= c.h * 1.5f) return s.fim;
    int r = noSegmento(s, fim ? 1e6f : -1e6f, c.y - s.y + c.h / 2);
    if (fim && r > p && r > s.ini && t[r - 1] == L' ') r--;
    return r;
}

int Editor::palavra(int p, int dir) {
    int n = (int)t.size();
    if (dir < 0) {
        if (p == contIni(linhaDe(p))) return esquerda(p);
        while (p > 0 && esp(t[p - 1])) p--;
        if (p > 0 && t[p - 1] != L'\n') { bool a = alfa(t[p - 1]); while (p > 0 && t[p - 1] != L'\n' && !esp(t[p - 1]) && alfa(t[p - 1]) == a) p--; }
    } else {
        if (p >= contFim(linhaDe(p))) return direita(p);
        bool a = alfa(t[p]);
        if (!esp(t[p])) while (p < n && t[p] != L'\n' && !esp(t[p]) && alfa(t[p]) == a) p++;
        while (p < n && esp(t[p])) p++;
    }
    return ajustar(p);
}

Selecao Editor::palavraEm(int p) {
    int l = linhaDe(p), a = p, b = p, i = contIni(l), f = contFim(l);
    if (a == f && a > i) a = b = a - 1;
    if (a >= f) return {p, p};
    bool k = alfa(t[a]);
    if (!k && a > i && alfa(t[a - 1]) && a == p) { a--; b--; k = true; }
    if (esp(t[a])) return {a, a + 1};
    while (a > i && !esp(t[a - 1]) && (alfa(t[a - 1]) == k)) a--;
    while (b < f && !esp(t[b]) && (alfa(t[b]) == k)) b++;
    return {a, b};
}

void Editor::mover(int p, bool estende, bool guardaX) {
    p = ajustar(p);
    int la = linhaDe(cursor), lb = linhaDe(p);
    cursor = p;
    if (!estende) anc = p;
    if (!guardaX) querX = -1;
    if (revela && !arrasta) { invalidar(la); if (lb != la) invalidar(lb); }
    pisca = true;
    if (foco) SetTimer(h, 1, GetCaretBlinkTime() == INFINITE ? 1000000 : GetCaretBlinkTime(), nullptr);
    if (!desf.empty()) desf.back().digita = false;
    mostrarCursor();
    if (aoMover) aoMover();
}

// ---------------------------------------------------------------- edição

void Editor::editar(int a, int b, Vis novo, bool digita) {
    Ed* u = desf.empty() ? nullptr : &desf.back();
    if (digita && a == b && u && u->digita && u->pos + (int)u->pos1.size() == a && !(novo[0] != L' ' && !u->pos1.empty() && u->pos1.back() == L' ')) u->pos1 += novo;
    else desf.push_back({a, t.substr(a, b - a), Str(novo), cursor, anc, 0, 0, grupo, digita});
    refa.clear();
    trocar(a, b, novo);
    ti = std::min(ti, (int)ls.size() - 1);
    int fim = a + (int)novo.size();
    auto move = [&](int p) { return p <= a ? p : p >= b ? p + (int)novo.size() - (b - a) : fim; };
    cursor = move(cursor);
    anc = move(anc);
}

void Editor::depois(int cur, int a) {
    int antes = std::min(cursor, (int)t.size());
    cursor = std::clamp(cur, 0, (int)t.size());
    invalidar(linhaDe(antes));
    invalidar(linhaDe(cursor));
    cursor = ajustar(cursor);
    anc = a < 0 ? cursor : std::clamp(a, 0, (int)t.size());
    if (!desf.empty()) { desf.back().cur1 = cursor; desf.back().anc1 = anc; }
    querX = -1;
    pisca = true;
    refazerBusca();
    mostrarCursor();
    if (aoMudar) aoMudar();
    if (aoMover) aoMover();
}

void Editor::desfazer(bool refaz) {
    auto &de = refaz ? refa : desf, &pa = refaz ? desf : refa;
    if (de.empty()) return;
    int g = de.back().grupo, c = 0, a = 0;
    while (!de.empty() && de.back().grupo == g) {
        Ed e = std::move(de.back());
        de.pop_back();
        if (refaz) { trocar(e.pos, e.pos + (int)e.tirou.size(), e.pos1); c = e.cur1; a = e.anc1; }
        else { trocar(e.pos, e.pos + (int)e.pos1.size(), e.tirou); c = e.cur; a = e.anc; }
        e.digita = false;
        pa.push_back(std::move(e));
    }
    ti = std::min(ti, (int)ls.size() - 1);
    int antes = std::min(cursor, (int)t.size());
    cursor = std::min(c, (int)t.size());
    anc = std::min(a, (int)t.size());
    invalidar(linhaDe(antes));
    invalidar(linhaDe(cursor));
    querX = -1;
    refazerBusca();
    mostrarCursor();
    if (aoMudar) aoMudar();
    if (aoMover) aoMover();
}

int Editor::celulaDe(int l, int p) {
    if (bruto || ls[l].info.tipo != Tipo::Tabela) return -1;
    auto& D = montar(l);
    int r = 0;
    for (int k = 0; k < (int)D.segs.size(); k++) if (D.segs[k].ini <= p) r = k;
    return r;
}

void Editor::apagarSelecao() {
    Selecao s = sel();
    if (s.a == s.b) return;
    int la = linhaDe(s.a), lb = linhaDe(s.b);
    if (!bruto && ls[la].info.tipo == Tipo::Tabela && ls[lb].info.tipo == Tipo::Tabela && tabelaDe(la) == tabelaDe(lb) && (la != lb || celulaDe(la, s.a) != celulaDe(lb, s.b))) {
        auto [ta, tb] = tabelaDe(la);
        if (!(la == ta && lb == tb && s.a <= montar(la).segs.front().ini && s.b >= montar(lb).segs.back().fim)) {
            // Dentro da tabela só o conteúdo sai; as divisórias ficam.
            for (int l = lb; l >= la; l--) {
                if (ls[l].info.tipo != Tipo::Tabela) continue;
                std::vector<Selecao> v;
                for (auto& q : montar(l).segs) { int a = std::max(q.ini, s.a), b = std::min(q.fim, s.b); if (a < b) v.push_back({a, b}); }
                for (size_t k = v.size(); k--;) editar(v[k].a, v[k].b, L"");
            }
            cursor = anc = s.a;
            return;
        }
        s.a = ls[la].ini;
        s.b = ls[lb].fim();
    }
    if (!bruto && s.a == contIni(la) && la != lb && s.b == contFim(lb)) s.a = ls[la].ini;
    editar(s.a, s.b, L"");
    cursor = anc = s.a;
}

void Editor::inserir(Vis s, bool digita) {
    if (!digita || temSel()) grupo++;
    else if (desf.empty() || !desf.back().digita || desf.back().pos + (int)desf.back().pos1.size() != cursor || (s[0] != L' ' && !desf.back().pos1.empty() && desf.back().pos1.back() == L' ')) grupo++;
    apagarSelecao();
    Str q(s);
    if (celulaDe(linhaDe(cursor), cursor) >= 0) {
        Str z;
        for (wchar_t c : q) { if (c == L'\n') z += L' '; else { if (c == L'|') z += L'\\'; z += c; } }
        q = z;
    }
    int p = cursor;
    editar(p, p, q, digita);
    depois(p + (int)q.size());
}

void Editor::apagar(bool frente, bool pal) {
    grupo++;
    if (temSel()) { apagarSelecao(); depois(cursor); return; }
    int p = cursor, l = linhaDe(p);
    const Info I = ls[l].info;
    int cel = celulaDe(l, p);
    if (frente) {
        if (cel >= 0) { auto& s = montar(l).segs[cel]; if (p >= s.fim) return; }
        else if (p >= contFim(l)) {
            if (l + 1 >= (int)ls.size() || (!bruto && ls[l + 1].info.tipo == Tipo::Tabela)) return;
            int fim = contIni(l + 1);
            if (!bruto && ls[l + 1].len == 0 && l + 2 < (int)ls.size() && ls[l + 2].info.tipo == Tipo::Texto && ls[l].len) fim = contIni(l + 2);
            editar(ls[l].fim(), fim, L"");
            depois(p);
            return;
        }
        int q = pal ? palavra(p, 1) : direita(p);
        if (q > p) { editar(p, q, L""); depois(p); }
        return;
    }
    if (cel >= 0) { if (p <= montar(l).segs[cel].ini) return; }
    else if (!bruto && p <= contIni(l) && ls[l].info.prefixo && I.tipo != Tipo::Vazia && I.tipo != Tipo::Codigo) {
        int a = ls[l].ini + (I.marca != Marca::Nada ? I.marcaIni : I.tipo == Tipo::Titulo ? I.citFim : 0), b = contIni(l);
        if (I.marca == Marca::Nada && I.tipo != Tipo::Titulo && I.citacao) { a = ls[l].ini + (int)Vis(t).substr(ls[l].ini, I.citFim).rfind(L'>'); b = ls[l].ini + I.citFim; }
        if (a < b) { editar(a, b, L""); depois(a); return; }
    } else if (!bruto && I.tipo == Tipo::Vazia && I.citacao) { editar(ls[l].ini, ls[l].fim(), L""); depois(ls[l].ini); return; }
    if (p <= contIni(l)) {
        if (!l) return;
        if (!bruto && ls[l - 1].info.tipo == Tipo::Tabela) { if (!ls[l].len) { editar(ls[l].ini - 1, ls[l].fim(), L""); depois(ajustar(ls[l - 1].fim())); } else mover(ls[l - 1].fim(), false); return; }
        int a = ls[l].ini - 1;
        if (!bruto && a > 0 && ls[l - 1].len == 0 && l > 1 && ls[l - 2].len && ls[l - 2].info.tipo != Tipo::Tabela && (I.tipo == Tipo::Texto || I.tipo == Tipo::Vazia)) a = ls[l - 1].ini - 1;
        editar(a, p, L"");
        depois(a);
        return;
    }
    int q = pal ? palavra(p, -1) : esquerda(p);
    if (q < p) {
        // Símbolo escondido entre as duas posições não é apagado junto.
        int e = p;
        if (!pal) { Loc c = localizar(p); if (c.s >= 0 && c.i > 0) { e = q + 1; while (e < p && (junta(t[e]) || t[e - 1] == 0x200D)) e++; } }
        editar(q, e, L"");
        depois(p == e ? q : p - (e - q));
    }
}

void Editor::enter(bool suave) {
    grupo++;
    apagarSelecao();
    int p = cursor, l = linhaDe(p);
    const Info I = ls[l].info;
    Vis s = Vis(t).substr(ls[l].ini, ls[l].len);
    if (bruto) {
        int k = 0;
        while (k < (int)s.size() && esp(s[k]) && ls[l].ini + k < p) k++;
        Str n = L"\n" + Str(s.substr(0, k));
        editar(p, p, n);
        depois(p + (int)n.size());
        return;
    }
    if (I.tipo == Tipo::Tabela) {
        auto [a, b] = tabelaDe(l);
        bool vazia = l == b && I.nivel != 1;
        for (auto& q : montar(l).segs) if (q.ini != q.fim) vazia = false;
        if (vazia) {
            int i = ls[l].ini;
            editar(i, ls[l].fim(), L"");
            depois(i);
        } else novaLinhaTabela(l);
        return;
    }
    Str cit(s.substr(0, I.citFim));
    if (I.citacao && !cit.empty() && cit.back() == L'>') cit += L' ';
    bool vazio = contIni(l) >= contFim(l);
    if (I.tipo == Tipo::CercaAbre) {
        bool aberta = true;
        for (int k = l + 1; k < (int)ls.size() && aberta; k++) if (ls[k].info.tipo == Tipo::CercaFecha) aberta = false; else if (ls[k].info.tipo != Tipo::Codigo) break;
        Str rec(s.substr(0, I.prefixo));
        if (aberta && p == contFim(l)) {
            Vis f = s.substr(I.prefixo);
            size_t n = 0;
            while (n < f.size() && f[n] == f[0]) n++;
            Str nv = L"\n" + rec + L"\n" + rec + Str(n, f[0]);
            editar(p, p, nv);
            depois(p + 1 + (int)rec.size());
            return;
        }
        editar(p, p, L"\n" + rec);
        depois(p + 1 + (int)rec.size());
        return;
    }
    if (I.tipo == Tipo::Codigo || I.tipo == Tipo::Recuado || I.tipo == Tipo::Frente) {
        int k = I.prefixo;
        while (k < (int)s.size() && esp(s[k]) && ls[l].ini + k < p) k++;
        Str n = L"\n" + Str(s.substr(0, k));
        editar(p, p, n);
        depois(p + (int)n.size());
        return;
    }
    if (I.marca != Marca::Nada && !suave) {
        int mi = ls[l].ini + I.marcaIni;
        if (vazio) {
            if (I.recuo > 1) { tab(true); return; }
            editar(mi, contIni(l), L"");
            depois(mi);
            return;
        }
        Str m(s.substr(0, I.prefixo));
        int num = 0;
        if (I.marca == Marca::Numero) {
            int a = I.marcaIni, b = a;
            while (b < (int)s.size() && s[b] >= L'0' && s[b] <= L'9') b++;
            num = _wtoi(m.substr(a, b - a).c_str());
            m.replace(a, b - a, std::to_wstring(num + 1));
        } else if (I.marca == Marca::Feita) { size_t x = m.find(L'[', I.marcaIni); m[x + 1] = L' '; }
        int lim = l;
        if (I.marca == Marca::Numero) while (lim + 1 < (int)ls.size() && (ls[lim + 1].info.recuo >= I.recuo) && ls[lim + 1].info.tipo != Tipo::Vazia) lim++;
        // Numeração em sequência continua em sequência.
        int esperado = num + 1;
        std::vector<int> alvo;
        for (int k = l + 1; k <= lim; k++) if (ls[k].info.marca == Marca::Numero && ls[k].info.recuo == I.recuo) { if (_wtoi(t.c_str() + ls[k].ini + ls[k].info.marcaIni) != esperado) break; alvo.push_back(k); esperado++; }
        for (size_t z = alvo.size(); z--;) {
            int a = ls[alvo[z]].ini + ls[alvo[z]].info.marcaIni, b = a;
            while (t[b] >= L'0' && t[b] <= L'9') b++;
            editar(a, b, std::to_wstring(_wtoi(t.c_str() + a) + 1));
        }
        editar(p, p, L"\n" + m);
        depois(p + 1 + (int)m.size());
        return;
    }
    if (I.citacao && vazio) { editar(ls[l].ini, ls[l].fim(), L""); depois(ls[l].ini); return; }
    if (suave && I.tipo == Tipo::Texto) {
        Str n = L"  \n" + cit + Str(I.recuo ? std::max(0, I.prefixo - I.citFim) : 0, L' ');
        editar(p, p, n);
        depois(p + (int)n.size());
        return;
    }
    if ((I.tipo == Tipo::Texto || I.tipo == Tipo::Titulo) && !vazio && p > contIni(l)) {
        Str c2 = cit;
        while (!c2.empty() && c2.back() == L' ') c2.pop_back();
        Str n = I.citacao ? L"\n" + c2 + L"\n" + cit : Str(L"\n\n");
        int f = I.tipo == Tipo::Titulo && p == contFim(l) ? ls[l].fim() : p;
        editar(f, f, n);
        depois(f + (int)n.size());
        return;
    }
    Str n = L"\n" + cit;
    int f = I.tipo == Tipo::Titulo && p <= contIni(l) ? ls[l].ini : p;
    editar(f, f, n);
    depois(I.tipo == Tipo::Titulo ? p + (int)n.size() : f + (int)n.size());
}

void Editor::tab(bool volta) {
    int l = linhaDe(cursor);
    if (int c = celulaDe(l, cursor); c >= 0) {
        int n = (int)montar(l).segs.size(), k = l, z = c + (volta ? -1 : 1);
        if (z < 0 || z >= n) {
            k += volta ? -1 : 1;
            while (k >= 0 && k < (int)ls.size() && ls[k].info.tipo == Tipo::TabelaDelim) k += volta ? -1 : 1;
            auto [a, b] = tabelaDe(l);
            if (k < a) return;
            if (k > b) { grupo++; novaLinhaTabela(l); return; }
            z = volta ? (int)montar(k).segs.size() - 1 : 0;
        }
        auto& D = montar(k);
        if (z < 0 || z >= (int)D.segs.size()) return;
        int a = D.segs[z].ini, b = D.segs[z].fim;
        mover(b, false);
        anc = a;
        redesenhar();
        return;
    }
    grupo++;
    auto [a, b] = linhasSel();
    bool itens = !bruto && ls[a].info.marca != Marca::Nada;
    if (!itens && a == b && !volta) {
        if (!bruto && ls[a].info.tipo != Tipo::Codigo && ls[a].info.tipo != Tipo::Recuado && ls[a].info.tipo != Tipo::Vazia && ls[a].info.tipo != Tipo::Texto) return;
        inserir(L"    ");
        return;
    }
    int passo = 4;
    if (itens) {
        int ant = a - 1;
        while (ant >= 0 && (ls[ant].info.marca == Marca::Nada || ls[ant].info.recuo > ls[a].info.recuo) && ls[ant].info.recuo) ant--;
        auto larg = [&](int k) { auto& i = ls[k].info; int p = i.prefixo - i.marcaIni; return i.marca == Marca::Aberta || i.marca == Marca::Feita ? std::max(2, p - 4) : p; };
        if (!volta) { if (ant < 0 || ls[ant].info.marca == Marca::Nada || ls[ant].info.recuo != ls[a].info.recuo) return; passo = larg(ant); }
        else {
            if (ls[a].info.recuo < 2) return;
            while (ant >= 0 && !(ls[ant].info.marca != Marca::Nada && ls[ant].info.recuo < ls[a].info.recuo)) ant--;
            passo = ant >= 0 ? (ls[a].info.marcaIni - ls[a].info.citFim) - (ls[ant].info.marcaIni - ls[ant].info.citFim) : 4;
        }
        // Os filhos acompanham o item.
        while (b + 1 < (int)ls.size() && ls[b + 1].info.tipo != Tipo::Vazia && (ls[b + 1].info.recuo > ls[a].info.recuo || (ls[b + 1].info.recuo == ls[a].info.recuo && ls[b + 1].info.marca == Marca::Nada))) b++;
    }
    for (int k = b; k >= a; k--) {
        int i = ls[k].ini + (bruto ? 0 : ls[k].info.citFim);
        if (!ls[k].len) continue;
        if (!volta) editar(i, i, Str(passo, L' '));
        else { int n = 0; while (n < passo && i + n < ls[k].fim() && esp(t[i + n])) { n++; if (t[i + n - 1] == L'\t') break; } if (n) editar(i, i + n, L""); }
    }
    depois(cursor, anc);
}

std::pair<int, int> Editor::linhasSel() const {
    Selecao s{std::min(anc, cursor), std::max(anc, cursor)};
    int a = linhaDe(s.a), b = linhaDe(s.b);
    if (b > a && s.b == ls[b].ini) b--;
    return {a, b};
}

// ---------------------------------------------------------------- formatação

void Editor::alternar(unsigned short est, const wchar_t* sim) {
    if (bruto) return;
    int n = (int)wcslen(sim);
    grupo++;
    Selecao s = sel();
    if (s.a == s.b) {
        int l = linhaDe(s.a);
        for (auto& e : elems(l, celulaDe(l, s.a))) if ((e.est & est) && s.a >= e.ini && s.a <= e.fim) {
            Elem k = e;
            int c = std::clamp(cursor, k.abre, k.fecha) - (k.abre - k.ini);
            editar(k.fecha, k.fim, L"");
            editar(k.ini, k.abre, L"");
            depois(c);
            return;
        }
        if (Vis(t).substr(s.a).starts_with(sim) && s.a >= n && Vis(t).substr(s.a - n, n) == sim) { editar(s.a - n, s.a + n, L""); depois(s.a - n); return; }
        Selecao p = palavraEm(s.a);
        if (p.a == p.b || !alfa(t[p.a]) || s.a == p.a || s.a == p.b) { editar(s.a, s.a, Str(sim) + sim); depois(s.a + n); return; }
        editar(p.b, p.b, sim);
        editar(p.a, p.a, sim);
        depois(s.a + n);
        return;
    }
    struct Al { int a, b; bool tem; Elem e; };
    std::vector<Al> al;
    for (int l = linhaDe(s.a); l <= linhaDe(s.b); l++) {
        Tipo tp = ls[l].info.tipo;
        if (tp != Tipo::Texto && tp != Tipo::Titulo && tp != Tipo::Tabela) continue;
        int cs = tp == Tipo::Tabela ? (int)montar(l).segs.size() : 1;
        for (int c = 0; c < cs; c++) {
            int i = tp == Tipo::Tabela ? ls[l].d->segs[c].ini : contIni(l), f = tp == Tipo::Tabela ? ls[l].d->segs[c].fim : contFim(l);
            int a = std::max(i, s.a), b = std::min(f, s.b);
            while (a < b && esp(t[a])) a++;
            while (b > a && esp(t[b - 1])) b--;
            if (a >= b) continue;
            Al x{a, b, false, {}};
            for (auto& e : elems(l, tp == Tipo::Tabela ? c : -1)) if ((e.est & est) && ((e.abre <= a && e.fecha >= b) || (e.ini <= a && e.fim >= b))) { x.tem = true; x.e = e; }
            al.push_back(x);
        }
    }
    if (al.empty()) return;
    bool todos = std::all_of(al.begin(), al.end(), [](const Al& x) { return x.tem; });
    int ini = al.front().a, fim = al.back().b, tam = 0;
    for (size_t k = al.size(); k--;) {
        auto& x = al[k];
        if (todos) {
            // Tira só do trecho escolhido e mantém no resto.
            int pa = std::max(x.a, x.e.abre), pb = std::min(x.b, x.e.fecha);
            bool ig = pa <= x.e.abre, fg = pb >= x.e.fecha;
            if (fg) editar(x.e.fecha, x.e.fim, L""); else editar(pb, pb, sim);
            if (ig) editar(x.e.ini, x.e.abre, L""); else editar(pa, pa, sim);
            int di = ig ? -(x.e.abre - x.e.ini) : n;
            if (k == 0) ini = pa + di;
            tam += di + (k + 1 < al.size() ? (fg ? -(x.e.fim - x.e.fecha) : n) : 0);
            if (k + 1 == al.size()) fim = pb;
        } else if (!x.tem) {
            editar(x.b, x.b, sim);
            editar(x.a, x.a, sim);
            if (k == 0) ini = x.a + n;
            tam += n + (k + 1 < al.size() ? n : 0);
        }
    }
    depois(fim + tam, ini);
}

void Editor::titulo(int n) {
    if (bruto) return;
    grupo++;
    auto [a, b] = linhasSel();
    int c = cursor, q = anc;
    for (int k = b; k >= a; k--) {
        Info I = ls[k].info;
        if ((I.tipo != Tipo::Texto && I.tipo != Tipo::Titulo && I.tipo != Tipo::Vazia) || I.continua || (I.tipo == Tipo::Vazia && a != b)) continue;
        if (I.tipo == Tipo::Titulo && k + 1 < (int)ls.size() && ls[k + 1].info.tipo == Tipo::Sublinhado) editar(ls[k].fim(), ls[k + 1].fim(), L"");
        if (I.sufixo && I.tipo == Tipo::Titulo && t[ls[k].fim() - 1] == L'#') editar(ls[k].fim() - I.sufixo, ls[k].fim(), L"");
        int i = ls[k].ini + I.citFim, f = ls[k].ini + std::min(ls[k].len, std::max(I.prefixo, I.citFim));
        editar(i, f, n ? Str(n, L'#') + L" " : Str());
    }
    (void)c; (void)q;
    depois(std::max(cursor, contIni(linhaDe(cursor))), a == b ? -1 : anc);
}

void Editor::lista(Marca m) {
    if (bruto) return;
    grupo++;
    auto [a, b] = linhasSel();
    auto grp = [](Marca x) { return x == Marca::Feita ? Marca::Aberta : x; };
    std::vector<int> al;
    for (int k = a; k <= b; k++) { auto& I = ls[k].info; if ((I.tipo == Tipo::Texto && !I.continua) || I.tipo == Tipo::Titulo || (I.tipo == Tipo::Vazia && a == b)) al.push_back(k); }
    if (al.empty()) return;
    bool tem = std::all_of(al.begin(), al.end(), [&](int k) { return grp(ls[k].info.marca) == m; });
    int num = (int)al.size();
    for (size_t z = al.size(); z--;) {
        int k = al[z];
        Info I = ls[k].info;
        if (z + 1 < al.size() && !tem && al[z + 1] == k + 2 && ls[k + 1].info.tipo == Tipo::Vazia) editar(ls[k + 1].ini, ls[k + 2].ini, L"");
        int base = I.marca != Marca::Nada ? I.marcaIni : I.tipo == Tipo::Titulo ? I.citFim : std::min(I.prefixo, ls[k].len);
        Str s = tem ? L"" : m == Marca::Ponto ? L"- " : m == Marca::Numero ? std::to_wstring(num) + L". " : L"- [ ] ";
        num--;
        editar(ls[k].ini + base, ls[k].ini + std::min(ls[k].len, I.prefixo > base ? I.prefixo : base), s);
    }
    int l = linhaDe(cursor);
    depois(std::max(cursor, contIni(l)), al.size() == 1 ? -1 : anc);
}

void Editor::citar() {
    if (bruto) return;
    grupo++;
    auto [a, b] = linhasSel();
    if (a == b) { while (a > 0 && ls[a].info.continua) a--; while (b + 1 < (int)ls.size() && ls[b + 1].info.continua) b++; }
    bool tem = true;
    for (int k = a; k <= b; k++) if (!ls[k].info.citacao) tem = false;
    for (int k = b; k >= a; k--) {
        if (tem) { int p = (int)t.find(L'>', ls[k].ini); editar(ls[k].ini, p + 1 + (p + 1 < ls[k].fim() && t[p + 1] == L' '), L""); }
        else editar(ls[k].ini, ls[k].ini, L"> ");
    }
    depois(std::max(cursor, contIni(linhaDe(cursor))), a == b ? -1 : anc);
}

void Editor::bloco() {
    if (bruto) return;
    grupo++;
    auto [a, b] = linhasSel();
    Tipo tp = ls[a].info.tipo;
    if (tp == Tipo::Codigo || tp == Tipo::CercaAbre || tp == Tipo::CercaFecha) {
        while (a > 0 && ls[a].info.tipo != Tipo::CercaAbre) a--;
        b = a + 1;
        while (b < (int)ls.size() && ls[b].info.tipo == Tipo::Codigo) b++;
        if (b < (int)ls.size() && ls[b].info.tipo == Tipo::CercaFecha) editar(ls[b].ini - 1, ls[b].fim(), L"");
        editar(ls[a].ini, std::min((int)t.size(), ls[a].fim() + 1), L"");
        depois(cursor);
        return;
    }
    int i = ls[a].ini, f = ls[b].fim();
    bool vazio = i == f;
    editar(f, f, L"\n```");
    editar(i, i, L"```\n");
    depois(vazio ? i + 4 : f + 4, vazio ? -1 : i + 4);
}

void Editor::inserirBloco(const Str& s, int cur, int fim) {
    grupo++;
    if (temSel()) { cursor = anc = sel().b; }
    int l = linhaDe(cursor);
    if (!bruto && (ls[l].info.tipo == Tipo::Tabela)) l = tabelaDe(l).second;
    if (ls[l].info.tipo == Tipo::Codigo || ls[l].info.tipo == Tipo::CercaAbre) while (l + 1 < (int)ls.size() && ls[l].info.tipo != Tipo::CercaFecha) l++;
    while (l + 1 < (int)ls.size() && ls[l + 1].info.continua) l++;
    Str a, b;
    int p = ls[l].fim(), q = p;
    if (ls[l].info.tipo == Tipo::Vazia) { p = ls[l].ini; if (l > 0 && ls[l - 1].info.tipo != Tipo::Vazia) a = L"\n"; }
    else a = L"\n\n";
    if (l + 1 < (int)ls.size() && ls[l + 1].info.tipo != Tipo::Vazia) b = L"\n";
    if (l + 1 == (int)ls.size()) b = L"\n";
    editar(p, q, a + s + b);
    int base = p + (int)a.size();
    depois(base + fim, cur == fim ? -1 : base + cur);
}

const Elem* Editor::linkEm(int p) {
    int l = linhaDe(p);
    Tipo tp = ls[l].info.tipo;
    if (tp != Tipo::Texto && tp != Tipo::Titulo && tp != Tipo::Tabela) return nullptr;
    int c = celulaDe(l, p);
    for (auto& e : elems(l, c)) if ((e.est & (Link | Imagem)) && p >= e.ini && p <= e.fim && !e.url.empty()) return &e;
    return nullptr;
}

static Str lerClip() {
    Str r;
    if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) {
        if (auto p = (const wchar_t*)GlobalLock(d)) { r.assign(p, wcsnlen(p, GlobalSize(d) / 2)); GlobalUnlock(d); }
    }
    Str s;
    for (size_t i = 0; i < r.size(); i++) { if (r[i] == L'\r') { if (i + 1 >= r.size() || r[i + 1] != L'\n') s += L'\n'; } else if (r[i]) s += r[i]; }
    return s;
}

void Editor::link() {
    if (bruto) return;
    if (auto e = linkEm(cursor); e && !(e->est & Imagem)) {
        size_t p = t.find(e->url, e->fecha);
        if (p != Str::npos && (int)p < e->fim) { int a = (int)p, b = a + (int)e->url.size(); mover(b, false); anc = a; redesenhar(); }
        return;
    }
    Str u;
    if (OpenClipboard(h)) { u = lerClip(); CloseClipboard(); }
    if (!(u.starts_with(L"http://") || u.starts_with(L"https://")) || u.find_first_of(L" \n") != Str::npos) u = L"";
    grupo++;
    Selecao s = sel();
    if (s.a == s.b) { Selecao p = palavraEm(s.a); if (p.a < p.b && alfa(t[p.a])) s = p; }
    if (linhaDe(s.a) != linhaDe(s.b)) return;
    Str txt = t.substr(s.a, s.b - s.a);
    editar(s.a, s.b, L"[" + txt + L"](" + u + L")");
    int fim = s.a + 1 + (int)txt.size();
    depois(txt.empty() ? s.a + 1 : u.empty() ? fim + 2 : fim + 3 + (int)u.size());
}

void Editor::inserirImagem(const Str& src, const Str& alt) {
    Str s = L"![" + alt + L"](" + src + L")";
    int l = linhaDe(cursor);
    if (ls[l].info.tipo == Tipo::Vazia && !temSel()) inserirBloco(s, (int)s.size(), (int)s.size());
    else inserir(s);
}

void Editor::novaLinhaTabela(int l) {
    int k = ls[l].info.nivel == 1 && l + 1 < (int)ls.size() ? l + 1 : l;
    int n = 1;
    auto [a, b] = tabelaDe(l);
    (void)b;
    n = (int)celulas(Vis(t).substr(contIni(a), ls[a].fim() - contIni(a))).size();
    Str s = L"\n" + t.substr(ls[k].ini, std::min(ls[k].info.prefixo, ls[k].len)) + L"|";
    int c = (int)s.size() + 1;
    for (int i = 0; i < n; i++) s += L"  |";
    int p = ls[k].fim();
    editar(p, p, s);
    depois(p + c);
}

void Editor::tabelaCmd(int c) {
    int l = linhaDe(cursor), col = celulaDe(l, cursor);
    if (col < 0) return;
    grupo++;
    auto [a, b] = tabelaDe(l);
    if (c == cTabLinha) { novaLinhaTabela(l); return; }
    if (c == cTabTiraLinha) {
        if (ls[l].info.nivel == 1) return;
        editar(ls[l].ini - 1, ls[l].fim(), L"");
        depois(ls[l - 1].fim());
        return;
    }
    if (c >= cTabEsq && c <= cTabDir) {
        int d = a + 1;
        auto cs = celulas(Vis(t).substr(contIni(d), ls[d].fim() - contIni(d)));
        if (col >= (int)cs.size()) return;
        int i = contIni(d);
        editar(i + cs[col].first, i + cs[col].second, c == cTabEsq ? L":---" : c == cTabCentro ? L":---:" : L"---:");
        depois(cursor);
        return;
    }
    int cols = (int)montar(a).segs.size();
    if (c == cTabTiraColuna && cols < 2) return;
    int alvo = cursor;
    for (int k = b; k >= a; k--) {
        int i = contIni(k), f = ls[k].fim();
        auto cs = celulas(Vis(t).substr(i, f - i));
        if (col >= (int)cs.size()) continue;
        int fim = i + cs[col].second;
        while (fim < f && t[fim] != L'|') fim++;
        bool delim = ls[k].info.tipo == Tipo::TabelaDelim;
        if (c == cTabColuna) {
            Str s = delim ? L" --- |" : L"  |";
            if (fim >= f) { s = (delim ? L" | --- |" : L" |  |"); editar(f, f, s); }
            else editar(fim + 1, fim + 1, s);
            if (k == l) alvo = std::min(fim, f) + 2 + (fim >= f);
            else if (k < l) alvo += (int)s.size();
        } else {
            int ini = i + cs[col].first;
            while (ini > i && t[ini - 1] != L'|') ini--;
            int z = std::min(f, fim + 1);
            editar(ini, z, L"");
            if (k == l) alvo = ini + 1;
            else if (k < l) alvo -= z - ini;
        }
    }
    depois(alvo);
}

Estado Editor::estado() {
    Estado r;
    int l = linhaDe(cursor);
    const Info& I = ls[l].info;
    r.nivel = I.tipo == Tipo::Titulo ? I.nivel : 0;
    r.marca = I.marca == Marca::Feita ? Marca::Aberta : I.marca;
    r.citacao = I.citacao > 0;
    r.bloco = I.tipo == Tipo::Codigo || I.tipo == Tipo::CercaAbre || I.tipo == Tipo::CercaFecha;
    r.tabela = I.tipo == Tipo::Tabela;
    if (!bruto && (I.tipo == Tipo::Texto || I.tipo == Tipo::Titulo || I.tipo == Tipo::Tabela))
        for (auto& e : elems(l, celulaDe(l, cursor))) if (cursor >= e.ini && cursor <= e.fim) r.est |= e.est;
    return r;
}

// ---------------------------------------------------------------- área de transferência

void Editor::copiar(bool rec) {
    Selecao s = sel();
    if (s.a == s.b) return;
    int la = linhaDe(s.a), lb = linhaDe(s.b);
    if (!bruto && la != lb && s.a == contIni(la)) s.a = ls[la].ini;
    Str x;
    for (int i = s.a; i < s.b; i++) { if (t[i] == L'\n' && (i == 0 || t[i - 1] != L'\r')) x += L'\r'; x += t[i]; }
    if (!OpenClipboard(h)) return;
    EmptyClipboard();
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (x.size() + 1) * 2)) {
        memcpy(GlobalLock(g), x.c_str(), (x.size() + 1) * 2);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
    if (rec) { grupo++; apagarSelecao(); depois(cursor); }
}

static std::string dibParaPng(HGLOBAL g) {
    std::string r;
    auto b = (BITMAPINFOHEADER*)GlobalLock(g);
    if (!b) return r;
    size_t tam = GlobalSize(g), cab = b->biSize + (b->biCompression == BI_BITFIELDS && b->biSize == 40 ? 12 : 0) + (b->biBitCount <= 8 ? (b->biClrUsed ? b->biClrUsed : 1u << b->biBitCount) * 4 : 0);
    std::string arq(14, 0);
    arq[0] = 'B'; arq[1] = 'M';
    *(DWORD*)&arq[2] = (DWORD)(14 + tam);
    *(DWORD*)&arq[10] = (DWORD)(14 + cab);
    arq.append((char*)b, tam);
    GlobalUnlock(g);
    if (!G.wic) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)G.wic.put());
    if (!G.wic) return r;
    Com<IWICStream> s;
    Com<IWICBitmapDecoder> d;
    Com<IWICBitmapFrameDecode> q;
    G.wic->CreateStream(s.put());
    if (FAILED(s->InitializeFromMemory((BYTE*)arq.data(), (DWORD)arq.size())) || FAILED(G.wic->CreateDecoderFromStream(s, nullptr, WICDecodeMetadataCacheOnDemand, d.put())) || FAILED(d->GetFrame(0, q.put()))) return r;
    Com<IStream> o;
    CreateStreamOnHGlobal(nullptr, TRUE, o.put());
    Com<IWICBitmapEncoder> e;
    Com<IWICBitmapFrameEncode> f;
    G.wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put());
    if (FAILED(e->Initialize(o, WICBitmapEncoderNoCache)) || FAILED(e->CreateNewFrame(f.put(), nullptr)) || FAILED(f->Initialize(nullptr)) || FAILED(f->WriteSource(q, nullptr)) || FAILED(f->Commit()) || FAILED(e->Commit())) return r;
    STATSTG st{};
    o->Stat(&st, STATFLAG_NONAME);
    LARGE_INTEGER z{};
    o->Seek(z, STREAM_SEEK_SET, nullptr);
    r.resize((size_t)st.cbSize.QuadPart);
    ULONG n;
    o->Read(r.data(), (ULONG)r.size(), &n);
    return r;
}

void Editor::colar() {
    if (!OpenClipboard(h)) return;
    Str s = lerClip();
    std::string png;
    HDROP d = nullptr;
    if (s.empty()) {
        static UINT fp = RegisterClipboardFormatW(L"PNG");
        d = (HDROP)GetClipboardData(CF_HDROP);
        if (d) { soltar(d); CloseClipboard(); return; }
        if (HANDLE g = GetClipboardData(fp)) { if (auto p = GlobalLock(g)) { png.assign((char*)p, GlobalSize(g)); GlobalUnlock(g); } }
        else if (HANDLE b = GetClipboardData(CF_DIB)) png = dibParaPng(b);
    }
    CloseClipboard();
    if (!s.empty()) { inserir(s); return; }
    if (!png.empty() && aoColarImagem) { Str c = aoColarImagem(png); if (!c.empty()) inserirImagem(c, L"imagem"); }
}

void Editor::soltar(HDROP d) {
    UINT n = DragQueryFileW(d, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < n && i < 50; i++) {
        Str c(DragQueryFileW(d, i, nullptr, 0), 0);
        DragQueryFileW(d, i, c.data(), (UINT)c.size() + 1);
        if (ehMd(c)) { if (aoSoltarMd) aoSoltarMd(c); }
        else if (ehImagem(c) && aoSoltarImagem) { Str s = aoSoltarImagem(c); if (s.empty()) break; Str a = nomeDe(c); inserirImagem(s, a.substr(0, a.rfind(L'.'))); }
    }
}

// ---------------------------------------------------------------- busca

void Editor::refazerBusca() {
    achados.clear();
    if (termo.empty()) { achadoAtual = -1; return; }
    Str base = termoCaso ? t : minusculas(t), q = termoCaso ? termo : minusculas(termo);
    for (size_t p = base.find(q); p != Str::npos; p = base.find(q, p + q.size())) achados.push_back({(int)p, int(p + q.size())});
    achadoAtual = std::min(achadoAtual, (int)achados.size() - 1);
}

void Editor::buscar(const Str& s, bool caso, bool ir) {
    termo = s;
    termoCaso = caso;
    achadoAtual = -1;
    refazerBusca();
    if (ir && !achados.empty()) {
        int p = sel().a;
        achadoAtual = 0;
        for (int i = 0; i < (int)achados.size(); i++) if (achados[i].a >= p) { achadoAtual = i; break; }
        irPara(achados[achadoAtual].a, false);
    }
    redesenhar();
}

void Editor::proximo(int d) {
    if (achados.empty()) return;
    int n = (int)achados.size();
    achadoAtual = achadoAtual < 0 ? 0 : (achadoAtual + d + n) % n;
    irPara(achados[achadoAtual].a, false);
}

void Editor::substituir(const Str& por) {
    if (achadoAtual < 0 || achadoAtual >= (int)achados.size()) { proximo(1); return; }
    Selecao s = achados[achadoAtual];
    grupo++;
    editar(s.a, s.b, por);
    int fim = s.a + (int)por.size();
    depois(fim);
    achadoAtual = achados.empty() ? -1 : 0;
    for (int i = 0; i < (int)achados.size(); i++) if (achados[i].a >= fim) { achadoAtual = i; break; }
    if (achadoAtual >= 0) irPara(achados[achadoAtual].a, false);
}

int Editor::substituirTodos(const Str& por) {
    int n = (int)achados.size();
    if (!n) return 0;
    int a = achados.front().a, b = achados.back().b, p = a;
    Str r;
    for (auto& s : achados) { r.append(t, p, s.a - p); r += por; p = s.b; }
    grupo++;
    editar(a, b, r);
    depois(a);
    return n;
}

// ---------------------------------------------------------------- corretor

bool Editor::conferir(int l) {
    if (!corretorTentado) {
        corretorTentado = true;
        Com<ISpellCheckerFactory> f;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER, __uuidof(ISpellCheckerFactory), (void**)f.put()))) {
            BOOL s = FALSE;
            if (SUCCEEDED(f->IsSupported(L"pt-BR", &s)) && s) f->CreateSpellChecker(L"pt-BR", pt.put());
            if (SUCCEEDED(f->IsSupported(L"en-US", &s)) && s) f->CreateSpellChecker(L"en-US", en.put());
        }
    }
    if (!pt && !en) return false;
    auto& D = *ls[l].d;
    D.conferida = true;
    auto antes = D.erros;
    D.erros.clear();
    Tipo tp = ls[l].info.tipo;
    if (bruto || (tp != Tipo::Texto && tp != Tipo::Titulo && tp != Tipo::Tabela)) return false;
    ISpellChecker* um = pt ? pt : en;
    ISpellChecker* dois = pt ? en : nullptr;
    for (auto& s : D.segs) {
        Str x;
        for (int i = 0; i < s.n(); i++) x += t[s.mapa[i]];
        for (auto [a, b] : s.codigos) for (int i = a; i < b; i++) x[i] = L' ';
        for (auto& e : s.links) if (e.abre == e.ini || t.substr(e.abre, 4) == L"http") for (int i = s.exib(e.abre); i < s.exib(e.fecha); i++) x[i] = L' ';
        if (x.size() > 6000) continue;
        Com<IEnumSpellingError> en1;
        if (FAILED(um->Check(x.c_str(), en1.put())) || !en1) continue;
        Com<ISpellingError> er;
        while (en1->Next(er.put()) == S_OK) {
            ULONG i, n;
            er->get_StartIndex(&i);
            er->get_Length(&n);
            if (!n || i + n > x.size()) continue;
            Str w = x.substr(i, n);
            int a = s.mapa[i], b = s.mapa[i + n - 1] + 1;
            bool pula = (foco && cursor == b), min = false;
            for (wchar_t c : w) { if (IsCharLowerW(c)) min = true; if ((c >= L'0' && c <= L'9') || c == L'_') pula = true; }
            if (pula || !min || (i && (x[i - 1] == L'@' || x[i - 1] == L'/' || x[i - 1] == L'\\' || x[i - 1] == L'_')) || (i + n < x.size() && (x[i + n] == L'/' || x[i + n] == L'_' || x[i + n] == L'@'))) continue;
            if (dois) { Com<IEnumSpellingError> e2; Com<ISpellingError> z; if (SUCCEEDED(dois->Check(w.c_str(), e2.put())) && e2 && e2->Next(z.put()) != S_OK) continue; }
            D.erros.push_back({a, b});
        }
    }
    return D.erros != antes;
}

void Editor::corrigir() {
    float y = -off;
    bool mudou = false;
    ULONGLONG t0 = GetTickCount64();
    for (int i = ti; i < (int)ls.size() && y < H; i++) {
        if (!ls[i].d) return;
        if (!ls[i].d->conferida) mudou |= conferir(i);
        y += ls[i].h;
        if (GetTickCount64() - t0 > 12) { SetTimer(h, 2, 30, nullptr); if (mudou) redesenhar(); return; }
    }
    KillTimer(h, 2);
    if (mudou) redesenhar();
}

void Editor::menuContexto(int sx, int sy) {
    POINT p{sx, sy};
    if (sx == -1 && sy == -1) {
        Loc c = localizar(cursor);
        float y;
        yDe(c.l, y);
        p = {(LONG)c.x, (LONG)std::clamp(y + c.y + c.h, 0.f, (float)H)};
    } else {
        ScreenToClient(h, &p);
        int q = doPonto((float)p.x, (float)p.y);
        Selecao s = sel();
        if (q < s.a || q > s.b || s.a == s.b) mover(q, false);
    }
    HMENU m = CreatePopupMenu();
    sugestoes.clear();
    int l = linhaDe(cursor);
    montar(l);
    if (!ls[l].d->conferida) conferir(l);
    for (auto [a, b] : ls[l].d->erros) if (cursor >= a && cursor <= b) {
        erroSel = {a, b};
        palavraErrada = t.substr(a, b - a);
        for (ISpellChecker* k : {(ISpellChecker*)pt, (ISpellChecker*)en}) {
            if (!k || sugestoes.size() > 4) continue;
            Com<IEnumString> e;
            if (FAILED(k->Suggest(palavraErrada.c_str(), e.put())) || !e) continue;
            LPOLESTR s;
            while (sugestoes.size() < 6 && e->Next(1, &s, nullptr) == S_OK) { if (std::find(sugestoes.begin(), sugestoes.end(), s) == sugestoes.end()) sugestoes.push_back(s); CoTaskMemFree(s); }
        }
        for (size_t i = 0; i < sugestoes.size(); i++) AppendMenuW(m, MF_STRING, cSugestao + i, sugestoes[i].c_str());
        if (sugestoes.empty()) AppendMenuW(m, MF_GRAYED, 0, L"Nenhuma sugestão");
        AppendMenuW(m, MF_STRING, cDicionario, L"Adicionar ao dicionário");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        break;
    }
    if (auto e = bruto ? nullptr : linkEm(cursor)) { linkMenu = e->url; AppendMenuW(m, MF_STRING, cAbrirLink, L"Abrir link\tCtrl+clique"); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); }
    UINT s = temSel() ? MF_STRING : MF_GRAYED;
    AppendMenuW(m, s, cRecortar, L"Recortar\tCtrl+X");
    AppendMenuW(m, s, cCopiar, L"Copiar\tCtrl+C");
    AppendMenuW(m, MF_STRING, cColar, L"Colar\tCtrl+V");
    AppendMenuW(m, MF_STRING, cTudo, L"Selecionar tudo\tCtrl+A");
    if (celulaDe(l, cursor) >= 0) {
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, cTabLinha, L"Inserir linha abaixo");
        AppendMenuW(m, MF_STRING, cTabColuna, L"Inserir coluna à direita");
        AppendMenuW(m, ls[l].info.nivel == 1 ? MF_GRAYED : MF_STRING, cTabTiraLinha, L"Excluir linha");
        AppendMenuW(m, MF_STRING, cTabTiraColuna, L"Excluir coluna");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, cTabEsq, L"Alinhar coluna à esquerda");
        AppendMenuW(m, MF_STRING, cTabCentro, L"Centralizar coluna");
        AppendMenuW(m, MF_STRING, cTabDir, L"Alinhar coluna à direita");
    }
    ClientToScreen(h, &p);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr);
    DestroyMenu(m);
    if (c) comando(c);
}

bool Editor::comando(int c) {
    if (c >= cSugestao && c < cSugestao + (int)sugestoes.size()) {
        grupo++;
        Str s = sugestoes[c - cSugestao];
        editar(erroSel.a, erroSel.b, s);
        depois(erroSel.a + (int)s.size());
        return true;
    }
    switch (c) {
    case cDesfazer: desfazer(false); break;
    case cRefazer: desfazer(true); break;
    case cRecortar: copiar(true); break;
    case cCopiar: copiar(false); break;
    case cColar: colar(); break;
    case cTudo: anc = 0; cursor = (int)t.size(); for (auto& k : ls) k.d.reset(); redesenhar(); if (aoMover) aoMover(); break;
    case cTexto: case cH1: case cH2: case cH3: case cH4: case cH5: case cH6: titulo(c - cTexto); break;
    case cNegrito: alternar(Negrito, L"**"); break;
    case cItalico: alternar(Italico, L"*"); break;
    case cRiscado: alternar(Riscado, L"~~"); break;
    case cCodigoI: alternar(CodigoI, L"`"); break;
    case cLista: lista(Marca::Ponto); break;
    case cNumerada: lista(Marca::Numero); break;
    case cTarefas: lista(Marca::Aberta); break;
    case cLink: link(); break;
    case cTabela: inserirBloco(L"| Coluna 1 | Coluna 2 | Coluna 3 |\n| --- | --- | --- |\n|  |  |  |\n|  |  |  |", 2, 10); break;
    case cBloco: bloco(); break;
    case cCitacao: citar(); break;
    case cRegua: inserirBloco(L"---\n\n", 5, 5); break;
    case cDicionario: { ISpellChecker* k = pt ? pt : en; if (k) k->Add(palavraErrada.c_str()); for (auto& l : ls) if (l.d) l.d->conferida = false; redesenhar(); break; }
    case cAbrirLink: if (aoLink) aoLink(linkMenu); break;
    default: if (c >= cTabLinha && c <= cTabDir) { tabelaCmd(c); return true; } return false;
    }
    return true;
}

// ---------------------------------------------------------------- mensagens

void Editor::tecla(WPARAM k) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    if (alt) return;
    Selecao s = sel();
    switch (k) {
    case VK_LEFT: mover(!shift && temSel() ? s.a : ctrl ? palavra(cursor, -1) : esquerda(cursor), shift); break;
    case VK_RIGHT: mover(!shift && temSel() ? s.b : ctrl ? palavra(cursor, 1) : direita(cursor), shift); break;
    case VK_UP: case VK_DOWN: {
        if (ctrl) { rolar((k == VK_UP ? -3 : 3) * em() * 1.6f); break; }
        Loc c = localizar(cursor);
        mover(vertical(cursor, k == VK_UP ? -1 : 1, c.h), shift, true);
        break;
    }
    case VK_PRIOR: case VK_NEXT: {
        float d = H * .85f;
        int p = vertical(cursor, k == VK_PRIOR ? -1 : 1, d);
        rolar(k == VK_PRIOR ? -d : d);
        mover(p, shift, true);
        break;
    }
    case VK_HOME: mover(ctrl ? 0 : ladoVisual(cursor, false), shift); break;
    case VK_END: mover(ctrl ? (int)t.size() : ladoVisual(cursor, true), shift); break;
    case VK_BACK: apagar(false, ctrl); break;
    case VK_DELETE: if (shift && !ctrl) copiar(true); else apagar(true, ctrl); break;
    case VK_INSERT: if (shift) colar(); else if (ctrl) copiar(false); break;
    case VK_RETURN: if (!ctrl) enter(shift); break;
    case VK_TAB: if (!ctrl) tab(shift); break;
    case VK_ESCAPE: if (temSel()) mover(cursor, false); break;
    default:
        if (!ctrl) return;
        switch (k) {
        case 'A': comando(cTudo); break;
        case 'C': copiar(false); break;
        case 'X': copiar(true); break;
        case 'V': colar(); break;
        case 'Z': desfazer(shift); break;
        case 'Y': desfazer(true); break;
        case 'B': comando(cNegrito); break;
        case 'I': comando(cItalico); break;
        case 'E': comando(cCodigoI); break;
        case 'K': comando(cLink); break;
        case '1': case '2': case '3': case '4': case '5': case '6': comando(cTexto + int(k - '0')); break;
        }
    }
}

void Editor::clique(int x, int y, bool shift, bool ctrl) {
    SetFocus(h);
    DWORD agora = GetMessageTime();
    bool perto = std::abs(x - ptClique.x) < 5 && std::abs(y - ptClique.y) < 5 && agora - ultimoClique < GetDoubleClickTime();
    cliques = perto ? cliques % 3 + 1 : 1;
    ultimoClique = agora;
    ptClique = {x, y};
    int p = doPonto((float)x, (float)y), l = linhaDe(p);
    if (ctrl && !bruto) if (auto e = linkEm(p)) { Str u = e->url; if (aoLink) aoLink(u); return; }
    const Info& I = ls[l].info;
    if (!bruto && (I.marca == Marca::Aberta || I.marca == Marca::Feita)) {
        float mx = colX + I.citacao * 20 * zoom + I.recuo * 26 * zoom, yy;
        if (x < mx && x > mx - 28 * zoom && yDe(l, yy) && y < yy + em() * 1.7f) {
            int q = (int)t.find(L'[', ls[l].ini + I.marcaIni) + 1, c = cursor, a = anc;
            grupo++;
            editar(q, q + 1, I.marca == Marca::Aberta ? L"x" : L" ");
            depois(c, a);
            return;
        }
    }
    arrasta = true;
    SetCapture(h);
    modoSel = cliques - 1;
    if (modoSel == 1) base = palavraEm(p);
    else if (modoSel == 2) base = {contIni(l), contFim(l)};
    else base = {p, p};
    int antes = cursor;
    if (modoSel) { anc = base.a; cursor = base.b; }
    else { cursor = p; if (!shift) anc = p; }
    // Os símbolos só aparecem quando o botão solta: o texto não pode pular durante o arrasto.
    (void)antes;
    querX = -1;
    pisca = true;
    if (!desf.empty()) desf.back().digita = false;
    redesenhar();
    if (aoMover) aoMover();
}

LRESULT Editor::msg(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE:
        if (rt) { Com<ID2D1HwndRenderTarget> r; rt->QueryInterface(__uuidof(ID2D1HwndRenderTarget), (void**)r.put()); if (r) r->Resize(D2D1::SizeU(std::max(1, (int)LOWORD(l)), std::max(1, (int)HIWORD(l)))); }
        if (cor) geometria();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: pintar(); return 0;
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_SETFOCUS:
        foco = revela = true;
        pisca = true;
        CreateCaret(h, nullptr, 1, 20);
        SetTimer(h, 1, GetCaretBlinkTime() == INFINITE ? 1000000 : GetCaretBlinkTime(), nullptr);
        invalidar(linhaDe(cursor));
        redesenhar();
        return 0;
    case WM_KILLFOCUS:
        foco = revela = false;
        DestroyCaret();
        KillTimer(h, 1);
        invalidar(linhaDe(cursor));
        redesenhar();
        return 0;
    case WM_TIMER:
        if (w == 1) { pisca = !pisca; redesenhar(); }
        else if (w == 2) corrigir();
        else if (w == 3 && arrasta) { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); if (p.y < 0 || p.y > H) { rolar(p.y < 0 ? p.y * .5f : (p.y - H) * .5f); msg(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(p.x, p.y)); } }
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: clique(GET_X_LPARAM(l), GET_Y_LPARAM(l), w & MK_SHIFT, w & MK_CONTROL); return 0;
    case WM_MOUSEMOVE:
        if (arrasta) {
            int y = GET_Y_LPARAM(l), p = ajustar(doPonto((float)GET_X_LPARAM(l), (float)std::clamp(y, 0, H - 1)));
            if (modoSel) {
                Selecao q = modoSel == 1 ? palavraEm(p) : Selecao{contIni(linhaDe(p)), contFim(linhaDe(p))};
                if (p < base.a) { anc = base.b; cursor = q.a; } else { anc = base.a; cursor = std::max(base.b, q.b); }
            } else cursor = p;
            SetTimer(h, 3, 30, nullptr);
            redesenhar();
        }
        return 0;
    case WM_LBUTTONUP:
        if (arrasta) {
            arrasta = false;
            KillTimer(h, 3);
            ReleaseCapture();
            for (auto& k : ls) k.d.reset();
            redesenhar();
            if (aoMover) aoMover();
        }
        return 0;
    case WM_CAPTURECHANGED: arrasta = false; return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            LPCWSTR c = IDC_IBEAM;
            int q = doPonto((float)p.x, (float)p.y), k = linhaDe(q);
            Marca mk = ls[k].info.marca;
            float mx = colX + ls[k].info.citacao * 20 * zoom + ls[k].info.recuo * 26 * zoom;
            if (!bruto && (mk == Marca::Aberta || mk == Marca::Feita) && p.x < mx && p.x > mx - 28 * zoom) c = IDC_HAND;
            else if (!bruto && GetKeyState(VK_CONTROL) < 0 && linkEm(q)) c = IDC_HAND;
            SetCursor(LoadCursorW(nullptr, c));
            return TRUE;
        }
        break;
    case WM_MOUSEWHEEL: {
        if (GET_KEYSTATE_WPARAM(w) & MK_CONTROL) { SendMessageW(GetParent(h), WM_COMMAND, GET_WHEEL_DELTA_WPARAM(w) > 0 ? cZoomMais : cZoomMenos, 0); return 0; }
        UINT n = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &n, 0);
        rolar(-GET_WHEEL_DELTA_WPARAM(w) / 120.f * (n == WHEEL_PAGESCROLL ? H * .9f : n * 36.f * GetDpiForWindow(h) / 96));
        if (aoMover) aoMover();
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO s{sizeof s, SIF_ALL};
        GetScrollInfo(h, SB_VERT, &s);
        switch (LOWORD(w)) {
        case SB_LINEUP: rolar(-em() * 1.6f); break;
        case SB_LINEDOWN: rolar(em() * 1.6f); break;
        case SB_PAGEUP: rolar(-H * .9f); break;
        case SB_PAGEDOWN: rolar(H * .9f); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: {
            float y = s.nTrackPos - padTopo();
            int i = 0;
            while (i + 1 < (int)ls.size() && y >= altura(i)) y -= altura(i++);
            ti = i;
            off = y;
            normalizar();
            redesenhar();
        }
        }
        if (aoMover) aoMover();
        return 0;
    }
    case WM_KEYDOWN: tecla(w); return 0;
    case WM_CHAR:
        if (w >= 32 && w != 127) { wchar_t c = (wchar_t)w; inserir({&c, 1}, true); }
        return 0;
    case WM_IME_STARTCOMPOSITION: {
        Loc c = localizar(cursor);
        float y;
        yDe(c.l, y);
        if (HIMC i = ImmGetContext(h)) {
            COMPOSITIONFORM f{CFS_POINT, {(LONG)c.x, LONG(y + c.y)}, {}};
            ImmSetCompositionWindow(i, &f);
            LOGFONTW lf{};
            lf.lfHeight = -(LONG)em();
            wcscpy_s(lf.lfFaceName, L"Segoe UI");
            ImmSetCompositionFontW(i, &lf);
            ImmReleaseContext(h, i);
        }
        break;
    }
    case WM_CONTEXTMENU: menuContexto(GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
    case WM_DROPFILES: soltar((HDROP)w); DragFinish((HDROP)w); return 0;
    case WM_COPY: copiar(false); return 0;
    case WM_CUT: copiar(true); return 0;
    case WM_PASTE: colar(); return 0;
    case WM_GETTEXTLENGTH: return (LRESULT)t.size();
    case WM_GETTEXT: { if (!w) return 0; size_t n = std::min((size_t)w - 1, t.size()); memcpy((void*)l, t.data(), n * 2); ((wchar_t*)l)[n] = 0; return (LRESULT)n; }
    case EM_GETSEL: { Selecao s = sel(); if (w) *(DWORD*)w = s.a; if (l) *(DWORD*)l = s.b; return MAKELRESULT(std::min(s.a, 65535), std::min(s.b, 65535)); }
    case EM_SETSEL: mover((int)l < 0 ? (int)t.size() : (int)l, false); anc = std::clamp((int)w, 0, (int)t.size()); redesenhar(); if (aoMover) aoMover(); return 0;
    case WM_DPICHANGED_AFTERPARENT: geometria(); return 0;
    case WM_DESTROY: soltarAlvo(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
