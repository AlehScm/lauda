"""python nativo/testes/app.py [grupo]  (edicao, tabela, arquivo, gigante)"""
import traceback
from janela import *

TMP = Path(tempfile.mkdtemp(prefix="lauda-teste-"))
EXEMPLO = """---
tags: [projeto, teste]
---

# Plano do projeto

Um parágrafo com **negrito**, __outro__, *itálico* e `código`.
Preço entre R$ 10 e R$ 20, snake_case_longa e [[nota do Obsidian|apelido]].

* item com asterisco
* outro item
    * recuo de quatro espaços

1) primeiro
2) segundo

- [ ] tarefa aberta
- [x] tarefa feita

> [!note] Aviso
> Texto do aviso com [[outra_nota]].

Título sublinhado
-----------------

| Coluna A | B |
|:--|--:|
| um | 2 |

~~~js
const a = 1;
~~~

<div align="center">html</div>

Linha com quebra  
dura e [referência][ref].

***

Fim do texto.

[ref]: https://example.com "Exemplo"
"""
aberto = []


def novo(texto=None, **k):
    if texto is None:
        a = Lauda(**k)
    else:
        f = TMP / f"{len(aberto)}-{os.getpid()}.md"
        f.write_bytes(texto if isinstance(texto, bytes) else texto.encode("utf8"))
        a = Lauda(f, **k)
        a.arq = f
    aberto.append(a)
    return a


def igual(a, b):
    assert a == b, f"\n--- veio\n{a!r}\n--- esperado\n{b!r}"


def digitar_documento():
    a = novo()
    a.digita("# Meu título\nPrimeiro **forte** fim\n- um\ndois\n\n")
    igual(a.texto(), "# Meu título\n\nPrimeiro **forte** fim\n\n- um\n- dois\n")
    a.digita("1. a\nb\n\n- [ ] x\ny\n\n> cita\nmais\n\n```js\nlet a = 1;")
    t = a.texto()
    assert "```js\nlet a = 1;\n```" in t and "- [ ] y\n" in t and "2. b\n" in t, t
    n = 0
    while a.texto() and n < 200:
        a.cmd("desfazer")
        n += 1
    igual(a.texto(), "")
    for _ in range(n):
        a.cmd("refazer")
    igual(a.texto(), t)
    a.mata()


def formatos():
    a = novo("abc def ghi\n")
    a.sel(4, 7)
    for c, s in (("negrito", "**"), ("italico", "*"), ("riscado", "~~"), ("codigo", "`")):
        a.cmd(c)
        igual(a.texto(), f"abc {s}def{s} ghi\n")
        a.cmd(c)
        igual(a.texto(), "abc def ghi\n")
        igual(a.sel(), (4, 7))
    a.sel(5)
    a.cmd("negrito")
    igual(a.texto(), "abc **def** ghi\n")
    a.cmd("negrito")
    igual(a.texto(), "abc def ghi\n")
    a.sel(0, 11)
    a.cmd("negrito")
    a.sel(6, 9)
    a.cmd("negrito")
    igual(a.texto(), "**abc **def** ghi**\n")
    a.cmd("desfazer", "desfazer", "h2")
    igual(a.texto(), "## abc def ghi\n")
    a.cmd("h1", "texto", "lista")
    igual(a.texto(), "- abc def ghi\n")
    a.cmd("numerada")
    igual(a.texto(), "1. abc def ghi\n")
    a.cmd("tarefas")
    igual(a.texto(), "- [ ] abc def ghi\n")
    a.cmd("tarefas", "citacao")
    igual(a.texto(), "> abc def ghi\n")
    a.cmd("citacao", "bloco")
    igual(a.texto(), "```\nabc def ghi\n```\n")
    a.cmd("bloco")
    igual(a.texto(), "abc def ghi\n")
    a.mata()
    a = novo("um\n\ndois\n\ntres")
    a.sel(0, 14)
    a.cmd("numerada")
    igual(a.texto(), "1. um\n2. dois\n3. tres")
    a.cmd("numerada", "negrito")
    igual(a.texto(), "**um**\n**dois**\n**tres**")
    a.cmd("negrito")
    igual(a.texto(), "um\ndois\ntres")
    a.mata()


