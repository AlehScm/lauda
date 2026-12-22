#include "arquivo.h"
#include "editor.h"
#include "extras.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>

namespace {

constexpr wchar_t CLASSE[] = L"LaudaJanela";
constexpr UINT_PTR T_RASCUNHO = 1, T_SUMARIO = 2, T_DISCO = 3, T_SALVO = 4, T_NOVIDADE = 5, T_INSTALAR = 6;
UINT WM_PREFS;

struct Botao { RECT r; int cmd; Str txt, dica; bool icone = true, ativo = false, borda = false; };
struct Secao { int pos, linha, nivel; Str txt; };
enum Aviso { Nenhum, Disco, Recuperado, Nova, Baixando };

HWND h, hBusca, hTroca, hDica;
Editor ed;
Prefs pf;
Str caminho, salvo;
Formato fmt;
std::string bytesDisco, avisado;
Rascunho ras;
bool sujo = false, escuro = false, buscaAberta = false, trocaAberta = false, casoExato = false, restaurado = false;
Aviso aviso = Nenhum;
Str avisoTxt;
Novidade nova;
Str instalador;
HANDLE vigia = INVALID_HANDLE_VALUE;
std::vector<Botao> bots;
std::vector<Secao> secs;
int secAtual = -1, sobre = -1, sobreSec = -1, dicas = 0;
float rolSum = 0;
Com<ID2D1RenderTarget> rt;
Com<ID2D1SolidColorBrush> pin;
HFONT fonteEdit;
HBRUSH fundoEdit;
Str msgEstado;
RECT rBarra, rBusca, rAviso, rSum, rEd;

float K() { return GetDpiForWindow(h) / 96.f; }
int px(float v) { return int(v * K() + .5f); }

// ---------------------------------------------------------------- diálogos

int perguntar(const wchar_t* titulo, const Str& texto, std::initializer_list<const wchar_t*> botoes, PCWSTR icone = nullptr) {
    std::vector<TASKDIALOG_BUTTON> b;
    int i = 100;
    for (auto t : botoes) b.push_back({i++, t});
    TASKDIALOGCONFIG c{};
    c.cbSize = sizeof c;
    c.hwndParent = h;
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    c.pszWindowTitle = L"Lauda";
    c.pszMainInstruction = titulo;
    c.pszContent = texto.c_str();
    c.pButtons = b.data();
    c.cButtons = (UINT)b.size();
    c.pszMainIcon = icone;
    int r = 0;
    TaskDialogIndirect(&c, &r, nullptr, nullptr);
    return r >= 100 ? r - 100 : -1;
}

void erro(const Str& titulo, DWORD e) {
    Str m;
    switch (e) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: m = L"O arquivo não existe mais nesse lugar."; break;
    case ERROR_ACCESS_DENIED: case ERROR_WRITE_PROTECT: m = L"O arquivo está protegido ou é somente leitura."; break;
    case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: m = L"Outro programa está usando o arquivo. Feche-o e tente de novo."; break;
    case ERROR_DISK_FULL: m = L"O disco está cheio."; break;
    case ERROR_FILE_TOO_LARGE: m = L"O arquivo passa de 256 MB."; break;
    default: { wchar_t b[400]; DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, b, 400, nullptr); m = n ? Str(b, n) : L"Erro " + std::to_wstring(e); }
    }
    perguntar(titulo.c_str(), m, {L"OK"}, TD_ERROR_ICON);
}

Str rotulo() { return caminho.empty() ? L"Sem título" : nomeDe(caminho); }

// ---------------------------------------------------------------- estado do documento

HANDLE hashDe(const Str& c) {
    unsigned long long x = 1469598103934665603ull;
    for (wchar_t k : minusculas(c)) { x ^= k; x *= 1099511628211ull; }
    return (HANDLE)(x | 1);
}

void tituloJanela() {
    SetWindowTextW(h, ((sujo ? L"• " : L"") + rotulo() + L" - Lauda").c_str());
    if (caminho.empty()) RemovePropW(h, L"LaudaArquivo");
    else SetPropW(h, L"LaudaArquivo", hashDe(caminho));
}

void vigiar() {
    if (vigia != INVALID_HANDLE_VALUE) FindCloseChangeNotification(vigia);
    vigia = caminho.empty() ? INVALID_HANDLE_VALUE : FindFirstChangeNotificationW(pastaDe(caminho).c_str(), FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_FILE_NAME);
}

void leiaute();
void redesenhar() { InvalidateRect(h, nullptr, FALSE); }

void conferirSujo() {
    bool s = ed.t.size() != salvo.size() || ed.t != salvo;
    if (s != sujo) { sujo = s; tituloJanela(); redesenhar(); }
    if (sujo) SetTimer(h, T_RASCUNHO, 1500, nullptr);
    else { KillTimer(h, T_RASCUNHO); ras.apagar(); }
}

void lembrar(const Str& c) {
    mudarPrefs([&](Prefs& p) {
        std::erase_if(p.recentes, [&](const Str& r) { return mesmoCaminho(r, c); });
        p.recentes.insert(p.recentes.begin(), c);
        if (p.recentes.size() > 10) p.recentes.resize(10);
    });
}

void mostrarAviso(Aviso a, const Str& t = L"") { aviso = a; avisoTxt = t; leiaute(); }

bool carregar(const Str& c, bool manter = false) {
    DWORD e = 0;
    std::string b;
    if (!lerBytes(c, b, &e)) { erro(L"Não foi possível abrir " + nomeDe(c), e); return false; }
    caminho = c;
    bytesDisco = std::move(b);
    avisado.clear();
    salvo = decodificar(bytesDisco, fmt);
    ed.pasta = pastaDe(c);
    ed.carregar(salvo, manter);
    sujo = false;
    ras.apagar();
    tituloJanela();
    vigiar();
    if (aviso == Disco || aviso == Recuperado) aviso = Nenhum;
    SetTimer(h, T_SUMARIO, 1, nullptr);
    leiaute();
    return true;
}

HWND janelaCom(const Str& c) {
    struct D { HANDLE k; HWND r; } d{hashDe(c), nullptr};
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        wchar_t n[32];
        auto d = (D*)p;
        if (GetClassNameW(w, n, 32) && !wcscmp(n, CLASSE) && GetPropW(w, L"LaudaArquivo") == d->k) { d->r = w; return FALSE; }
        return TRUE;
    }, (LPARAM)&d);
    return d.r;
}

void focar(HWND w) { if (IsIconic(w)) ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }

void lancar(const Str& args) {
    wchar_t exe[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    Str l = L"\"" + Str(exe) + L"\" " + args;
    STARTUPINFOW s{sizeof s};
    PROCESS_INFORMATION p{};
    if (CreateProcessW(exe, l.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s, &p)) { AllowSetForegroundWindow(p.dwProcessId); CloseHandle(p.hThread); CloseHandle(p.hProcess); }
}

void abrir(const Str& c) {
    if (HWND w = janelaCom(c)) { focar(w); return; }
    if (!existe(c)) {
        mudarPrefs([&](Prefs& p) { std::erase_if(p.recentes, [&](const Str& r) { return mesmoCaminho(r, c); }); });
        erro(L"Não foi possível abrir " + nomeDe(c), ERROR_FILE_NOT_FOUND);
        return;
    }
    if (caminho.empty() && !sujo && ed.t.empty()) { if (carregar(c)) lembrar(c); }
    else lancar(L"\"" + c + L"\"");
}

const COMDLG_FILTERSPEC FILTRO[] = {{L"Markdown", L"*.md;*.markdown;*.mdown;*.mkd;*.txt"}, {L"Todos os arquivos", L"*.*"}};

void abrirDialogo() {
    Com<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), (void**)d.put()))) return;
    d->SetFileTypes(2, FILTRO);
    d->SetOptions(FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    if (d->Show(h) != S_OK) return;
    Com<IShellItemArray> v;
    DWORD n = 0;
    if (FAILED(d->GetResults(v.put()))) return;
    v->GetCount(&n);
    for (DWORD i = 0; i < n; i++) {
        Com<IShellItem> it;
        PWSTR p = nullptr;
        if (SUCCEEDED(v->GetItemAt(i, it.put())) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { abrir(p); CoTaskMemFree(p); }
    }
}

Str ondeSalvar(const COMDLG_FILTERSPEC* f, UINT nf, const wchar_t* ext) {
    Com<IFileSaveDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileSaveDialog), (void**)d.put()))) return L"";
    d->SetFileTypes(nf, f);
    d->SetDefaultExtension(ext);
    d->SetOptions(FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    Str n;
    if (!caminho.empty()) {
        n = nomeDe(caminho);
        n = n.substr(0, n.rfind(L'.'));
        Com<IShellItem> p;
        if (SUCCEEDED(SHCreateItemFromParsingName(pastaDe(caminho).c_str(), nullptr, __uuidof(IShellItem), (void**)p.put()))) d->SetFolder(p);
    } else if (!secs.empty()) n = secs[0].txt.substr(0, 80);
    std::erase_if(n, [](wchar_t c) { return c < 32 || wcschr(L"\\/:*?\"<>|`", c); });
    d->SetFileName((n.empty() ? L"Sem título" : n).c_str());
    Com<IShellItem> r;
    PWSTR p = nullptr;
    if (d->Show(h) != S_OK || FAILED(d->GetResult(r.put())) || FAILED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) return L"";
    Str s = p;
    CoTaskMemFree(p);
    return s;
}

void refazerSumario();

bool salvar(bool como) {
    Str dest = caminho;
    if (como || dest.empty()) {
        refazerSumario();
        dest = ondeSalvar(FILTRO, 2, L"md");
        if (dest.empty()) return false;
    } else {
        std::string atual;
        if (lerBytes(dest, atual) && atual != bytesDisco && perguntar((nomeDe(dest) + L" foi alterado por outro programa").c_str(), L"Salvar agora apaga as alterações feitas fora do Lauda.", {L"Salvar por cima", L"Cancelar"}, TD_WARNING_ICON) != 0) return false;
    }
    std::string b = codificar(ed.t, fmt);
    DWORD e = 0;
    if (!gravarBytes(dest, b, &e)) { erro(L"Não foi possível salvar o arquivo", e); return false; }
    bool mudou = !mesmoCaminho(dest, caminho);
    caminho = dest;
    bytesDisco = std::move(b);
    avisado.clear();
    salvo = ed.t;
    if (mudou) { ed.pasta = pastaDe(dest); ed.invalidarTudo(); vigiar(); lembrar(dest); }
    if (aviso == Disco || aviso == Recuperado) mostrarAviso(Nenhum);
    sujo = true;
    conferirSujo();
    tituloJanela();
    msgEstado = L"Salvo";
    SetTimer(h, T_SALVO, 1800, nullptr);
    redesenhar();
    return true;
}

bool podeFechar() {
    conferirSujo();
    if (!sujo) return true;
    int r = perguntar((L"Salvar as alterações em " + rotulo() + L"?").c_str(), L"Se você não salvar, as alterações serão perdidas.", {L"Salvar", L"Não salvar", L"Cancelar"});
    if (r == 0) return salvar(false);
    if (r != 1) return false;
    ras.apagar();
    return true;
}

void conferirDisco() {
    std::string b;
    if (caminho.empty() || !lerBytes(caminho, b) || b == bytesDisco || b == avisado) return;
    conferirSujo();
    if (!sujo) { carregar(caminho, true); return; }
    avisado = b;
    mostrarAviso(Disco, L"Este arquivo foi alterado por outro programa.");
}

// ---------------------------------------------------------------- links e imagens

Str relativo(const Str& arq) {
    wchar_t r[MAX_PATH * 2];
    Str c = arq;
    if (PathRelativePathToW(r, ed.pasta.c_str(), FILE_ATTRIBUTE_DIRECTORY, arq.c_str(), 0)) { c = r; if (c.starts_with(L".\\")) c = c.substr(2); }
    std::string o;
    for (char k : utf8(c)) {
        if (k == '\\') o += '/';
        else if (strchr(" ()%#?<>", k)) { char x[4]; snprintf(x, 4, "%%%02X", (unsigned char)k); o += x; }
        else o += k;
    }
    return (c.size() > 1 && c[1] == L':' ? L"file:///" : L"") + largo(o);
}

bool exigirCaminho() {
    if (!caminho.empty()) return true;
    if (perguntar(L"Salve o documento antes de pôr imagens", L"A imagem fica guardada ao lado do arquivo .md, então ele precisa existir primeiro.", {L"Salvar agora", L"Cancelar"}) != 0) return false;
    return salvar(false);
}

Str guardarImagem(const Str& nome, const std::string& dados) {
    if (!exigirCaminho()) return L"";
    Str p = ed.pasta + L"\\imagens";
    CreateDirectoryW(p.c_str(), nullptr);
    size_t k = nome.rfind(L'.');
    Str c = p + L"\\" + nome;
    for (int i = 2; existe(c); i++) c = p + L"\\" + nome.substr(0, k) + L"-" + std::to_wstring(i) + nome.substr(k);
    DWORD e = 0;
    if (!gravarBytes(c, dados, &e)) { erro(L"Não foi possível guardar a imagem", e); return L""; }
    return relativo(c);
}

void escolherImagem() {
    if (!exigirCaminho()) return;
    Com<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), (void**)d.put()))) return;
    COMDLG_FILTERSPEC f{L"Imagens", L"*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp;*.avif;*.svg"};
    d->SetFileTypes(1, &f);
    Com<IShellItem> r;
    PWSTR p = nullptr;
    if (d->Show(h) != S_OK || FAILED(d->GetResult(r.put())) || FAILED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) return;
    Str c = p, n = nomeDe(c);
    CoTaskMemFree(p);
    ed.inserirImagem(relativo(c), n.substr(0, n.rfind(L'.')));
}

Str ancora(Vis s) {
    Str r;
    for (wchar_t c : minusculas(s)) { if (IsCharAlphaNumericW(c) || c == L'_' || c == L'-') r += c; else if (c == L' ') r += L'-'; }
    return r;
}

