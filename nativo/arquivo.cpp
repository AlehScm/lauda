#include "arquivo.h"
#include <shlobj.h>

bool lerBytes(const Str& caminho, std::string& bytes, DWORD* erro) {
    HANDLE h = CreateFileW(caminho.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (erro) *erro = GetLastError(); return false; }
    LARGE_INTEGER tam{};
    GetFileSizeEx(h, &tam);
    if (tam.QuadPart > 256ll << 20) { CloseHandle(h); if (erro) *erro = ERROR_FILE_TOO_LARGE; return false; }
    bytes.resize((size_t)tam.QuadPart);
    DWORD lidos = 0;
    BOOL ok = bytes.empty() || ReadFile(h, bytes.data(), (DWORD)bytes.size(), &lidos, nullptr);
    DWORD e = GetLastError();
    CloseHandle(h);
    if (!ok) { if (erro) *erro = e; return false; }
    bytes.resize(lidos);
    return true;
}

static bool escreverEm(const Str& caminho, const std::string& b, DWORD criacao, DWORD atributos, DWORD* erro) {
    HANDLE h = CreateFileW(caminho.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, criacao, atributos, nullptr);
    if (h == INVALID_HANDLE_VALUE) { *erro = GetLastError(); return false; }
    DWORD n = 0;
    BOOL ok = (b.empty() || WriteFile(h, b.data(), (DWORD)b.size(), &n, nullptr)) && n == b.size() && SetEndOfFile(h) && FlushFileBuffers(h);
    *erro = ok ? 0 : GetLastError();
    CloseHandle(h);
    return ok;
}

// Grava uma cópia completa ao lado e só então troca: queda de energia nunca deixa o arquivo pela metade.
bool gravarBytes(const Str& caminho, const std::string& bytes, DWORD* erro) {
    DWORD e = 0;
    if (!erro) erro = &e;
    HANDLE h = CreateFileW(caminho.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    bool novo = false, direto = false;
    if (h == INVALID_HANDLE_VALUE) {
        *erro = GetLastError();
        if (*erro != ERROR_FILE_NOT_FOUND) return false;
        novo = true;
    } else {
        BY_HANDLE_FILE_INFORMATION i{};
        GetFileInformationByHandle(h, &i);
        CloseHandle(h);
        DWORD a = GetFileAttributesW(caminho.c_str());
        direto = i.nNumberOfLinks > 1 || (a & FILE_ATTRIBUTE_REPARSE_POINT);
    }
    if (!direto) {
        Str tmp = pastaDe(caminho) + L"\\.lauda-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        if (escreverEm(tmp, bytes, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, erro)) {
            BOOL ok = novo ? MoveFileExW(tmp.c_str(), caminho.c_str(), MOVEFILE_WRITE_THROUGH)
                           : ReplaceFileW(caminho.c_str(), tmp.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS | REPLACEFILE_IGNORE_ACL_ERRORS, nullptr, nullptr);
            if (ok) return true;
            *erro = GetLastError();
            if (!novo && !existe(caminho)) return MoveFileExW(tmp.c_str(), caminho.c_str(), MOVEFILE_WRITE_THROUGH);
        }
        DeleteFileW(tmp.c_str());
        if (*erro == ERROR_DISK_FULL) return false;
    }
    return escreverEm(caminho, bytes, novo ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, erro);
}

Str decodificar(const std::string& b, Formato& f) {
    f = {};
    Str t;
    auto u = [&](size_t i) { return (unsigned char)b[i]; };
    if (b.size() >= 2 && b.size() % 2 == 0 && ((u(0) == 0xFF && u(1) == 0xFE) || (u(0) == 0xFE && u(1) == 0xFF))) {
        f.cod = u(0) == 0xFF ? Formato::Utf16le : Formato::Utf16be;
        f.bom = true;
        t.resize(b.size() / 2 - 1);
        for (size_t i = 0; i < t.size(); i++) t[i] = f.cod == Formato::Utf16le ? u(2 * i + 2) | u(2 * i + 3) << 8 : u(2 * i + 3) | u(2 * i + 2) << 8;
    } else {
        std::string_view s = b;
        if (s.size() >= 3 && s.substr(0, 3) == "\xEF\xBB\xBF") { f.bom = true; s.remove_prefix(3); }
        int n = s.empty() ? 0 : MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
        UINT cp = CP_UTF8;
        if (!n && !s.empty()) {
            f.cod = Formato::Ansi;
            f.bom = false;
            s = b;
            cp = 1252;
            n = MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), nullptr, 0);
        }
        t.resize(n);
        if (n) MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), t.data(), n);
    }
    size_t crlf = 0, outros = 0;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == L'\r' && i + 1 < t.size() && t[i + 1] == L'\n') { crlf++; i++; }
        else if (t[i] == L'\r' || t[i] == L'\n') outros++;
    }
    // Com quebras misturadas, o \r fica no texto e volta ao disco como estava.
    if (crlf && !outros) {
        f.crlf = true;
        t.erase(std::remove(t.begin(), t.end(), L'\r'), t.end());
    }
    return t;
}