def teclas():
    a = novo("# T\n\numa **b** c\n\n- a\n- b\n- c")
    a.em("uma")
    a.tecla("back")
    igual(a.texto()[:10], "# Tuma **b")
    a.cmd("desfazer")
    a.sel(2)
    a.tecla("back")
    igual(a.texto()[:4], "T\n\nu")
    a.cmd("desfazer")
    a.em("b\n- c", True)
    a.em("- b")
    a.tecla("fim", "tab")
    assert "- a\n  - b\n- c" in a.texto(), a.texto()
    a.tecla("enter")
    a.digita("n")
    assert "  - b\n  - n\n- c" in a.texto(), a.texto()
    a.tecla("enter", "enter", "enter")
    assert "  - n\n\n- c" in a.texto(), a.texto()
    a.sel(0)
    vis = [a.sel()[0]]
    for _ in range(200):
        a.tecla("dir")
        vis.append(a.sel()[0])
    assert vis == sorted(vis) and vis[-1] == len(a.texto()), vis
    for _ in range(200):
        a.tecla("esq")
    igual(a.sel()[0], 2)
    for _ in range(60):
        a.tecla("baixo")
    igual(a.sel()[0], len(a.texto()))
    for _ in range(60):
        a.tecla("cima")
    igual(a.sel()[0], 2)
    a.mata()
    a = novo("1. a\n2. b\n3. c")
    a.em("a", True)
    a.tecla("enter")
    igual(a.texto(), "1. a\n2. \n3. b\n4. c")
    a.mata()
    a = novo("ação 👩‍💻 fim")
    a.sel(5)
    a.tecla("dir")
    igual(a.sel()[0], 10)
    a.tecla("back")
    igual(a.texto(), "ação  fim")
    a.mata()


def busca():
    a = novo("Banana e **banana** e BANANA\n\nfim")
    a.cmd("substituir")
    ed = [u.FindWindowExW(a.h, None, "Edit", None)]
    ed.append(u.FindWindowExW(a.h, ed[0], "Edit", None))
    ed = {("b" if u.GetWindowLongW(W.HWND(e), -16) else ""): e for e in ed} and ed
    r = []
    for e in ed:
        rc = W.RECT()
        u.GetWindowRect(W.HWND(e), C.byref(rc))
        r.append((rc.top, e))
    cima, baixo = [e for _, e in sorted(r)]
    a.por(cima, "banana")
    a.por(baixo, "uva")
    a.cmd("troca")
    assert a.texto().count("uva") == 1, a.texto()
    a.cmd("todos")
    igual(a.texto(), "uva e **uva** e uva\n\nfim")
    a.cmd("desfazer")
    assert a.texto().count("uva") == 1
    a.cmd("fechabusca")
    a.mata()


def tabelas():
    a = novo("| A | B |\n|---|---|\n| 1 | 2 |")
    a.em("A")
    a.tecla("tab", "tab", "tab", "tab")
    igual(a.texto(), "| A | B |\n|---|---|\n| 1 | 2 |\n|  |  |")
    a.digita("x|y")
    a.tecla("tab")
    a.digita("**z**")
    igual(a.texto(), "| A | B |\n|---|---|\n| 1 | 2 |\n| x\\|y | **z** |")
    a.cmd("tabcoluna")
    igual(a.texto(), "| A | B |  |\n|---|---| --- |\n| 1 | 2 |  |\n| x\\|y | **z** |  |")
    a.em("z")
    a.cmd("tabtiracoluna")
    igual(a.texto(), "| A |  |\n|---| --- |\n| 1 |  |\n| x\\|y |  |")
    a.em("1")
    a.cmd("tabtiralinha")
    igual(a.texto(), "| A |  |\n|---| --- |\n| x\\|y |  |")
    a.em("A")
    a.cmd("tabdir")
    assert "|---:| --- |" in a.texto(), a.texto()
    a.em("A")
    a.tecla("back")
    assert a.texto().startswith("| A |"), "apagou a divisória"
    n = a.texto().count("|")
    a.sel(2, a.texto().index("\n") - 2)
    a.tecla("delete")
    assert a.texto().count("|") == n and "A" not in a.texto(), a.texto()
    a.cmd("desfazer")
    a.sel(0, len(a.texto()))
    a.tecla("delete")
    igual(a.texto(), "")
    a.mata()
    a = novo("texto")
    a.sel(5)
    a.cmd("tabela")
    a.digita("Nome")
    assert "texto\n\n| Nome | Coluna 2 | Coluna 3 |\n" in a.texto(), a.texto()
    a.mata()