void abrirLink(const Str& url) {
    Str m = minusculas(url);
    if (m.starts_with(L"http://") || m.starts_with(L"https://") || m.starts_with(L"mailto:")) { ShellExecuteW(h, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL); return; }
    std::string dec;
    std::string b = utf8(url);
    for (size_t i = 0; i < b.size(); i++) {
        if (b[i] == '%' && i + 2 < b.size() && isxdigit((unsigned char)b[i + 1]) && isxdigit((unsigned char)b[i + 2])) { dec += (char)strtol(b.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else dec += b[i];
    }
    Str u = largo(dec);
    if (u.starts_with(L"file:///")) u = u.substr(8);
    if (u.starts_with(L"#")) {
        refazerSumario();
        for (auto& s : secs) if (ancora(s.txt) == ancora(u.substr(1))) { ed.irPara(s.pos, true); return; }
        return;
    }
    if (u.find(L"://") != Str::npos || u.starts_with(L"\\\\") || u.starts_with(L"//") || ed.pasta.empty()) return;
    if (size_t p = u.find(L'#'); p != Str::npos) u = u.substr(0, p);
    for (auto& c : u) if (c == L'/') c = L'\\';
    Str c = u.size() > 1 && u[1] == L':' ? u : ed.pasta + L"\\" + u;
    wchar_t full[MAX_PATH * 4];
    if (GetFullPathNameW(c.c_str(), ARRAYSIZE(full), full, nullptr)) c = full;
    if (!existe(c) && existe(c + L".md")) c += L".md";
    if (!existe(c)) { erro(L"Não foi possível abrir " + nomeDe(c), ERROR_FILE_NOT_FOUND); return; }
    if (ehMd(c)) { if (caminho.empty()) abrir(c); else if (HWND w = janelaCom(c)) focar(w); else lancar(L"\"" + c + L"\""); }
    else ShellExecuteW(h, L"open", L"explorer.exe", (L"/select,\"" + c + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------- sumário

void refazerSumario() {
    secs.clear();
    for (int i = 0; i < (int)ed.ls.size(); i++) {
        auto& L = ed.ls[i];
        if (L.info.tipo != Tipo::Titulo || L.info.continua) continue;
        int a = L.ini + std::min(L.len, L.info.prefixo), b = std::max(a, L.fim() - L.info.sufixo);
        Vis s = Vis(ed.t).substr(a, b - a);
        std::vector<bool> oc(s.size());
        for (auto& e : analisar(s, ed.refs)) { for (int k = e.ini; k < e.abre; k++) oc[k] = true; for (int k = e.fecha; k < e.fim; k++) oc[k] = true; }
        Str t;
        for (size_t k = 0; k < s.size(); k++) if (!oc[k]) t += s[k];
        if (!t.empty()) secs.push_back({a, i, L.info.nivel, t});
    }
}

void marcarSumario() {
    int l = ed.linhaNoTopo() + 2, s = secs.empty() ? -1 : 0;
    for (int i = 0; i < (int)secs.size(); i++) if (secs[i].linha <= l) s = i;
    if (s != secAtual) { secAtual = s; InvalidateRect(h, &rSum, FALSE); }
}

// ---------------------------------------------------------------- desenho

void leiaute() {
    RECT c;
    GetClientRect(h, &c);
    int W = c.right, y = 0, m = px(6), b = px(32), alt = px(44);
    bots.clear();
    rBarra = {0, 0, W, alt};
    int by = (alt - b) / 2, x = m;
    auto bot = [&](int cmd, const wchar_t* t, const wchar_t* d, bool ic = true, float larg = 32) { bots.push_back({{x, by, x + px(larg), by + b}, cmd, t, d, ic}); x += px(larg) + px(2); };
    auto sep = [&] { x += px(8); };
    int dirCod = px(ed.bruto ? 92.f : 76.f);
    bot(cMenu, L"\xE700", L"Menu (Alt)");
    bot(cSumario, L"\xE90C", L"Sumário (Ctrl+\\)");
    int lim = W - dirCod - m - px(8);
    if (!ed.bruto) {
        sep();
        static const wchar_t* nomes[] = {L"Texto", L"Título 1", L"Título 2", L"Título 3", L"Título 4", L"Título 5", L"Título 6"};
        Estado e = ed.estado();
        bot(cTitulos, nomes[std::clamp(e.nivel, 0, 6)], L"Tipo de texto (Ctrl+1 a Ctrl+6)", false, 88);
        sep();
        struct I { int c; const wchar_t* t; const wchar_t* d; bool ic; bool at; int sep; };
        const I it[] = {
            {cNegrito, L"\xE8DD", L"Negrito (Ctrl+B)", true, (e.est & Negrito) != 0, 0},
            {cItalico, L"\xE8DB", L"Itálico (Ctrl+I)", true, (e.est & Italico) != 0, 0},
            {cRiscado, L"\xEDE0", L"Riscado", true, (e.est & Riscado) != 0, 0},
            {cCodigoI, L"\xE943", L"Código no texto (Ctrl+E)", true, (e.est & CodigoI) != 0, 1},
            {cLista, L"\xE8FD", L"Lista", true, e.marca == Marca::Ponto, 0},
            {cNumerada, L"1.", L"Lista numerada", false, e.marca == Marca::Numero, 0},
            {cTarefas, L"\xE9D5", L"Lista de tarefas", true, e.marca == Marca::Aberta, 1},
            {cLink, L"\xE71B", L"Link (Ctrl+K)", true, (e.est & Link) != 0, 0},
            {cTabela, L"\xF0E2", L"Tabela", true, e.tabela, 0},
            {cImagem, L"\xE8B9", L"Imagem", true, false, 0},
            {cBloco, L"\xE756", L"Bloco de código", true, e.bloco, 0},
            {cCitacao, L"\xE9B1", L"Citação", true, e.citacao, 0},
            {cRegua, L"\xE738", L"Linha divisória", true, false, 0},
        };
        for (auto& i : it) {
            if (x + b > lim) break;
            bot(i.c, i.t, i.d, i.ic);
            bots.back().ativo = i.at;
            if (i.sep) sep();
        }
    }
    x = W - dirCod - m;
    bot(cBruto, ed.bruto ? L"Formatado" : L"Código", L"Alternar entre texto formatado e código Markdown (Ctrl+/)", false, ed.bruto ? 92 : 76);
    y = alt;

    rAviso = {0, y, W, y};
    if (aviso) {
        rAviso.bottom = y += px(44);
        by = rAviso.top + px(7);
        b = px(30);
        x = W - m;
        auto dir = [&](int cmd, const wchar_t* t, float l) { x -= px(l) + px(6); bots.push_back({{x, by, x + px(l), by + b}, cmd, t, L"", false, false, true}); };
        if (aviso == Disco) { dir(cAviso2, L"Continuar com o meu texto", 190); dir(cAviso1, L"Recarregar", 96); }
        if (aviso == Recuperado) { dir(cAviso2, L"Descartar", 88); dir(cAviso1, L"Manter", 76); }
        if (aviso == Nova) { dir(cAviso2, L"Depois", 76); dir(cAviso1, L"Baixar e instalar", 132); }
        rAviso.right = x - px(8);
    }
    rBusca = {0, y, W, y};
    if (buscaAberta) {
        by = y + px(7);
        b = px(30);
        int lc = std::clamp(W - px(330), px(120), px(300));
        x = px(12);
        MoveWindow(hBusca, x + px(8), by + px(6), lc - px(16), px(20), TRUE);
        x += lc + px(86);
        auto bb = [&](int cmd, const wchar_t* t, const wchar_t* d, bool ic, float l) { bots.push_back({{x, by, x + px(l), by + b}, cmd, t, d, ic, false, !ic && cmd != cBuscaCaso}); x += px(l) + px(4); };
        bb(cBuscaAnt, L"\xE70E", L"Anterior (Shift+Enter)", true, 30);
        bb(cBuscaProx, L"\xE70D", L"Próximo (Enter)", true, 30);
        bb(cBuscaCaso, L"Aa", L"Diferenciar maiúsculas de minúsculas", false, 34);
        bots.back().ativo = casoExato;
        bb(cSubstituir, L"\xE8AB", L"Substituir (Ctrl+H)", true, 30);
        bots.back().ativo = trocaAberta;
        bb(cBuscaFecha, L"\xE711", L"Fechar (Esc)", true, 30);
        y += px(44);
        if (trocaAberta) {
            by = y;
            x = px(12);
            MoveWindow(hTroca, x + px(8), by + px(6), lc - px(16), px(20), TRUE);
            x += lc + px(8);
            bb(cBuscaTroca, L"Substituir", L"Substituir este e ir ao próximo (Enter)", false, 88);
            bb(cBuscaTodos, L"Substituir todos", L"", false, 124);
            y += px(38);
        }
        rBusca.bottom = y;
    }
    ShowWindow(hBusca, buscaAberta ? SW_SHOW : SW_HIDE);
    ShowWindow(hTroca, buscaAberta && trocaAberta ? SW_SHOW : SW_HIDE);

    int ls = pf.sumario && !ed.bruto && W >= px(720) ? px(232) : 0;
    rSum = {0, y, ls, c.bottom};
    rEd = {ls, y, W, c.bottom};
    MoveWindow(ed.h, ls, y, W - ls, std::max(0L, c.bottom - y), TRUE);

    for (int i = 0; i < dicas; i++) { TTTOOLINFOW t{sizeof t}; t.hwnd = h; t.uId = i; SendMessageW(hDica, TTM_DELTOOLW, 0, (LPARAM)&t); }
    dicas = 0;
    for (auto& k : bots) if (!k.dica.empty()) {
        TTTOOLINFOW t{sizeof t};
        t.uFlags = TTF_SUBCLASS;
        t.hwnd = h;
        t.uId = dicas++;
        t.rect = k.r;
        t.lpszText = k.dica.data();
        SendMessageW(hDica, TTM_ADDTOOLW, 0, (LPARAM)&t);
    }
    sobre = -1;
    redesenhar();
}

void pintar() {
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    RECT c;
    GetClientRect(h, &c);
    if (!rt && c.right && c.bottom) {
        Com<ID2D1HwndRenderTarget> r;
        auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
        if (SUCCEEDED(G.d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(h, D2D1::SizeU(c.right, c.bottom), D2D1_PRESENT_OPTIONS_IMMEDIATELY), r.put()))) { r->QueryInterface(__uuidof(ID2D1RenderTarget), (void**)rt.put()); rt->CreateSolidColorBrush(corF(0), pin.put()); }
    }
    if (rt) {
        const Cores& C = coresDe(escuro);
        float k = K();
        auto pi = [&](UINT x, float a = 1) { pin->SetColor(corF(x, a)); return (ID2D1Brush*)pin; };
        auto rf = [](const RECT& r) { return D2D1::RectF((float)r.left, (float)r.top, (float)r.right, (float)r.bottom); };
        auto texto = [&](Vis s, IDWriteTextFormat* f, D2D1_RECT_F r, UINT cor) { rt->DrawText(s.data(), (UINT32)s.size(), f, r, pi(cor), D2D1_DRAW_TEXT_OPTIONS_CLIP); };
        rt->BeginDraw();
        rt->Clear(corF(C.mesa));
        auto fi = G.formato(G.fIcone, 16 * k), ft = G.formato(G.fTexto, 13.5f * k), fs = G.formato(G.fTexto, 13.5f * k, 600);
        for (IDWriteTextFormat* f : {(IDWriteTextFormat*)fi, (IDWriteTextFormat*)ft, (IDWriteTextFormat*)fs}) {
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
            Com<IDWriteInlineObject> el;
            G.dw->CreateEllipsisTrimmingSign(f, el.put());
            f->SetTrimming(&t, el);
        }
        if (aviso) { rt->FillRectangle({0, (float)rAviso.top, (float)c.right, (float)rAviso.bottom}, pi(C.lapisFraco)); auto r = rf(rAviso); r.left = 14 * k; texto(avisoTxt, ft, r, C.tinta); }
        if (buscaAberta) {
            for (HWND e : {hBusca, hTroca}) {
                if (e == hTroca && !trocaAberta) continue;
                RECT r;
                GetWindowRect(e, &r);
                MapWindowPoints(nullptr, h, (POINT*)&r, 2);
                D2D1_ROUNDED_RECT q{{r.left - 8 * k, r.top - 6 * k, r.right + 8 * k, r.bottom + 4 * k}, 5 * k, 5 * k};
                rt->FillRoundedRectangle(q, pi(C.papel));
                rt->DrawRoundedRectangle(q, pi(GetFocus() == e ? C.lapis : C.linha), k);
            }
            RECT r;
            GetWindowRect(hBusca, &r);
            MapWindowPoints(nullptr, h, (POINT*)&r, 2);
            Str s = GetWindowTextLengthW(hBusca) == 0 ? L"" : ed.achados.empty() ? L"Nada" : std::to_wstring(ed.achadoAtual + 1) + L" de " + std::to_wstring(ed.achados.size());
            texto(s, ft, {r.right + 16 * k, r.top - 6 * k, r.right + 92 * k, r.bottom + 4 * k}, C.fraca);
        }
        ft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fi->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        for (int i = 0; i < (int)bots.size(); i++) {
            auto& b = bots[i];
            D2D1_ROUNDED_RECT q{rf(b.r), 5 * k, 5 * k};
            bool at = b.ativo || (b.cmd == cSumario && rSum.right > 0);
            if (b.borda) { rt->FillRoundedRectangle(q, pi(C.papel)); rt->DrawRoundedRectangle(q, pi(C.linha), k); }
            if (b.ativo) rt->FillRoundedRectangle(q, pi(C.lapisFraco));
            if (i == sobre) rt->FillRoundedRectangle(q, pi(C.tinta, .09f));
            auto r = rf(b.r);
            if (b.cmd == cTitulos) {
                ft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                texto(b.txt, ft, {r.left + 8 * k, r.top, r.right - 20 * k, r.bottom}, C.tinta);
                ft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                auto f2 = G.formato(G.fIcone, 9 * k);
                f2->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                texto(L"\xE70D", f2, {r.right - 18 * k, r.top, r.right, r.bottom}, C.fraca);
            } else texto(b.txt, b.icone ? fi : ft, r, at ? C.lapis : C.tinta);
        }
        Str est = !msgEstado.empty() ? msgEstado : sujo ? L"Não salvo" : L"";
        if (!est.empty() && !bots.empty()) {
            int dir = 0, esq = 0;
            for (auto& b : bots) { if (b.cmd == cBruto) dir = b.r.left; else if (b.r.top < rBarra.bottom) esq = std::max(esq, (int)b.r.right); }
            if (dir - esq > px(76)) { ft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING); texto(est, ft, {(float)esq, 0, dir - 8 * k, (float)rBarra.bottom}, C.lapis); }
        }
        if (rSum.right > 0) {
            rt->PushAxisAlignedClip(rf(rSum), D2D1_ANTIALIAS_MODE_ALIASED);
            ft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            float ah = 30 * k, y = rSum.top + 8 * k - rolSum;
            int menor = 6;
            for (auto& s : secs) menor = std::min(menor, s.nivel);
            for (int i = 0; i < (int)secs.size(); i++, y += ah) {
                if (y + ah < rSum.top || y > rSum.bottom) continue;
                if (i == sobreSec) rt->FillRoundedRectangle({{8 * k, y, rSum.right - 8 * k, y + ah}, 5 * k, 5 * k}, pi(C.tinta, .07f));
                texto(secs[i].txt, i == secAtual ? fs : ft, {(18 + (secs[i].nivel - menor) * 14) * k, y, rSum.right - 14 * k, y + ah}, i == secAtual ? C.lapis : i == sobreSec ? C.tinta : C.fraca);
            }
            if (secs.empty()) { ft->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP); texto(L"Os títulos do documento aparecem aqui.", ft, {18 * k, rSum.top + 8 * k, rSum.right - 14 * k, rSum.top + 60 * k}, C.fraca); }
            rt->PopAxisAlignedClip();
        } else rt->FillRectangle({0, rEd.top - k, (float)c.right, (float)rEd.top}, pi(C.linha));
        if (rt->EndDraw() == D2DERR_RECREATE_TARGET) { pin.solta(); rt.solta(); redesenhar(); }
    }
    EndPaint(h, &ps);
}

// ---------------------------------------------------------------- tema

void aplicarTema() {
    pf = lerPrefs();
    escuro = pf.tema == 2;
    if (pf.tema == 0) { DWORD v = 1, n = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n); escuro = v == 0; }
    // Menus escuros: o Windows só expõe isto por número no uxtheme.
    if (HMODULE u = GetModuleHandleW(L"uxtheme.dll")) {
        if (auto f = (int(WINAPI*)(int))(void*)GetProcAddress(u, MAKEINTRESOURCEA(135))) f(escuro ? 2 : 3);
        if (auto f = (void(WINAPI*)())(void*)GetProcAddress(u, MAKEINTRESOURCEA(136))) f();
    }
    const Cores& C = coresDe(escuro);
    auto cr = [](UINT c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); };
    BOOL e = escuro;
    COLORREF fundo = cr(C.mesa), txt = cr(C.tinta);
    DwmSetWindowAttribute(h, 20, &e, sizeof e);
    DwmSetWindowAttribute(h, 35, &fundo, sizeof fundo);
    DwmSetWindowAttribute(h, 36, &txt, sizeof txt);
    if (fundoEdit) DeleteObject(fundoEdit);
    fundoEdit = CreateSolidBrush(cr(C.papel));
    SetWindowTheme(hDica, escuro ? L"DarkMode_Explorer" : nullptr, nullptr);
    ed.tema(escuro);
    ed.ajustarEscala(pf.zoom / 100.f);
    InvalidateRect(hBusca, nullptr, TRUE);
    InvalidateRect(hTroca, nullptr, TRUE);
    redesenhar();
}

