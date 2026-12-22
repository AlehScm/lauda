#pragma once
#include "base.h"
#define WM_NOVIDADE (WM_APP + 10)
#define WM_BAIXOU (WM_APP + 11)

struct Novidade { Str versao, url; std::string sha256; bool manual = false, erro = false; };
void procurarAtualizacao(HWND h, bool manual);                 // WM_NOVIDADE: wParam = Novidade*
void baixarAtualizacao(HWND h, const Novidade& n);             // WM_BAIXOU: wParam = Str* (vazio se falhou)
HRESULT exportarPdf(const Str& texto, const Str& pasta, const Str& nome, const Str& destino);
