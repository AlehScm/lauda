#include "md.h"
#include <set>

static bool esp(wchar_t c) { return c == L' ' || c == L'\t'; }
static bool dig(wchar_t c) { return c >= L'0' && c <= L'9'; }
static bool letra(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'); }
static bool branco(wchar_t c) { return c == 0 || c == L'\n' || c == L'\r' || esp(c) || c == 0xA0; }
static bool pont(wchar_t c) { return c < 128 ? (c > 32 && !dig(c) && !letra(c)) : (IsCharAlphaNumericW(c) == 0 && !(c >= 0xD800 && c < 0xE000)); }

static bool regua(Vis s) {
    wchar_t c = 0;
    int n = 0;
    for (wchar_t k : s) {
        if (esp(k)) continue;
        if (!c && (k == L'-' || k == L'*' || k == L'_')) c = k;
        if (k != c) return false;
        n++;
    }
    return n >= 3;
}

static bool delimitador(Vis s) {
    bool traco = false, barra = false;
    for (wchar_t c : s) {
        if (c == L'-') traco = true;
        else if (c == L'|') barra = true;
        else if (c != L':' && !esp(c)) return false;
    }
    return traco && barra;
}

std::vector<std::pair<int, int>> celulas(Vis s) {
    std::vector<std::pair<int, int>> r;
    int n = (int)s.size(), i = 0;
    while (n && (esp(s[n - 1]) || s[n - 1] == L'\r')) n--;
    while (i < n && esp(s[i])) i++;
    if (i < n && s[i] == L'|') i++;
    int a = i;
    auto fecha = [&](int f) {
        int x = a, y = f;
        while (x < y && esp(s[x])) x++;
        while (y > x && esp(s[y - 1])) y--;
        if (x == y) x = y = std::min(a + 1, f);
        r.push_back({x, y});
    };
    for (; i < n; i++) {
        if (s[i] == L'\\') i++;
        else if (s[i] == L'|') { fecha(i); a = i + 1; }
    }
    if (a < n) fecha(n);
    return r;
}

std::vector<int> alinhamentos(Vis d) {
    std::vector<int> r;
    for (auto [a, b] : celulas(d)) {
        bool e = a < b && d[a] == L':', x = a < b && d[b - 1] == L':';
        r.push_back(x ? (e ? 1 : 2) : 0);
    }
    return r;
}

std::vector<Info> classificar(Vis t, const std::vector<Faixa>& ls, Refs& refs) {
    std::vector<Info> r(ls.size());
    refs.clear();
    std::vector<int> pilha;
    wchar_t cerca = 0;
    int cercaN = 0, cercaRec = 0, cercaCit = 0, cercaLista = 0;
    bool coment = false, html = false;
    Str lingua;
    int tab = 0, tabCit = 0;
    size_t i0 = 0;

    auto linha = [&](size_t i) { Vis s = t.substr(ls[i].ini, ls[i].len); if (!s.empty() && s.back() == L'\r') s.remove_suffix(1); return s; };

    if (!ls.empty() && linha(0) == L"---") {
        bool chave = false;
        for (size_t k = 1; k < ls.size(); k++) {
            Vis s = linha(k);
            if (s == L"---" || s == L"...") {
                if (chave || k == 1) { for (size_t j = 0; j <= k; j++) r[j].tipo = j == 0 || j == k ? Tipo::FrenteMarca : Tipo::Frente; i0 = k + 1; }
                break;
            }
            if (!s.empty() && !esp(s[0]) && s[0] != L'#' && s.find(L':') != Vis::npos) chave = true;
        }
    }

    for (size_t i = i0; i < ls.size(); i++) {
        Vis s = linha(i);
        Info& f = r[i];
        const Info* ant = i > i0 ? &r[i - 1] : nullptr;
        if (ls[i].len > (int)s.size()) f.sufixo = 1;
        int n = (int)s.size(), p = 0;

        while (f.citacao < 9) {
            int q = p;
            while (q < n && q - p < 3 && s[q] == L' ') q++;
            if (q >= n || s[q] != L'>' || (cerca && f.citacao >= cercaCit)) break;
            p = q + 1;
            if (p < n && s[p] == L' ') p++;
            f.citacao++;
        }
        f.citFim = p;

        if (cerca && f.citacao < cercaCit) cerca = 0;
        if (cerca) {
            int q = p, ncol = 0;
            while (q < n && esp(s[q]) && ncol < cercaRec) { ncol += s[q] == L'\t' ? 4 : 1; q++; }
            int k = q;
            while (k < n && k - q < 3 && s[k] == L' ') k++;
            int c = k;
            while (c < n && s[c] == cerca) c++;
            bool fim = c - k >= cercaN;
            for (int z = c; z < n && fim; z++) if (!esp(s[z])) fim = false;
            f.recuo = (unsigned char)cercaLista;
            f.prefixo = q;
            if (fim) { f.tipo = Tipo::CercaFecha; cerca = 0; coment = false; continue; }
            f.tipo = Tipo::Codigo;
            f.comentario = coment;
            bool py = lingua == L"python" || lingua == L"py";
            Vis ab = py ? L"\"\"\"" : L"/*", fe = py ? L"\"\"\"" : L"*/";
            for (size_t z = q;;) {
                size_t a = s.find(coment ? fe : ab, z);
                if (a == Vis::npos) break;
                coment = !coment;
                z = a + 2;
            }
            continue;
        }

        if (ant && f.citacao != ant->citacao && !(ant->tipo == Tipo::Texto && f.citacao < ant->citacao)) { pilha.clear(); html = false; }

        int q = p, col = 0;
        while (q < n && esp(s[q])) { col += s[q] == L'\t' ? 4 - col % 4 : 1; q++; }
        if (q == n) { f.tipo = Tipo::Vazia; f.prefixo = f.citacao ? p : 0; if (!f.citacao) f.prefixo = n; html = false; tab = 0; f.recuo = (unsigned char)std::min<size_t>(pilha.size(), 12); continue; }

        if (tab && f.citacao == tabCit && s.find(L'|', q) != Vis::npos) { f.tipo = Tipo::Tabela; f.prefixo = q; f.recuo = (unsigned char)pilha.size(); continue; }
        tab = 0;

        bool para = ant && (ant->tipo == Tipo::Texto);
        auto marcador = [&](int k, int& fim, bool& num) {
            if (k >= n) return false;
            if (s[k] == L'-' || s[k] == L'+' || s[k] == L'*') { fim = k + 1; num = false; }
            else { int d = k; while (d < n && dig(s[d]) && d - k < 9) d++; if (d == k || d >= n || (s[d] != L'.' && s[d] != L')')) return false; fim = d + 1; num = true; }
            return fim == n || esp(s[fim]);
        };
        int mf = 0;
        bool num = false;
        bool reg = regua(s.substr(q));
        bool sub = false;
        if (para && f.citacao == ant->citacao) {
            wchar_t c = s[q];
            if (c == L'=' || c == L'-') { int z = q; while (z < n && s[z] == c) z++; int zf = z; while (z < n && esp(s[z])) z++; sub = z == n && (zf - q >= 2 || c == L'='); }
            if (sub && ant->recuo && col < (pilha.empty() ? 0 : pilha.back())) sub = false;
        }
        bool mk = !reg && !sub && marcador(q, mf, num);
        while (!pilha.empty() && col < pilha.back()) {
            if (para && !mk && !reg && s[q] != L'#' && s[q] != L'`' && s[q] != L'~') break;
            pilha.pop_back();
        }
        int rel = col - (pilha.empty() ? 0 : pilha.back());
        f.recuo = (unsigned char)std::min<size_t>(pilha.size(), 12);

        if (sub) {
            f.tipo = Tipo::Sublinhado;
            f.prefixo = q;
            for (size_t k = i; k-- > i0;) {
                r[k].tipo = Tipo::Titulo;
                r[k].nivel = s[q] == L'=' ? 1 : 2;
                if (!r[k].continua) break;
            }
            continue;
        }
        if (rel >= 4 && !para && !mk) { f.tipo = Tipo::Recuado; f.prefixo = p; int z = p, c = 0, alvo = col - rel + 4; while (z < q && c < alvo) { c += s[z] == L'\t' ? 4 - c % 4 : 1; z++; } f.prefixo = z; continue; }
        if (rel >= 4 && mk && !para && !(ant && (ant->recuo || ant->tipo == Tipo::Vazia) && !pilha.empty())) {
            if (pilha.empty()) { f.tipo = Tipo::Recuado; f.prefixo = std::min(q, p + 4); continue; }
        }
        if (reg) { f.tipo = Tipo::Regua; f.prefixo = q; html = false; continue; }

        if (mk) {
            int e = mf, c = col + (mf - q);
            while (e < n && esp(s[e]) && e - mf < 4) { e++; c++; }
            if (e == n) { c = col + (mf - q) + 1; }
            pilha.push_back(c);
            f.recuo = (unsigned char)std::min<size_t>(pilha.size(), 12);
            f.marca = num ? Marca::Numero : Marca::Ponto;
            f.marcaIni = q;
            q = e;
            if (q + 3 <= n && s[q] == L'[' && s[q + 2] == L']' && (q + 3 == n || esp(s[q + 3])) && (s[q + 1] == L' ' || s[q + 1] == L'x' || s[q + 1] == L'X')) {
                f.marca = s[q + 1] == L' ' ? Marca::Aberta : Marca::Feita;
                q = std::min(n, q + 4);
            }
            f.prefixo = q;
            f.tipo = Tipo::Texto;
            html = false;
            para = false;
            if (q == n) continue;
        }
        f.prefixo = q;

        if (html) { f.tipo = Tipo::Html; continue; }
        if (s[q] == L'#') {
            int h = q;
            while (h < n && s[h] == L'#') h++;
            if (h - q <= 6 && (h == n || esp(s[h]))) {
                f.tipo = Tipo::Titulo;
                f.nivel = (unsigned char)(h - q);
                while (h < n && esp(s[h])) h++;
                f.prefixo = h;
                int z = n;
                while (z > h && esp(s[z - 1])) z--;
                int y = z;
                while (y > h && s[y - 1] == L'#') y--;
                if (y < z && y > h && esp(s[y - 1])) { while (y > h && esp(s[y - 1])) y--; f.sufixo += n - y; }
                continue;
            }
        }
        if (s[q] == L'`' || s[q] == L'~') {
            int c = q;
            while (c < n && s[c] == s[q]) c++;
            if (c - q >= 3 && (s[q] == L'~' || s.find(L'`', c) == Vis::npos)) {
                f.tipo = Tipo::CercaAbre;
                cerca = s[q];
                cercaN = c - q;
                cercaRec = col;
                cercaCit = f.citacao;
                cercaLista = f.recuo;
                while (c < n && esp(s[c])) c++;
                int z = c;
                while (z < n && !esp(s[z]) && s[z] != L'{' && s[z] != L',') z++;
                lingua = minusculas(s.substr(c, z - c));
                coment = false;
                continue;
            }
        }
        if (s[q] == L'<' && !para && q + 1 < n && (letra(s[q + 1]) || s[q + 1] == L'/' || s[q + 1] == L'!')) {
            size_t z = s.find_first_of(L" >:@", q + 1);
            if (z == Vis::npos || (s[z] != L':' && s[z] != L'@')) { f.tipo = Tipo::Html; html = true; continue; }
        }
        if (s[q] == L'[' && !para && f.marca == Marca::Nada) {
            size_t z = s.find(L"]:", q);
            if (z != Vis::npos && z > (size_t)q + 1 && s.find(L']', q) == z) {
                f.tipo = Tipo::Definicao;
                size_t a = z + 2;
                while (a < s.size() && esp(s[a])) a++;
                size_t b = a;
                while (b < s.size() && !esp(s[b])) b++;
                Str u(s.substr(a, b - a));
                if (u.size() > 1 && u.front() == L'<' && u.back() == L'>') u = u.substr(1, u.size() - 2);
                refs.emplace(minusculas(s.substr(q + 1, z - q - 1)), u);
                continue;
            }
        }
        if (s.find(L'|', q) != Vis::npos && i + 1 < ls.size() && !para) {
            Vis d = linha(i + 1);
            int dp = 0;
            for (int c = 0; c < f.citacao; c++) { size_t z = d.find(L'>', dp); if (z == Vis::npos) break; dp = (int)z + 1; }
            d.remove_prefix(dp);
            if (delimitador(d) && celulas(d).size() == celulas(s.substr(q)).size()) {
                f.tipo = Tipo::Tabela;
                f.nivel = 1;
                Info& g = r[i + 1];
                g = f;
                g.marca = Marca::Nada;
                g.tipo = Tipo::TabelaDelim;
                g.nivel = 0;
                g.sufixo = ls[i + 1].len > (int)linha(i + 1).size();
                g.prefixo = dp;
                tab = 1;
                tabCit = f.citacao;
                i++;
                continue;
            }
        }
        f.tipo = Tipo::Texto;
        f.continua = para && f.marca == Marca::Nada;
    }
    return r;
}

namespace {
struct Delim { wchar_t c; int pos, n, orig; bool abre, fecha; };

void enfase(std::vector<Delim>& ds, std::vector<Elem>& out) {
    for (size_t f = 0; f < ds.size(); f++) {
        if (!ds[f].fecha) continue;
        while (ds[f].n > 0) {
            int a = -1;
            for (int k = (int)f - 1; k >= 0; k--) {
                auto &x = ds[k], &y = ds[f];
                if (x.c != y.c || !x.abre || !x.n) continue;
                if (y.c == L'~') { if (x.n == y.n) { a = k; break; } continue; }
                if ((x.fecha || y.abre) && (x.orig + y.orig) % 3 == 0 && (x.orig % 3 || y.orig % 3)) continue;
                a = k;
                break;
            }
            if (a < 0) break;
            auto &x = ds[a], &y = ds[f];
            int u = y.c == L'~' ? y.n : (x.n >= 2 && y.n >= 2 ? 2 : 1);
            int ini = x.pos + x.n - u, fim = y.pos + u;
            out.push_back({(unsigned short)(y.c == L'~' ? Riscado : u == 2 ? Negrito : Italico), ini, ini + u, y.pos, fim, {}});
            x.n -= u;
            y.n -= u;
            y.pos += u;
            for (size_t k = a + 1; k < f; k++) ds[k].n = 0;
        }
    }
}

void varrer(Vis t, int a, int b, const Refs& refs, std::vector<Elem>& out, bool emLink) {
    std::vector<Delim> ds;
    auto em = [&](int i) -> wchar_t { return i >= 0 && i < (int)t.size() ? t[i] : 0; };
    for (int i = a; i < b;) {
        wchar_t c = t[i];
        if (c == L'\\' && i + 1 < b && t[i + 1] < 128 && pont(t[i + 1])) { out.push_back({Escapado, i, i + 1, i + 2, i + 2, {}}); i += 2; continue; }
        if (c == L'`') {
            int n = i;
            while (n < b && t[n] == L'`') n++;
            int k = n, len = n - i, achou = -1;
            while (k < b) {
                if (t[k] != L'`') { k++; continue; }
                int z = k;
                while (z < b && t[z] == L'`') z++;
                if (z - k == len) { achou = k; break; }
                k = z;
            }
            if (achou < 0) { i = n; continue; }
            int x = n, y = achou;
            if (y - x > 2 && t[x] == L' ' && t[y - 1] == L' ') { x++; y--; }
            out.push_back({CodigoI, i, x, y, achou + len, {}});
            i = achou + len;
            continue;
        }
        if (c == L'<') {
            size_t z = t.find(L'>', i);
            if (z != Vis::npos && (int)z < b && (letra(em(i + 1)) || em(i + 1) == L'/' || em(i + 1) == L'!')) {
                Vis d = t.substr(i + 1, z - i - 1);
                bool auto1 = d.find_first_of(L" \n") == Vis::npos && (d.find(L"://") != Vis::npos || d.starts_with(L"mailto:") || (d.find(L'@') != Vis::npos && d.find(L'/') == Vis::npos));
                if (auto1) out.push_back({Link, i, i + 1, (int)z, (int)z + 1, d.find(L':') == Vis::npos ? L"mailto:" + Str(d) : Str(d)});
                else out.push_back({HtmlI, i, i, (int)z + 1, (int)z + 1, {}});
                i = (int)z + 1;
                continue;
            }
        }
        if (c == L'[' || (c == L'!' && em(i + 1) == L'[' && i + 1 < b)) {
            bool img = c == L'!';
            int k = i + img;
            if (em(k + 1) == L'[') {
                size_t z = t.find(L"]]", k + 2);
                if (z != Vis::npos && (int)z + 2 <= b) {
                    Vis d = t.substr(k + 2, z - k - 2);
                    if (!d.empty() && d.find_first_of(L"\n[]") == Vis::npos) {
                        size_t bar = d.find(L'|');
                        Str alvo(d.substr(0, bar == Vis::npos ? d.size() : bar));
                        if (!alvo.empty() && alvo.back() == L'\\') alvo.pop_back();
                        out.push_back({(unsigned short)(img ? Imagem : Link), i, k + 2 + (int)(bar == Vis::npos || img ? 0 : bar + 1), (int)z, (int)z + 2, alvo});
                        i = (int)z + 2;
                        continue;
                    }
                }
            }
            int prof = 0, f = -1;
            for (int z = k; z < b; z++) {
                if (t[z] == L'\\') { z++; continue; }
                if (t[z] == L'`') { size_t y = t.find(L'`', z + 1); if (y != Vis::npos && (int)y < b) z = (int)y; continue; }
                if (t[z] == L'[') prof++;
                else if (t[z] == L']' && --prof == 0) { f = z; break; }
            }
            if (f > 0 && !(emLink && !img)) {
                int fim = -1;
                Str url;
                if (em(f + 1) == L'(') {
                    int z = f + 2;
                    while (z < b && branco(t[z])) z++;
                    if (em(z) == L'<') { size_t y = t.find(L'>', z); if (y != Vis::npos && (int)y < b) { url = t.substr(z + 1, y - z - 1); z = (int)y + 1; } }
                    else { int pr = 0, u = z; while (z < b && !branco(t[z])) { if (t[z] == L'\\' && z + 1 < b) z++; else if (t[z] == L'(') pr++; else if (t[z] == L')' && pr-- == 0) break; z++; } url = t.substr(u, z - u); }
                    while (z < b && branco(t[z])) z++;
                    if (z < b && (t[z] == L'"' || t[z] == L'\'')) { size_t y = t.find(t[z], z + 1); if (y != Vis::npos && (int)y < b) { z = (int)y + 1; while (z < b && branco(t[z])) z++; } }
                    if (z < b && t[z] == L')') fim = z + 1;
                }
                if (fim < 0) {
                    Str chave = minusculas(t.substr(k + 1, f - k - 1));
                    int z = f + 1;
                    if (em(z) == L'[' && z < b) { size_t y = t.find(L']', z); if (y != Vis::npos && (int)y < b) { if ((int)y > z + 1) chave = minusculas(t.substr(z + 1, y - z - 1)); z = (int)y + 1; } }
                    auto it = refs.find(chave);
                    if (it != refs.end()) { fim = z; url = it->second; }
                }
                if (fim > 0) {
                    out.push_back({(unsigned short)(img ? Imagem : Link), i, k + 1, f, fim, url});
                    if (!img) varrer(t, k + 1, f, refs, out, true);
                    i = fim;
                    continue;
                }
            }
            i = k + 1;
            continue;
        }
        if ((c == L'h' || c == L'w') && !emLink && (i == a || !IsCharAlphaNumericW(t[i - 1]))) {
            Vis d = t.substr(i, b - i);
            if (d.starts_with(L"http://") || d.starts_with(L"https://") || d.starts_with(L"www.")) {
                int z = i, pr = 0;
                while (z < b && !branco(t[z]) && t[z] != L'<' && t[z] != L'`') { pr += t[z] == L'('; if (t[z] == L')' && --pr < 0) break; z++; }
                while (z > i && wcschr(L".,;:!?\"'*_~", t[z - 1])) z--;
                if (z - i > 8 || (c == L'w' && z - i > 5)) {
                    Str u(t.substr(i, z - i));
                    out.push_back({Link, i, i, z, z, c == L'w' ? L"https://" + u : u});
                    i = z;
                    continue;
                }
            }
        }
        if (c == L'*' || c == L'_' || c == L'~') {
            int z = i;
            while (z < b && t[z] == c) z++;
            wchar_t an = i > a ? t[i - 1] : 0, de = z < b ? t[z] : 0;
            bool esq = !branco(de) && (!pont(de) || branco(an) || pont(an)), dir = !branco(an) && (!pont(an) || branco(de) || pont(de));
            Delim d{c, i, z - i, z - i, esq, dir};
            if (c == L'_') { d.abre = esq && (!dir || pont(an)); d.fecha = dir && (!esq || pont(de)); }
            if (c != L'~' || d.n <= 2) ds.push_back(d);
            i = z;
            continue;
        }
        i++;
    }
    enfase(ds, out);
}
}  // namespace

std::vector<Elem> analisar(Vis t, const Refs& refs) {
    std::vector<Elem> r;
    varrer(t, 0, (int)t.size(), refs, r, false);
    std::stable_sort(r.begin(), r.end(), [](const Elem& a, const Elem& b) { return a.ini != b.ini ? a.ini < b.ini : a.fim > b.fim; });
    return r;
}

std::vector<Realce> realcar(Vis s, const Str& lg, bool comentario) {
    std::vector<Realce> r;
    static const std::set<Vis> semCor{L"", L"text", L"txt", L"texto", L"plain", L"plaintext", L"log", L"console", L"markdown", L"md"};
    if (semCor.count(lg)) return r;
    static const std::set<Vis> palavras{
        L"abstract", L"and", L"as", L"assert", L"async", L"await", L"begin", L"bool", L"boolean", L"break", L"case", L"catch", L"char", L"class", L"const", L"constexpr", L"continue", L"def", L"default", L"defer", L"del", L"delete", L"do", L"done", L"double", L"echo", L"elif", L"else", L"elseif", L"end", L"enum", L"esac", L"except", L"export", L"extends", L"extern", L"false", L"fi", L"final", L"finally", L"float", L"fn", L"for", L"foreach", L"from", L"func", L"function", L"global", L"go", L"goto", L"if", L"impl", L"implements", L"import", L"in", L"include", L"instanceof", L"int", L"interface", L"is", L"lambda", L"let", L"local", L"long", L"loop", L"match", L"mod", L"module", L"mut", L"namespace", L"new", L"nil", L"none", L"None", L"not", L"null", L"of", L"or", L"package", L"param", L"pass", L"private", L"protected", L"pub", L"public", L"raise", L"readonly", L"repeat", L"require", L"return", L"self", L"short", L"static", L"string", L"struct", L"super", L"switch", L"template", L"then", L"this", L"throw", L"throws", L"trait", L"true", L"True", L"False", L"try", L"type", L"typedef", L"typeof", L"undefined", L"union", L"unsigned", L"until", L"use", L"using", L"var", L"virtual", L"void", L"volatile", L"when", L"where", L"while", L"with", L"yield"};
    static const std::set<Vis> sql{L"add", L"all", L"alter", L"and", L"as", L"asc", L"begin", L"between", L"by", L"case", L"commit", L"constraint", L"create", L"database", L"default", L"delete", L"desc", L"distinct", L"drop", L"else", L"end", L"exists", L"foreign", L"from", L"full", L"group", L"having", L"if", L"in", L"index", L"inner", L"insert", L"int", L"into", L"is", L"join", L"key", L"left", L"like", L"limit", L"not", L"null", L"offset", L"on", L"or", L"order", L"outer", L"primary", L"references", L"right", L"rollback", L"select", L"set", L"table", L"then", L"union", L"unique", L"update", L"values", L"varchar", L"view", L"when", L"where", L"with"};
    static const std::set<Vis> cerquilha{L"python", L"py", L"bash", L"sh", L"shell", L"zsh", L"powershell", L"ps1", L"yaml", L"yml", L"toml", L"ruby", L"rb", L"perl", L"r", L"dockerfile", L"makefile", L"ini", L"elixir", L"nim", L"conf"};
    bool ehSql = lg == L"sql" || lg == L"mysql" || lg == L"postgresql", tag = lg == L"html" || lg == L"xml" || lg == L"svg" || lg == L"vue";
    bool py = lg == L"python" || lg == L"py", cer = cerquilha.count(lg) > 0, traco = ehSql || lg == L"lua" || lg == L"luau" || lg == L"haskell", dados = lg == L"yaml" || lg == L"yml" || lg == L"toml" || lg == L"ini" || lg == L"json" || lg == L"jsonc" || lg == L"css" || lg == L"scss";
    bool barras = !cer && !tag && !traco;
    int n = (int)s.size(), i = 0;
    if (comentario) {
        size_t z = s.find(py ? L"\"\"\"" : L"*/");
        int f = z == Vis::npos ? n : (int)z + (py ? 3 : 2);
        r.push_back({0, f, py ? Cor::Texto : Cor::Comentario});
        i = f;
    }
    while (i < n) {
        wchar_t c = s[i];
        Vis d = s.substr(i);
        if ((cer && c == L'#' && (i == 0 || esp(s[i - 1]))) || (barras && d.starts_with(L"//")) || (traco && d.starts_with(L"--"))) { r.push_back({i, n, Cor::Comentario}); break; }
        if ((barras || ehSql) && d.starts_with(L"/*")) { size_t z = s.find(L"*/", i + 2); int f = z == Vis::npos ? n : (int)z + 2; r.push_back({i, f, Cor::Comentario}); i = f; continue; }
        if (tag && d.starts_with(L"<!--")) { size_t z = s.find(L"-->", i); int f = z == Vis::npos ? n : (int)z + 3; r.push_back({i, f, Cor::Comentario}); i = f; continue; }
        if (py && d.starts_with(L"\"\"\"")) { size_t z = s.find(L"\"\"\"", i + 3); int f = z == Vis::npos ? n : (int)z + 3; r.push_back({i, f, Cor::Texto}); i = f; continue; }
        if (c == L'"' || c == L'\'' || c == L'`') {
            int z = i + 1;
            while (z < n && s[z] != c) z += s[z] == L'\\' ? 2 : 1;
            if (z < n || c != L'\'') {
                z = std::min(n, z + 1);
                int y = z;
                while (y < n && esp(s[y])) y++;
                r.push_back({i, z, dados && y < n && s[y] == L':' ? Cor::Nome : Cor::Texto});
                i = z;
                continue;
            }
        }
        if (dig(c) || (c == L'#' && dados && n - i > 3)) { int z = i + 1; while (z < n && (IsCharAlphaNumericW(s[z]) || s[z] == L'.' || s[z] == L'_')) z++; r.push_back({i, z, Cor::Numero}); i = z; continue; }
        if (IsCharAlphaW(c) || c == L'_' || c == L'$' || c == L'@') {
            int z = i + 1;
            while (z < n && (IsCharAlphaNumericW(s[z]) || s[z] == L'_' || (dados && s[z] == L'-'))) z++;
            Vis p = s.substr(i, z - i);
            int y = z;
            while (y < n && esp(s[y])) y++;
            if (tag && i && (s[i - 1] == L'<' || s[i - 1] == L'/')) r.push_back({i, z, Cor::Nome});
            else if (ehSql ? sql.count(minusculas(p)) > 0 : (!tag && palavras.count(p) > 0)) r.push_back({i, z, Cor::Palavra});
            else if (y < n && ((s[y] == L'(' && y == z) || (dados && (s[y] == L':' || s[y] == L'=')))) r.push_back({i, z, Cor::Nome});
            i = z;
            continue;
        }
        i++;
    }
    return r;
}