void fontes() {
    if (fonteEdit) DeleteObject(fonteEdit);
    fonteEdit = CreateFontW(-px(14), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, G.fTexto.c_str());
    SendMessageW(hBusca, WM_SETFONT, (WPARAM)fonteEdit, TRUE);
    SendMessageW(hTroca, WM_SETFONT, (WPARAM)fonteEdit, TRUE);
}

void mudarPref(const std::function<void(Prefs&)>& f) { mudarPrefs(f); pf = lerPrefs(); PostMessageW(HWND_BROADCAST, WM_PREFS, 0, 0); }

// ---------------------------------------------------------------- busca

Str textoDe(HWND e) { Str s(GetWindowTextLengthW(e), 0); GetWindowTextW(e, s.data(), (int)s.size() + 1); return s; }

void abrirBusca(bool troca) {
    DWORD a = 0, b = 0;
    SendMessageW(ed.h, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    bool ja = buscaAberta;
    buscaAberta = true;
    trocaAberta = troca;
    leiaute();
    if (b > a && b - a < 200 && !(ja && GetFocus() != ed.h)) { Str s = ed.t.substr(a, b - a); if (s.find(L'\n') == Str::npos) SetWindowTextW(hBusca, s.c_str()); }
    SetFocus(hBusca);
    SendMessageW(hBusca, EM_SETSEL, 0, -1);
    ed.buscar(textoDe(hBusca), casoExato, true);
    redesenhar();
}

void fecharBusca() {
    if (!buscaAberta) return;
    buscaAberta = trocaAberta = false;
    ed.buscar(L"", false, false);
    SetFocus(ed.h);
    leiaute();
}

LRESULT CALLBACK procBusca(HWND e, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN) {
        if (w == VK_RETURN) { SendMessageW(h, WM_COMMAND, e == hTroca ? cBuscaTroca : GetKeyState(VK_SHIFT) < 0 ? cBuscaAnt : cBuscaProx, 0); return 0; }
        if (w == VK_ESCAPE) { fecharBusca(); return 0; }
        if (w == VK_TAB) { SetFocus(trocaAberta && e == hBusca ? hTroca : e == hTroca ? hBusca : ed.h); return 0; }
        if (w == 'A' && GetKeyState(VK_CONTROL) < 0) { SendMessageW(e, EM_SETSEL, 0, -1); return 0; }
    }
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB || w == 1)) return 0;
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS) redesenhar();
    return DefSubclassProc(e, m, w, l);
}

