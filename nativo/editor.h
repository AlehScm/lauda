#pragma once
#include "vista.h"
#include <spellcheck.h>

enum Cmd {
    cNovo = 100, cAbrir, cSalvar, cSalvarComo, cPdf, cFechar, cLocalizar, cSubstituir, cBruto, cSumario, cTemaWin, cTemaClaro, cTemaEscuro, cZoomMais, cZoomMenos, cZoomNormal, cAtualizar, cSobre, cMenu, cTitulos,
    cDesfazer, cRefazer, cRecortar, cCopiar, cColar, cTudo,
    cTexto = 200, cH1, cH2, cH3, cH4, cH5, cH6,
    cNegrito, cItalico, cRiscado, cCodigoI, cLista, cNumerada, cTarefas, cLink, cImagem, cTabela, cBloco, cCitacao, cRegua,
    cTabLinha = 240, cTabColuna, cTabTiraLinha, cTabTiraColuna, cTabEsq, cTabCentro, cTabDir,
    cAbrirLink = 260, cDicionario, cIgnorar,
    cSugestao = 300,  // até 309
    cRecente = 400,   // até 409
    cBuscaAnt = 500, cBuscaProx, cBuscaCaso, cBuscaTroca, cBuscaTodos, cBuscaFecha,
    cAviso1 = 520, cAviso2,
    cSecao = 1000     // sumário
};

struct Estado { int nivel = 0; Marca marca = Marca::Nada; unsigned short est = 0; bool citacao = false, bloco = false, tabela = false; };

class Editor : public Vista {
public:
    HWND h = nullptr;
    std::function<void()> aoMudar, aoMover;
    std::function<void(const Str&)> aoLink;
    std::function<Str(const std::string& png)> aoColarImagem;
    std::function<Str(const Str& arquivo)> aoSoltarImagem;
    std::function<void(const Str& arquivo)> aoSoltarMd;

    bool criar(HWND pai);
    void carregar(Str texto, bool manterRolagem);
    void tema(bool escuro);
    void ajustarEscala(float zoomUsuario);
    void modoBruto(bool b);
    bool comando(int c);
    Estado estado();
    void inserirImagem(const Str& src, const Str& alt);
    void irPara(int pos, bool noTopo);
    int linhaNoTopo() const { return ti; }

    std::vector<Selecao> achados;
    int achadoAtual = -1;
    void buscar(const Str& termo, bool caso, bool ir);
    void proximo(int passo);
    void substituir(const Str& por);
    int substituirTodos(const Str& por);

private:
    struct Ed { int pos; Str tirou, pos1; int cur, anc, cur1, anc1, grupo; bool digita; };
    struct Loc { int l = 0, s = -1, i = 0; float x = 0, y = 0, h = 0; };
    std::vector<Ed> desf, refa;
    int grupo = 0;
    int anc = 0;
    float querX = -1;
    int ti = 0;
    float off = 0;
    int W = 0, H = 0;
    bool foco = false, pisca = true, arrasta = false, escuro = false;
    int modoSel = 0;
    Selecao base;
    DWORD ultimoClique = 0;
    int cliques = 0;
    POINT ptClique{};
    float zUser = 1;
    Str termo;
    bool termoCaso = false;
    Com<ISpellChecker> pt, en;
    bool corretorTentado = false;
    Str palavraErrada;
    Selecao erroSel;
    std::vector<Str> sugestoes;
    Str linkMenu;

    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT msg(UINT, WPARAM, LPARAM);
    void pintar();
    bool alvo();
    void geometria();
    void redesenhar() { InvalidateRect(h, nullptr, FALSE); }
    float padTopo() const { return 26 * zoom; }
    void rolar(float dy);
    void normalizar();
    void barra();
    bool yDe(int l, float& y);
    void mostrarCursor();

    Selecao sel() const { return {std::min(anc, cursor), std::max(anc, cursor)}; }
    bool temSel() const { return anc != cursor; }
    void mover(int pos, bool estende, bool guardaX = false);
    int ajustar(int pos);
    bool navegavel(int l) const { return bruto || ls[l].info.tipo != Tipo::TabelaDelim; }
    Loc localizar(int pos);
    int doPonto(float x, float y);
    int noSegmento(const Seg& s, float x, float y);
    int esquerda(int p), direita(int p), vertical(int p, int dir, float alvoY), ladoVisual(int p, bool fim);
    int palavra(int p, int dir);
    Selecao palavraEm(int p);
    int celulaDe(int l, int p);

    void editar(int a, int b, Vis novo, bool digita = false);
    void depois(int cur, int a = -1);
    void inserir(Vis s, bool digita = false);
    void apagarSelecao();
    void apagar(bool frente, bool palavra);
    void enter(bool suave);
    void tab(bool volta);
    void desfazer(bool refazer);
    void copiar(bool recorta);
    void colar();
    void soltar(HDROP d);
    void alternar(unsigned short est, const wchar_t* sim);
    void titulo(int n);
    void lista(Marca m);
    void citar();
    void bloco();
    void inserirBloco(const Str& s, int cur, int fim);
    void link();
    void tabelaCmd(int c);
    void novaLinhaTabela(int l);
    std::pair<int, int> linhasSel() const;
    void menuContexto(int x, int y);
    void corrigir();
    bool conferir(int l);
    void tecla(WPARAM k);
    void clique(int x, int y, bool shift, bool ctrl);
    const Elem* linkEm(int pos);
    void refazerBusca();
};