def fidelidade():
    crlf = EXEMPLO.replace("\n", "\r\n").encode("utf8")
    a = novo(crlf)
    a.cmd("salvar")
    igual(a.arq.read_bytes(), crlf)
    a.em("Fim do texto.", True)
    a.digita(" Mais.")
    assert a.titulo().startswith("•")
    a.cmd("salvar")
    assert not a.titulo().startswith("•")
    igual(a.arq.read_bytes(), crlf.replace(b"Fim do texto.", b"Fim do texto. Mais."))
    a.em("snake")
    a.digita("X")
    a.cmd("desfazer")
    assert not a.titulo().startswith("•"), "desfazer tudo devia voltar a limpo"
    a.cmd("bruto", "bruto")
    igual(a.texto(), EXEMPLO.replace("Fim do texto.", "Fim do texto. Mais."))
    a.mata()
    for b in (b"\xef\xbb\xbfbom\r\n", b"mistura\r\ncom\nduas\r\n", b"a\xe7\xe3o\n", b"", b"sem fim"):
        a = novo(b)
        a.digita("Z")
        a.cmd("salvar")
        d = a.arq.read_bytes()
        assert d.replace(b"Z", b"", 1) == b, d
        a.mata()


def externo_e_conflito():
    a = novo("# Um\n\ntexto\n")
    a.arq.write_text("# Dois\n\ntexto\n", newline="\n")
    assert espera(lambda: "Dois" in a.texto()), "não recarregou"
    a.em("texto")
    a.digita("meu ")
    a.arq.write_text("# Tres\n\ntexto\n", newline="\n")
    time.sleep(.6)
    assert "Dois" in a.texto()
    a.posta("salvar")
    a.responde(1)
    assert "Tres" in a.arq.read_text()
    a.cmd("aviso1")
    assert "Tres" in a.texto() and not a.titulo().startswith("•")
    a.digita("w")
    u.PostMessageW(a.h, 0x10, 0, 0)
    a.responde(2)
    assert a.p.poll() is None
    u.PostMessageW(a.h, 0x10, 0, 0)
    a.responde(0)
    a.p.wait(5)
    assert "w" in a.arq.read_text()


def recuperacao():
    a = novo("# Doc\n\nfim")
    a.em("fim", True)
    a.digita(" não salvo ação")
    r = Path(a.dados) / "rascunhos"
    assert espera(lambda: list(r.glob("*.txt")), 6), "não guardou rascunho"
    a.mata()
    igual(a.arq.read_bytes(), b"# Doc\n\nfim")
    b = Lauda(dados=a.dados)
    aberto.append(b)
    igual(b.texto(), "# Doc\n\nfim não salvo ação")
    assert b.titulo().startswith("• "), b.titulo()
    b.cmd("aviso1", "salvar")
    igual(a.arq.read_text(encoding="utf8"), "# Doc\n\nfim não salvo ação")
    assert espera(lambda: not list(r.glob("*.txt"))), "rascunho sobrou"
    b.mata()
    c = Lauda(dados=a.dados)
    aberto.append(c)
    igual(c.texto(), "")
    c.mata()


def salvar_como_e_pdf():
    a = novo()
    a.digita("# Relatório: ação\nTexto **forte**")
    a.posta("salvar")
    d = TMP / "relatório.md"
    sug = a.salvar_em(d)
    assert sug.startswith("Relatório ação"), sug
    assert espera(d.exists)
    igual(d.read_text(encoding="utf8"), "# Relatório: ação\n\nTexto **forte**")
    igual(a.titulo(), "relatório.md - Lauda")
    a.mata()
    a = novo(EXEMPLO + "\n" + "Parágrafo longo de teste. " * 400 + "\n\n```js\n" + "const linha = 'código';\n" * 150 + "```\n")
    p = TMP / "saida.pdf"
    t = time.time()
    a.posta("pdf")
    a.salvar_em(p)
    assert espera(p.exists, 30), "PDF não saiu"
    b = p.read_bytes()
    assert b.startswith(b"%PDF") and b"%%EOF" in b[-32:]
    print(f"   PDF: {len(b) // 1024} KB em {time.time() - t:.1f} s")
    shutil.copy(p, Path(tempfile.gettempdir()) / "lauda-ultimo.pdf")
    a.mata()