// ---------------------------------------------------------------- menus e comandos

void menuPrincipal(POINT p) {
    pf = lerPrefs();
    HMENU m = CreatePopupMenu(), r = CreatePopupMenu(), t = CreatePopupMenu(), z = CreatePopupMenu();
    auto add = [](HMENU q, int c, const wchar_t* s, UINT f = 0) { AppendMenuW(q, MF_STRING | f, c, s); };
    auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    for (size_t i = 0; i < pf.recentes.size(); i++) { Str s = pf.recentes[i]; for (size_t k = 0; (k = s.find(L'&', k)) != Str::npos; k += 2) s.insert(k, 1, L'&'); add(r, cRecente + (int)i, s.c_str()); }
    add(m, cNovo, L"Novo\tCtrl+N");
    add(m, cAbrir, L"Abrir…\tCtrl+O");
    AppendMenuW(m, MF_POPUP | (pf.recentes.empty() ? MF_GRAYED : 0), (UINT_PTR)r, L"Abrir recente");
    sep();
    add(m, cSalvar, L"Salvar\tCtrl+S");
    add(m, cSalvarComo, L"Salvar como…\tCtrl+Shift+S");
    add(m, cPdf, L"Exportar PDF…\tCtrl+P");
    sep();
    add(m, cLocalizar, L"Localizar\tCtrl+F");
    add(m, cSubstituir, L"Localizar e substituir\tCtrl+H");
    add(m, cBruto, L"Ver código Markdown\tCtrl+/", ed.bruto ? MF_CHECKED : 0);
    add(m, cSumario, L"Sumário\tCtrl+\\", pf.sumario ? MF_CHECKED : 0);
    sep();
    add(t, cTemaWin, L"Igual ao Windows");
    add(t, cTemaClaro, L"Claro");
    add(t, cTemaEscuro, L"Escuro");
    CheckMenuRadioItem(t, cTemaWin, cTemaEscuro, cTemaWin + pf.tema, MF_BYCOMMAND);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)t, L"Tema");
    add(z, cZoomMais, L"Aumentar\tCtrl++");
    add(z, cZoomMenos, L"Diminuir\tCtrl+-");
    add(z, cZoomNormal, (L"Tamanho normal (agora " + std::to_wstring(pf.zoom) + L"%)\tCtrl+0").c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)z, L"Zoom");
    sep();
    add(m, cAtualizar, L"Procurar atualizações");
    add(m, cSobre, L"Sobre o Lauda");
    add(m, cFechar, L"Fechar\tCtrl+W");
    int c = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, h, nullptr);
    DestroyMenu(m);
    if (c) SendMessageW(h, WM_COMMAND, c, 0);
}

