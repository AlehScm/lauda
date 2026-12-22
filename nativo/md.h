#pragma once
#include "base.h"

enum class Tipo : unsigned char { Vazia, Texto, Titulo, Sublinhado, Regua, CercaAbre, Codigo, CercaFecha, Recuado, Tabela, TabelaDelim, Html, FrenteMarca, Frente, Definicao };
enum class Marca : unsigned char { Nada, Ponto, Numero, Aberta, Feita };

struct Info {
    Tipo tipo = Tipo::Vazia;
    unsigned char nivel = 0;      // título
    unsigned char citacao = 0;    // quantos >
    unsigned char recuo = 0;      // profundidade de lista
    Marca marca = Marca::Nada;
    bool continua = false;        // mesmo parágrafo da linha anterior
    bool comentario = false;      // código que começa dentro de /* */ ou """
    int prefixo = 0;              // caracteres de bloco que não aparecem no texto
    int sufixo = 0;               // ### de fechamento, \r
    int marcaIni = 0;             // onde começa o marcador da lista
    int citFim = 0;               // fim dos >
    bool operator==(const Info&) const = default;
};

struct Faixa { int ini, len; };

using Refs = std::map<Str, Str>;
std::vector<Info> classificar(Vis t, const std::vector<Faixa>& linhas, Refs& refs);

enum Est : unsigned short { Negrito = 1, Italico = 2, Riscado = 4, CodigoI = 8, Link = 16, Imagem = 32, HtmlI = 64, Escapado = 128 };

// [ini,abre) e [fecha,fim) são os símbolos; [abre,fecha) é o conteúdo.
struct Elem { unsigned short est; int ini, abre, fecha, fim; Str url; };
std::vector<Elem> analisar(Vis t, const Refs& refs);

std::vector<std::pair<int, int>> celulas(Vis linha);
std::vector<int> alinhamentos(Vis delim);  // 0 esquerda, 1 centro, 2 direita

enum class Cor : unsigned char { Palavra, Texto, Numero, Comentario, Nome };
struct Realce { int ini, fim; Cor cor; };
std::vector<Realce> realcar(Vis linha, const Str& lingua, bool comentario);
