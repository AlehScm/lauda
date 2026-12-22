#include "extras.h"
#include <bcrypt.h>
#include <winhttp.h>

static const wchar_t* ORIGEM = L"https://github.com/AlehScm/lauda/releases/download/";

static bool baixar(const Str& url, size_t limite, std::string& corpo) {
    URL_COMPONENTS u{sizeof u};
    wchar_t host[256], cam[2048];
    u.lpszHostName = host; u.dwHostNameLength = 256;
    u.lpszUrlPath = cam; u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return false;
    bool ok = false;
    HINTERNET s = WinHttpOpen(L"Lauda", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = nullptr, r = nullptr;
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 15000, 30000);
    if (s) c = WinHttpConnect(s, host, u.nPort, 0);
    if (c) r = WinHttpOpenRequest(c, L"GET", cam, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD st = 0, n = sizeof st;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &st, &n, nullptr);
        ok = st == 200;
        std::vector<char> b(65536);
        while (ok) {
            DWORD lidos = 0;
            if (!WinHttpReadData(r, b.data(), (DWORD)b.size(), &lidos)) ok = false;
            else if (!lidos) break;
            else { corpo.append(b.data(), lidos); if (corpo.size() > limite) ok = false; }
        }
    }
    for (HINTERNET h : {r, c, s}) if (h) WinHttpCloseHandle(h);
    return ok;
}

static std::string sha256(const std::string& d) {
    BYTE h[32];
    BCRYPT_ALG_HANDLE a = nullptr;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) return "";
    BCRYPT_HASH_HANDLE k = nullptr;
    bool ok = !BCryptCreateHash(a, &k, nullptr, 0, nullptr, 0, 0) && !BCryptHashData(k, (PUCHAR)d.data(), (ULONG)d.size(), 0) && !BCryptFinishHash(k, h, 32, 0);
    if (k) BCryptDestroyHash(k);
    BCryptCloseAlgorithmProvider(a, 0);
    std::string r;
    if (ok) for (BYTE b : h) { r += "0123456789abcdef"[b >> 4]; r += "0123456789abcdef"[b & 15]; }
    return r;
}

static std::string campo(const std::string& j, const std::string& nome, size_t de, size_t* onde = nullptr) {
    size_t p = j.find("\"" + nome + "\"", de);
    if (p == std::string::npos) return "";
    size_t a = j.find_first_not_of(" :\t\r\n", p + nome.size() + 2);
    if (a == std::string::npos || j[a] != '"') return "";
    size_t f = j.find('"', a + 1);
    if (onde) *onde = p;
    return f == std::string::npos ? "" : j.substr(a + 1, f - a - 1);
}

static bool maisNova(const Str& a, const Str& b) {
    int x[3]{}, y[3]{};
    swscanf(a.c_str(), L"%d.%d.%d", x, x + 1, x + 2);
    swscanf(b.c_str(), L"%d.%d.%d", y, y + 1, y + 2);
    return std::lexicographical_compare(y, y + 3, x, x + 3);
}

struct Pedido { HWND h; Novidade n; };

static DWORD WINAPI fioProcurar(void* p) {
    std::unique_ptr<Pedido> q((Pedido*)p);
    auto n = new Novidade(q->n);
    std::string j;
    if (!baixar(L"https://api.github.com/repos/AlehScm/lauda/releases/latest", 4 << 20, j)) n->erro = true;
    else {
        std::string v = campo(j, "tag_name", 0);
        if (!v.empty() && v[0] == 'v') v = v.substr(1);
        if (maisNova(largo(v), VERSAO)) {
            for (size_t p = 0, q2;; p = q2 + 1) {
                std::string u = campo(j, "browser_download_url", p, &q2);
                if (u.empty()) break;
                if (!u.ends_with(".exe") || !largo(u).starts_with(ORIGEM)) continue;
                size_t d = j.rfind("\"digest\"", q2);
                std::string s = d == std::string::npos || d < p ? "" : campo(j, "digest", d);
                if (s.starts_with("sha256:")) { n->versao = largo(v); n->url = largo(u); n->sha256 = s.substr(7); }
                break;
            }
        }
    }
    if (!PostMessageW(q->h, WM_NOVIDADE, (WPARAM)n, 0)) delete n;
    return 0;
}

static DWORD WINAPI fioBaixar(void* p) {
    std::unique_ptr<Pedido> q((Pedido*)p);
    auto r = new Str;
    std::string d;
    if (baixar(q->n.url, 400u << 20, d) && sha256(d) == q->n.sha256) {
        wchar_t t[MAX_PATH];
        GetTempPathW(MAX_PATH, t);
        Str c = Str(t) + L"Lauda-Instalador-" + q->n.versao + L".exe";
        HANDLE f = CreateFileW(c.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD n = 0;
        if (f != INVALID_HANDLE_VALUE) { if (WriteFile(f, d.data(), (DWORD)d.size(), &n, nullptr) && n == d.size()) *r = c; CloseHandle(f); }
    }
    if (!PostMessageW(q->h, WM_BAIXOU, (WPARAM)r, 0)) delete r;
    return 0;
}

void procurarAtualizacao(HWND h, bool manual) { auto p = new Pedido{h, {}}; p->n.manual = manual; CloseHandle(CreateThread(nullptr, 0, fioProcurar, p, 0, nullptr)); }
void baixarAtualizacao(HWND h, const Novidade& n) { CloseHandle(CreateThread(nullptr, 0, fioBaixar, new Pedido{h, n}, 0, nullptr)); }