RECT retDe(int cmd) { for (auto& b : bots) if (b.cmd == cmd) return b.r; return {}; }

void exportar() {
    COMDLG_FILTERSPEC f{L"PDF", L"*.pdf"};
    refazerSumario();
    Str d = ondeSalvar(&f, 1, L"pdf");
    if (d.empty()) return;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    msgEstado = L"Exportando…";
    redesenhar();
    UpdateWindow(h);
    HRESULT r = exportarPdf(ed.t, ed.pasta, rotulo(), d);
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    msgEstado = SUCCEEDED(r) ? L"PDF pronto" : L"";
    SetTimer(h, T_SALVO, 2500, nullptr);
    redesenhar();
    if (r == HRESULT_FROM_WIN32(ERROR_INVALID_PRINTER_NAME)) perguntar(L"Falta a impressora de PDF do Windows", L"Ative \"Microsoft Print to PDF\" em Configurações, Aplicativos, Recursos opcionais, Mais recursos do Windows.", {L"OK"}, TD_ERROR_ICON);
    else if (FAILED(r)) erro(L"Não foi possível exportar o PDF", HRESULT_CODE(r));
    else if (!GetEnvironmentVariableW(L"LAUDA_DADOS", nullptr, 0)) ShellExecuteW(h, L"open", L"explorer.exe", (L"/select,\"" + d + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

int outrasJanelas(bool fechar) {
    struct D { int n; bool f; } d{0, fechar};
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        wchar_t n[32];
        auto d = (D*)p;
        if (w != h && GetClassNameW(w, n, 32) && !wcscmp(n, CLASSE)) { d->n++; if (d->f) PostMessageW(w, WM_CLOSE, 0, 0); }
        return TRUE;
    }, (LPARAM)&d);
    return d.n;
}

void comando(int c) {
    if (c >= cRecente && c < cRecente + 10) { pf = lerPrefs(); if (c - cRecente < (int)pf.recentes.size()) abrir(pf.recentes[c - cRecente]); return; }
    switch (c) {
    case cNovo: lancar(L"--novo"); return;
    case cAbrir: abrirDialogo(); return;
    case cSalvar: salvar(false); return;
    case cSalvarComo: salvar(true); return;
    case cPdf: exportar(); return;
    case cFechar: SendMessageW(h, WM_CLOSE, 0, 0); return;
    case cLocalizar: abrirBusca(false); return;
    case cSubstituir: if (buscaAberta && trocaAberta && GetFocus() != ed.h) { trocaAberta = false; leiaute(); } else abrirBusca(true); return;
    case cBruto: ed.modoBruto(!ed.bruto); leiaute(); SetFocus(ed.h); return;
    case cSumario: mudarPref([](Prefs& p) { p.sumario = !p.sumario; }); leiaute(); return;
    case cTemaWin: case cTemaClaro: case cTemaEscuro: mudarPref([&](Prefs& p) { p.tema = c - cTemaWin; }); aplicarTema(); return;
    case cZoomMais: case cZoomMenos: case cZoomNormal:
        mudarPref([&](Prefs& p) { p.zoom = c == cZoomNormal ? 100 : std::clamp(p.zoom + (c == cZoomMais ? 10 : -10), 50, 300); });
        ed.ajustarEscala(pf.zoom / 100.f);
        return;
    case cMenu: { RECT r = retDe(cMenu); POINT p{r.left, r.bottom}; ClientToScreen(h, &p); menuPrincipal(p); return; }
    case cTitulos: {
        HMENU m = CreatePopupMenu();
        const wchar_t* n[] = {L"Texto", L"Título 1\tCtrl+1", L"Título 2\tCtrl+2", L"Título 3\tCtrl+3", L"Título 4\tCtrl+4", L"Título 5\tCtrl+5", L"Título 6\tCtrl+6"};
        for (int i = 0; i < 7; i++) AppendMenuW(m, MF_STRING, cTexto + i, n[i]);
        CheckMenuRadioItem(m, cTexto, cH6, cTexto + ed.estado().nivel, MF_BYCOMMAND);
        RECT r = retDe(cTitulos);
        POINT p{r.left, r.bottom};
        ClientToScreen(h, &p);
        int k = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, h, nullptr);
        DestroyMenu(m);
        if (k) ed.comando(k);
        SetFocus(ed.h);
        return;
    }
    case cImagem: escolherImagem(); SetFocus(ed.h); return;
    case cAtualizar: procurarAtualizacao(h, true); msgEstado = L"Procurando…"; redesenhar(); return;
    case cSobre: perguntar(L"Lauda " VERSAO, L"Editor de Markdown para Windows.\nLicença MIT, Alejandro Monezzi Scarani.\n\ngithub.com/AlehScm/lauda", {L"OK"}); return;
    case cBuscaAnt: ed.proximo(-1); redesenhar(); return;
    case cBuscaProx: ed.proximo(1); redesenhar(); return;
    case cBuscaCaso: casoExato = !casoExato; ed.buscar(textoDe(hBusca), casoExato, true); leiaute(); return;
    case cBuscaTroca: ed.substituir(textoDe(hTroca)); redesenhar(); return;
    case cBuscaTodos: { int n = ed.substituirTodos(textoDe(hTroca)); msgEstado = std::to_wstring(n) + (n == 1 ? L" trocado" : L" trocados"); SetTimer(h, T_SALVO, 2500, nullptr); redesenhar(); return; }
    case cBuscaFecha: fecharBusca(); return;
    case cAviso1:
        if (aviso == Disco) carregar(caminho, true);
        else if (aviso == Nova) { baixarAtualizacao(h, nova); mostrarAviso(Baixando, L"Baixando a versão " + nova.versao + L"…"); }
        else mostrarAviso(Nenhum);
        SetFocus(ed.h);
        return;
    case cAviso2:
        if (aviso == Recuperado) { ras.apagar(); if (caminho.empty()) { ed.carregar(L"", false); conferirSujo(); mostrarAviso(Nenhum); } else carregar(caminho); }
        else mostrarAviso(Nenhum);
        SetFocus(ed.h);
        return;
    }
    if (c >= cSecao && c - cSecao < (int)secs.size()) { ed.irPara(secs[c - cSecao].pos, true); SetFocus(ed.h); marcarSumario(); return; }
    ed.comando(c);
    SetFocus(ed.h);
}