def gigante():
    sec = "## Seção {0}\n\nTexto com **negrito**, `código` e [link](x{0}.md) repetido várias vezes para ocupar espaço na linha.\n\n- item {0}\n- outro\n\n| A | B |\n|---|---|\n| {0} | valor |\n\n```js\nlet x = {0};\n```\n\n"
    txt = "".join(sec.format(i) for i in range(12000))
    a = novo(txt)
    print(f"   {len(txt) / 1e6:.1f} MB, {txt.count(chr(10))} linhas: abriu em {a.abriu:.0f} ms, memória {a.memoria()[1]:.0f} MB")
    a.em("Seção 6000", True)
    ts = []
    for c in "digitando no meio do arquivo":
        t = time.perf_counter()
        a.digita(c)
        a.msg(a.ed, 0x0F)
        ts.append((time.perf_counter() - t) * 1000)
    print(f"   cada tecla: média {sum(ts) / len(ts):.1f} ms, pior {max(ts):.1f} ms")
    assert sum(ts) / len(ts) < 60
    t = time.perf_counter()
    a.cmd("salvar")
    print(f"   salvar: {(time.perf_counter() - t) * 1000:.0f} ms")
    igual(a.arq.read_text(encoding="utf8") == txt.replace("Seção 6000", "Seção 6000digitando no meio do arquivo"), True)
    a.mata()
    a = novo("palavra " * 60000)
    t = time.perf_counter()
    a.digita("x")
    a.msg(a.ed, 0x0F)
    print(f"   linha única de 480 mil letras: abriu em {a.abriu:.0f} ms, tecla {(time.perf_counter() - t) * 1000:.0f} ms")
    a.mata()


def mouse():
    a = novo("# Topo\n\n- [ ] tarefa\n\npalavra **forte** fim\n\n" + "linha\n\n" * 80 + "# Fundo\n")
    esc = u.GetDpiForWindow(W.HWND(a.h)) / 96
    rc = W.RECT()
    u.GetClientRect(W.HWND(a.ed), C.byref(rc))
    x0 = max(72 * esc, (rc.right - min(690 * esc, rc.right - 112 * esc)) // 2)
    pt = lambda x, y: int(y) << 16 | int(x)
    tem = lambda: "- [x] tarefa" in a.texto()
    y = 26 * esc
    while not tem() and y < 160 * esc:
        a.msg(a.ed, 0x201, 1, pt(x0 + 10 * esc, y))
        a.msg(a.ed, 0x202, 0, pt(x0 + 10 * esc, y))
        y += 10 * esc
        time.sleep(.01)
    assert tem(), "clique na caixa não marcou"
    y += 45 * esc
    a.msg(a.ed, 0x201, 1, pt(x0 + 1, y))
    a.msg(a.ed, 0x200, 1, pt(x0 + 400 * esc, y))
    a.msg(a.ed, 0x202, 0, pt(x0 + 400 * esc, y))
    s = a.sel()
    igual(a.texto()[s[0]:s[1]], "palavra **forte** fim")
    time.sleep(.3)
    a.msg(a.h, 0x201, 1, pt(40 * esc, (44 + 8 + 45) * esc))
    igual(a.sel()[0], a.texto().index("Fundo"))
    a.mata()


GRUPOS = dict(edicao=[mouse, digitar_documento, formatos, teclas, busca], tabela=[tabelas, fidelidade], arquivo=[externo_e_conflito, recuperacao, salvar_como_e_pdf], gigante=[gigante])
if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8", errors="replace")
    falhas = 0
    for f in GRUPOS[sys.argv[1]] if len(sys.argv) > 1 else sum(GRUPOS.values(), []):
        try:
            f()
            print("ok ", f.__name__)
        except Exception:
            falhas += 1
            print("FALHOU", f.__name__, traceback.format_exc().split("\n", 1)[1])
    for a in aberto:
        a.mata()
        shutil.rmtree(a.dados, ignore_errors=True)
    shutil.rmtree(TMP, ignore_errors=True)
    sys.exit(falhas > 0)
