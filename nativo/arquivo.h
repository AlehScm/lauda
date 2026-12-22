#pragma once
#include "base.h"

struct Formato {
    enum Cod { Utf8, Utf16le, Utf16be, Ansi } cod = Utf8;
    bool bom = false;
    bool crlf = false;
};

bool lerBytes(const Str& caminho, std::string& bytes, DWORD* erro = nullptr);
bool gravarBytes(const Str& caminho, const std::string& bytes, DWORD* erro = nullptr);
Str decodificar(const std::string& bytes, Formato& f);
std::string codificar(Vis texto, const Formato& f);

struct Prefs {
    int tema = 0;  // 0 igual ao Windows, 1 claro, 2 escuro
    bool sumario = true;
    int largura = 1080, altura = 800;
    int zoom = 100;
    long long ultimaBusca = 0;
    std::vector<Str> recentes;
};
Str pastaDados();
Prefs lerPrefs();
void mudarPrefs(const std::function<void(Prefs&)>& f);

// Cópia do texto não salvo. O mutex diz se o dono ainda está vivo.
class Rascunho {
    Str arq;
    HANDLE dono = nullptr;
public:
    ~Rascunho();
    bool assumir(const Str& arquivo);
    void guardar(const Str& caminhoDoc, Vis texto);
    void apagar();
    const Str& arquivo() const { return arq; }
    static std::vector<Str> orfaos();
    static bool ler(const Str& arquivo, Str& caminhoDoc, Str& texto);
};