std::string codificar(Vis texto, const Formato& f) {
    Str t;
    if (f.crlf) {
        t.reserve(texto.size() + texto.size() / 32);
        for (wchar_t c : texto) { if (c == L'\n') t += L'\r'; t += c; }
    } else t = texto;
    if (f.cod == Formato::Utf16le || f.cod == Formato::Utf16be) {
        std::string r;
        t.insert(t.begin(), 0xFEFF);
        for (wchar_t c : t) { char a = (char)(c & 255), b = (char)(c >> 8); r += f.cod == Formato::Utf16le ? a : b; r += f.cod == Formato::Utf16le ? b : a; }
        return r;
    }
    if (f.cod == Formato::Ansi) {
        BOOL perdeu = FALSE;
        int n = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, t.data(), (int)t.size(), nullptr, 0, nullptr, &perdeu);
        if (!perdeu) {
            std::string r(n, 0);
            WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, t.data(), (int)t.size(), r.data(), n, nullptr, nullptr);
            return r;
        }
    }
    return (f.bom ? "\xEF\xBB\xBF" : "") + utf8(t);
}

Str pastaDados() {
    static Str p = [] {
        wchar_t b[MAX_PATH * 2];
        if (DWORD n = GetEnvironmentVariableW(L"LAUDA_DADOS", b, ARRAYSIZE(b)); n && n < ARRAYSIZE(b)) return Str(b);
        PWSTR k = nullptr;
        SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &k);
        Str r = Str(k ? k : L".") + L"\\Lauda";
        CoTaskMemFree(k);
        return r;
    }();
    SHCreateDirectoryExW(nullptr, (p + L"\\rascunhos").c_str(), nullptr);
    return p;
}

Prefs lerPrefs() {
    Prefs p;
    std::string b;
    if (!lerBytes(pastaDados() + L"\\lauda.ini", b)) return p;
    Str t = largo(b);
    for (size_t i = 0; i < t.size();) {
        size_t f = std::min(t.find(L'\n', i), t.size());
        Str l = t.substr(i, f - i);
        i = f + 1;
        size_t ig = l.find(L'=');
        if (ig == Str::npos) continue;
        Str k = l.substr(0, ig), v = l.substr(ig + 1);
        long long n = _wtoi64(v.c_str());
        if (k == L"tema") p.tema = (int)std::clamp(n, 0ll, 2ll);
        else if (k == L"sumario") p.sumario = n != 0;
        else if (k == L"largura") p.largura = (int)std::clamp(n, 400ll, 8000ll);
        else if (k == L"altura") p.altura = (int)std::clamp(n, 300ll, 8000ll);
        else if (k == L"zoom") p.zoom = (int)std::clamp(n, 50ll, 300ll);
        else if (k == L"busca") p.ultimaBusca = n;
        else if (k == L"recente" && !v.empty()) p.recentes.push_back(v);
    }
    return p;
}

void mudarPrefs(const std::function<void(Prefs&)>& f) {
    HANDLE m = CreateMutexW(nullptr, FALSE, L"Lauda-preferencias");
    WaitForSingleObject(m, 2000);
    Prefs p = lerPrefs();
    f(p);
    Str t = L"tema=" + std::to_wstring(p.tema) + L"\nsumario=" + std::to_wstring(p.sumario) + L"\nlargura=" + std::to_wstring(p.largura) + L"\naltura=" + std::to_wstring(p.altura) + L"\nzoom=" + std::to_wstring(p.zoom) + L"\nbusca=" + std::to_wstring(p.ultimaBusca) + L"\n";
    for (auto& r : p.recentes) t += L"recente=" + r + L"\n";
    gravarBytes(pastaDados() + L"\\lauda.ini", utf8(t));
    ReleaseMutex(m);
    CloseHandle(m);
}

static Str nomeMutex(const Str& arq) { return L"Lauda-rascunho-" + nomeDe(arq); }

Rascunho::~Rascunho() { if (dono) CloseHandle(dono); }

bool Rascunho::assumir(const Str& arquivo) {
    HANDLE h = CreateMutexW(nullptr, FALSE, nomeMutex(arquivo).c_str());
    if (!h || GetLastError() == ERROR_ALREADY_EXISTS) { if (h) CloseHandle(h); return false; }
    if (dono) CloseHandle(dono);
    dono = h;
    arq = arquivo;
    return true;
}

void Rascunho::guardar(const Str& caminhoDoc, Vis texto) {
    if (arq.empty()) {
        FILETIME q;
        GetSystemTimeAsFileTime(&q);
        assumir(pastaDados() + L"\\rascunhos\\" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(q.dwHighDateTime) + std::to_wstring(q.dwLowDateTime) + L".txt");
    }
    Str t = caminhoDoc + L"\n";
    t += texto;
    gravarBytes(arq, utf8(t));
}

void Rascunho::apagar() { if (!arq.empty()) DeleteFileW(arq.c_str()); }

std::vector<Str> Rascunho::orfaos() {
    std::vector<Str> r;
    WIN32_FIND_DATAW d;
    Str p = pastaDados() + L"\\rascunhos\\";
    HANDLE h = FindFirstFileW((p + L"*.txt").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        Str a = p + d.cFileName;
        HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, nomeMutex(a).c_str());
        if (m) CloseHandle(m);
        else r.push_back(a);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return r;
}

bool Rascunho::ler(const Str& arquivo, Str& caminhoDoc, Str& texto) {
    std::string b;
    if (!lerBytes(arquivo, b)) return false;
    Str t = largo(b);
    size_t f = t.find(L'\n');
    if (f == Str::npos) return false;
    caminhoDoc = t.substr(0, f);
    texto = t.substr(f + 1);
    return true;
}