int botaoEm(POINT p) { for (int i = 0; i < (int)bots.size(); i++) if (PtInRect(&bots[i].r, p)) return i; return -1; }
int secaoEm(POINT p) {
    if (!PtInRect(&rSum, p)) return -1;
    float y = p.y - rSum.top - 8 * K() + rolSum;
    int i = y < 0 ? -1 : int(y / (30 * K()));
    return i < (int)secs.size() ? i : -1;
}

LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PREFS && WM_PREFS) { if (h) { Prefs a = pf; pf = lerPrefs(); if (a.tema != pf.tema) aplicarTema(); if (a.zoom != pf.zoom) ed.ajustarEscala(pf.zoom / 100.f); if (a.sumario != pf.sumario) leiaute(); } return 0; }
    switch (m) {
    case WM_SIZE:
        if (rt) { Com<ID2D1HwndRenderTarget> r; rt->QueryInterface(__uuidof(ID2D1HwndRenderTarget), (void**)r.put()); if (r && LOWORD(lp)) r->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp))); }
        if (ed.h && wp != SIZE_MINIMIZED) leiaute();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: pintar(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize = {460, 340}; return 0;
    case WM_SETFOCUS: SetFocus(ed.h); return 0;
    case WM_DPICHANGED: { auto r = (RECT*)lp; fontes(); SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); leiaute(); return 0; }
    case WM_SETTINGCHANGE: if (lp && !wcscmp((LPCWSTR)lp, L"ImmersiveColorSet")) aplicarTema(); return 0;
    case WM_CTLCOLOREDIT: { const Cores& C = coresDe(escuro); SetTextColor((HDC)wp, RGB(C.tinta >> 16 & 255, C.tinta >> 8 & 255, C.tinta & 255)); SetBkColor((HDC)wp, RGB(C.papel >> 16 & 255, C.papel >> 8 & 255, C.papel & 255)); return (LRESULT)fundoEdit; }
    case WM_COMMAND:
        if (lp) { if ((HWND)lp == hBusca && HIWORD(wp) == EN_CHANGE && buscaAberta) { ed.buscar(textoDe(hBusca), casoExato, true); redesenhar(); } return 0; }
        comando(LOWORD(wp));
        return 0;
    case WM_MOUSEMOVE: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int b = botaoEm(p), s = b < 0 ? secaoEm(p) : -1;
        if (b != sobre || s != sobreSec) { sobre = b; sobreSec = s; redesenhar(); TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, w, 0}; TrackMouseEvent(&t); }
        return 0;
    }
    case WM_MOUSELEAVE: sobre = sobreSec = -1; redesenhar(); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int b = botaoEm(p), s = secaoEm(p);
        if (b >= 0) comando(bots[b].cmd);
        else if (s >= 0) comando(cSecao + s);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(w, &p);
        if (PtInRect(&rSum, p)) { float mx = std::max(0.f, secs.size() * 30 * K() + 16 * K() - (rSum.bottom - rSum.top)); rolSum = std::clamp(rolSum - GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 90 * K(), 0.f, mx); redesenhar(); }
        else SendMessageW(ed.h, m, wp, lp);
        return 0;
    }
    case WM_SYSCOMMAND: if ((wp & 0xFFF0) == SC_KEYMENU && (lp == 0 || lp == ' ')) { if (lp == 0) { comando(cMenu); return 0; } } break;
    case WM_TIMER:
        if (wp == T_RASCUNHO) { KillTimer(w, wp); conferirSujo(); KillTimer(w, wp); if (sujo) ras.guardar(caminho, ed.t); }
        else if (wp == T_SUMARIO) { KillTimer(w, wp); refazerSumario(); secAtual = -2; marcarSumario(); redesenhar(); }
        else if (wp == T_DISCO) { KillTimer(w, wp); conferirDisco(); }
        else if (wp == T_SALVO) { KillTimer(w, wp); msgEstado.clear(); redesenhar(); }
        else if (wp == T_NOVIDADE) { KillTimer(w, wp); procurarAtualizacao(w, false); }
        else if (wp == T_INSTALAR && !outrasJanelas(false)) {
            KillTimer(w, wp);
            if (!podeFechar()) { mostrarAviso(Nenhum); return 0; }
            Str a = L"/S /ABRIR=1";
            if ((INT_PTR)ShellExecuteW(nullptr, L"open", instalador.c_str(), a.c_str(), nullptr, SW_SHOWNORMAL) > 32) DestroyWindow(w);
            else mostrarAviso(Nenhum);
        }
        return 0;
    case WM_NOVIDADE: {
        std::unique_ptr<Novidade> n((Novidade*)wp);
        msgEstado.clear();
        if (!n->erro) mudarPrefs([](Prefs& p) { FILETIME f; GetSystemTimeAsFileTime(&f); p.ultimaBusca = ((long long)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000000; });
        if (!n->versao.empty()) { nova = *n; if (aviso == Nenhum || n->manual) mostrarAviso(Nova, L"A versão " + n->versao + L" do Lauda está disponível."); }
        else if (n->manual) perguntar(n->erro ? L"Não foi possível procurar atualizações" : L"Você já tem a versão mais nova", n->erro ? L"Confira a internet e tente de novo." : L"Lauda " VERSAO, {L"OK"});
        redesenhar();
        return 0;
    }
    case WM_BAIXOU: {
        std::unique_ptr<Str> c((Str*)wp);
        if (c->empty()) { mostrarAviso(Nenhum); perguntar(L"Não foi possível baixar a atualização", L"O arquivo não chegou inteiro. Tente de novo mais tarde.", {L"OK"}, TD_ERROR_ICON); return 0; }
        instalador = *c;
        if (outrasJanelas(true)) mostrarAviso(Baixando, L"Feche as outras janelas do Lauda para instalar a atualização.");
        SetTimer(w, T_INSTALAR, 400, nullptr);
        return 0;
    }
    case WM_QUERYENDSESSION: if (sujo) ras.guardar(caminho, ed.t); return TRUE;
    case WM_ENDSESSION: if (wp && sujo) ras.guardar(caminho, ed.t); return 0;
    case WM_CLOSE:
        if (!podeFechar()) return 0;
        DestroyWindow(w);
        return 0;
    case WM_DESTROY: {
        WINDOWPLACEMENT p{sizeof p};
        if (GetWindowPlacement(w, &p) && p.showCmd == SW_SHOWNORMAL) { float k = K(); int lw = int((p.rcNormalPosition.right - p.rcNormalPosition.left) / k + .5f), la = int((p.rcNormalPosition.bottom - p.rcNormalPosition.top) / k + .5f); if (lw != pf.largura || la != pf.altura) mudarPrefs([&](Prefs& q) { q.largura = lw; q.altura = la; }); }
        RemovePropW(w, L"LaudaArquivo");
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(w, m, wp, lp);
}

bool atalho(const MSG& m) {
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false;
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    if (alt) return false;  // AltGr também chega como Ctrl+Alt
    int c = 0;
    if (m.wParam == VK_F3) c = shift ? cBuscaAnt : cBuscaProx;
    else if (ctrl) {
        UINT k = (UINT)m.wParam, ch = MapVirtualKeyW(k, MAPVK_VK_TO_CHAR) & 0xFFFF;
        if (k == 'N') c = cNovo;
        else if (k == 'O') c = cAbrir;
        else if (k == 'S') c = shift ? cSalvarComo : cSalvar;
        else if (k == 'P') c = cPdf;
        else if (k == 'F') c = cLocalizar;
        else if (k == 'H') c = cSubstituir;
        else if (k == 'W') c = cFechar;
        else if (k == '0' || k == VK_NUMPAD0) c = cZoomNormal;
        else if (k == VK_OEM_PLUS || k == VK_ADD) c = cZoomMais;
        else if (k == VK_OEM_MINUS || k == VK_SUBTRACT) c = cZoomMenos;
        else if (ch == L'/' || k == VK_DIVIDE) c = cBruto;
        else if (ch == L'\\') c = cSumario;
    }
    if (!c) return false;
    SendMessageW(h, WM_COMMAND, c, 0);
    return true;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int mostra) {
    SetDllDirectoryW(L"");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&ic);
    WM_PREFS = RegisterWindowMessageW(L"LaudaPreferencias");

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<Str> arqs;
    Str recuperar;
    bool novo = false;
    for (int i = 1; i < argc; i++) {
        Str a = argv[i];
        if (a == L"--recuperar" && i + 1 < argc) recuperar = argv[++i];
        else if (a == L"--novo") novo = true;
        else { wchar_t f[MAX_PATH * 4]; arqs.push_back(GetFullPathNameW(a.c_str(), ARRAYSIZE(f), f, nullptr) ? f : a); }
    }
    LocalFree(argv);
    Str abrirAqui;
    HWND jaAberta = nullptr;
    for (auto& a : arqs) {
        if (HWND w = janelaCom(a)) jaAberta = w;
        else if (abrirAqui.empty()) abrirAqui = a;
        else lancar(L"\"" + a + L"\"");
    }
    if (jaAberta && abrirAqui.empty()) { focar(jaAberta); return 0; }

    // Rascunhos de quem fechou à força: um fica nesta janela, os outros abrem nas suas.
    if (recuperar.empty() && !novo) {
        for (auto& o : Rascunho::orfaos()) {
            Str c, t;
            if (!Rascunho::ler(o, c, t)) continue;
            if (recuperar.empty() && (abrirAqui.empty() || mesmoCaminho(c, abrirAqui))) recuperar = o;
            else lancar(L"--recuperar \"" + o + L"\"");
        }
    }

    if (!G.iniciar()) { MessageBoxW(nullptr, L"O Windows não conseguiu iniciar o desenho de texto (DirectWrite).", L"Lauda", MB_ICONERROR); return 1; }
    pf = lerPrefs();
    WNDCLASSW c{};
    c.style = CS_DBLCLKS;
    c.lpfnWndProc = proc;
    c.hInstance = inst;
    c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpszClassName = CLASSE;
    RegisterClassW(&c);
    HWND w = CreateWindowExW(0, CLASSE, L"Lauda", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, pf.largura, pf.altura, nullptr, nullptr, inst, nullptr);
    if (!w) return 1;
    h = w;
    SetWindowPos(h, nullptr, 0, 0, px((float)pf.largura), px((float)pf.altura), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    hDica = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, h, nullptr, inst, nullptr);
    for (HWND* e : {&hBusca, &hTroca}) { *e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, h, nullptr, inst, nullptr); SetWindowSubclass(*e, procBusca, 1, 0); }
    SendMessageW(hBusca, EM_SETCUEBANNER, TRUE, (LPARAM)L"Localizar");
    SendMessageW(hTroca, EM_SETCUEBANNER, TRUE, (LPARAM)L"Substituir por");
    fontes();

    ed.aoMudar = [] { conferirSujo(); SetTimer(h, T_SUMARIO, 120, nullptr); if (buscaAberta) redesenhar(); };
    ed.aoMover = [] {
        static Estado ant;
        Estado e = ed.estado();
        if (e.nivel != ant.nivel || e.marca != ant.marca || e.est != ant.est || e.citacao != ant.citacao || e.bloco != ant.bloco || e.tabela != ant.tabela) { ant = e; leiaute(); }
        marcarSumario();
    };
    ed.aoLink = abrirLink;
    ed.aoColarImagem = [](const std::string& png) { SYSTEMTIME s; GetLocalTime(&s); wchar_t n[64]; swprintf(n, 64, L"colada-%04d-%02d-%02d-%02d-%02d-%02d.png", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute, s.wSecond); return guardarImagem(n, png); };
    ed.aoSoltarImagem = [](const Str& c) { std::string b; DWORD e = 0; if (!lerBytes(c, b, &e)) { erro(L"Não foi possível ler a imagem", e); return Str(); } return guardarImagem(nomeDe(c), b); };
    ed.aoSoltarMd = abrir;
    ed.cor = &coresDe(false);
    if (!ed.criar(h)) return 1;
    aplicarTema();
    leiaute();

    if (!recuperar.empty() && ras.assumir(recuperar)) {
        Str cam, txt;
        if (Rascunho::ler(recuperar, cam, txt)) {
            std::string b;
            if (!cam.empty() && lerBytes(cam, b)) { caminho = cam; bytesDisco = b; salvo = decodificar(b, fmt); ed.pasta = pastaDe(cam); vigiar(); }
            if (txt == salvo) { ed.carregar(txt, false); ras.apagar(); }
            else { ed.carregar(txt, false); sujo = true; restaurado = true; aviso = Recuperado; avisoTxt = L"Recuperamos o texto que não tinha sido salvo."; }
            tituloJanela();
            SetTimer(h, T_SUMARIO, 1, nullptr);
            leiaute();
        }
    } else if (!abrirAqui.empty()) { if (carregar(abrirAqui)) lembrar(abrirAqui); }
    else { ed.carregar(L"", false); tituloJanela(); }

    ShowWindow(h, mostra);
    SetFocus(ed.h);
    wchar_t teste[4];
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    long long agora = ((long long)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000000;
    if (!GetEnvironmentVariableW(L"LAUDA_DADOS", teste, 4) && agora - pf.ultimaBusca > 20 * 3600) SetTimer(h, T_NOVIDADE, 4000, nullptr);

    for (;;) {
        DWORD n = vigia != INVALID_HANDLE_VALUE ? 1 : 0;
        DWORD r = MsgWaitForMultipleObjectsEx(n, &vigia, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (n && r == WAIT_OBJECT_0) { FindNextChangeNotification(vigia); SetTimer(h, T_DISCO, 200, nullptr); continue; }
        if (r == WAIT_FAILED) { FindCloseChangeNotification(vigia); vigia = INVALID_HANDLE_VALUE; continue; }
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { rt.solta(); pin.solta(); return 0; }
            if (atalho(m)) continue;
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}
