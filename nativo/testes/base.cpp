#include "../arquivo.h"
#include "../md.h"
#include <cstdio>
static int falhas = 0, total = 0;
#define OK(c) do { total++; if (!(c)) { falhas++; printf("FALHOU linha %d: %s\n", __LINE__, #c); } } while (0)

static std::vector<Info> cl(const Str& t, Refs* rf = nullptr) {
    std::vector<Faixa> l;
    size_t a = 0;
    for (;;) { size_t f = t.find(L'\n', a); l.push_back({(int)a, (int)((f == Str::npos ? t.size() : f) - a)}); if (f == Str::npos) break; a = f + 1; }
    Refs r;
    return classificar(t, l, rf ? *rf : r);
}
static Str visto(const Str& t, const Refs& r = {}) {
    auto e = analisar(t, r);
    std::vector<bool> h(t.size());
    for (auto& x : e) { for (int i = x.ini; i < x.abre; i++) h[i] = true; for (int i = x.fecha; i < x.fim; i++) h[i] = true; }
    Str s;
    for (size_t i = 0; i < t.size(); i++) if (!h[i]) s += t[i];
    return s;
}
static bool tem(const Str& t, int est, const Str& cont) { for (auto& e : analisar(t, {})) if (e.est == est && t.substr(e.abre, e.fecha - e.abre) == cont) return true; return false; }

int main() {
    std::string casos[] = {"", "a\nb", "\xEF\xBB\xBFol\xC3\xA1\r\n\xC3\xA7\r\n", "c\xE7\xE3o\x80\x81\n", std::string("\xFF\xFEo\0\r\0\n\0", 8), std::string("\xFE\xFF\0o\0\n", 6), "a\r\nb\nc\r\n", "a\rb", "\xEF\xBB\xBF\xFF", "x\r\n\r\n"};
    for (auto& b : casos) { Formato f; Str t = decodificar(b, f); OK(codificar(t, f) == b); }
    { Formato f; decodificar("c\xE7", f); OK(codificar(L"ç漢", f) == utf8(L"ç漢")); }

    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    Str arq = Str(tmp) + L"lauda-teste-ação.md";
    std::string b;
    DeleteFileW(arq.c_str());
    OK(gravarBytes(arq, "um")); OK(lerBytes(arq, b) && b == "um");
    OK(gravarBytes(arq, "dois mais longo")); OK(gravarBytes(arq, "3")); OK(lerBytes(arq, b) && b == "3");
    SetFileAttributesW(arq.c_str(), FILE_ATTRIBUTE_READONLY); OK(!gravarBytes(arq, "nao")); SetFileAttributesW(arq.c_str(), FILE_ATTRIBUTE_NORMAL); OK(lerBytes(arq, b) && b == "3");
    { HANDLE h = CreateFileW(arq.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0); OK(gravarBytes(arq, "4")); CloseHandle(h); OK(lerBytes(arq, b) && b == "4"); }
    OK(GetFileAttributesW((Str(tmp) + L".lauda-" + std::to_wstring(GetCurrentProcessId()) + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES);
    DeleteFileW(arq.c_str());

    auto c = cl(L"---\ntags: [a]\n---\n# T #\n\ntexto\nmais\n- a\n  - b\n    cont\n1. um\n- [x] f\n> [!note] q\n> - z\n```js\n/* a\nb */\n```\nTit\n---\n***\n| a | b |\n|:-|-:|\n| 1 | 2 |\n\n    cod\n<div>\n[r]: http://x \"t\"");
    OK(c[0].tipo == Tipo::FrenteMarca && c[1].tipo == Tipo::Frente && c[2].tipo == Tipo::FrenteMarca);
    OK(c[3].tipo == Tipo::Titulo && c[3].nivel == 1 && c[3].prefixo == 2 && c[3].sufixo == 2);
    OK(c[5].tipo == Tipo::Texto && !c[5].continua && c[6].continua);
    OK(c[7].marca == Marca::Ponto && c[7].recuo == 1 && c[7].prefixo == 2);
    OK(c[8].marca == Marca::Ponto && c[8].recuo == 2 && c[9].recuo == 2 && c[9].continua);
    OK(c[10].marca == Marca::Numero && c[10].recuo == 1);
    OK(c[11].marca == Marca::Feita && c[11].prefixo == 6);
    OK(c[12].citacao == 1 && c[12].prefixo == 2 && c[13].marca == Marca::Ponto && c[13].citacao == 1);
    OK(c[14].tipo == Tipo::CercaAbre && c[15].tipo == Tipo::Codigo && !c[15].comentario && c[16].comentario && c[17].tipo == Tipo::CercaFecha);
    OK(c[18].tipo == Tipo::Titulo && c[18].nivel == 2 && c[19].tipo == Tipo::Sublinhado && c[20].tipo == Tipo::Regua);
    OK(c[21].tipo == Tipo::Tabela && c[21].nivel == 1 && c[22].tipo == Tipo::TabelaDelim && c[23].tipo == Tipo::Tabela);
    OK(c[25].tipo == Tipo::Recuado && c[25].prefixo == 4);
    OK(c[26].tipo == Tipo::Html);
    OK(cl(L"---\n\ntexto")[0].tipo == Tipo::Regua);
    OK(cl(L"* a\n    * b")[1].recuo == 2);
    OK(cl(L"1. a\n\n   ```\n   x\n   ```\n2. b")[3].prefixo == 3);
    OK(cl(L"#semespaco")[0].tipo == Tipo::Texto);
    OK(cl(L"- a\n\ntexto")[2].recuo == 0);

    OK(visto(L"a **b** *c* ~~d~~ `e` [f](g) \\*h") == L"a b c d e f *h");
    OK(visto(L"R$ 10 e R$ 20, snake_case_longa, 2 * 3 * 4") == L"R$ 10 e R$ 20, snake_case_longa, 2 * 3 * 4");
    OK(visto(L"***x*** __y__ _z_") == L"x y z");
    OK(tem(L"**a *b* c**", Negrito, L"a *b* c") && tem(L"**a *b* c**", Italico, L"b"));
    OK(visto(L"[[nota|apelido]] [[n]]") == L"apelido n");
    OK(visto(L"![alt](a%20b.png \"t\") [x](<a b>)") == L"alt x");
    OK(visto(L"[r][] [R] [n]", {{L"r", L"u"}}) == L"r R [n]");
    OK(tem(L"veja https://a.b/c_d_e.", Link, L"https://a.b/c_d_e"));
    OK(tem(L"`a*b*`", CodigoI, L"a*b*") && !tem(L"`a*b*`", Italico, L"b"));
    OK(tem(L"**linha\noutra**", Negrito, L"linha\noutra"));
    OK(visto(L"[a (b)](u(v)w)") == L"a (b)");
    OK(celulas(L"| a \\| b |  | c|").size() == 3 && celulas(L"a|b").size() == 2);
    OK((alinhamentos(L"|:-:|--:|---|") == std::vector<int>{1, 2, 0}));
    for (Vis lixo : {L"[", L"![", L"[[", L"**", L"`", L"<", L"\\", L"[a](", L"|", L"[](", L"![[a", L"~~~~", L"*_*_*"}) { analisar(lixo, {}); cl(Str(lixo)); celulas(lixo); realcar(lixo, L"js", false); }

    Str g;
    for (int i = 0; i < 20000; i++) g += i % 7 ? L"- item **forte** com `codigo` e [link](x)\n" : L"\n## Titulo\n\n";
    LARGE_INTEGER q, x, y; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&x); cl(g); QueryPerformanceCounter(&y);
    printf("classificar %zu KB: %.1f ms\n", g.size() * 2 / 1024, (y.QuadPart - x.QuadPart) * 1000.0 / q.QuadPart);
    printf("%d de %d passaram\n", total - falhas, total);
    return falhas != 0;
}
