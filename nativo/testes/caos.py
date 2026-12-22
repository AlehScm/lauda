"""python nativo/testes/caos.py semente [segundos]: ações ao acaso; desfazer tudo tem de devolver o original."""
import random
from app import *

r = random.Random(int(sys.argv[1]))
CADA = len(sys.argv) > 3
fim = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 35)
tot = voltas = 0
base = EXEMPLO + "\n1. a\n   - b\n     - [ ] c\n\n> - q\n>\n> | x | y |\n> |---|---|\n> | 1 | 2 |\n\nação 👩‍💻 🎉 fim\n"
cmds = [CMD[c] for c in "desfazer refazer tudo texto h1 h2 negrito italico riscado codigo lista numerada tarefas tabela bloco citacao regua tablinha tabcoluna tabtiralinha tabtiracoluna tabdir bruto".split()] + [203, 244, 245]
while time.time() < fim:
    a = novo(base if voltas % 2 == 0 else base.replace("\n", "\r\n", 9))
    ini, hist = a.texto(), []
    try:
        for _ in range(250):
            n = len(a.texto())
            k = r.random()
            if k < .25:
                x = r.randint(0, n)
                y = x if r.random() < .6 else min(n, x + r.randint(0, 60))
                hist.append(("sel", x, y)); a.sel(x, y)
            elif k < .5:
                t = r.choice(["x", " ", "|", "*", "`", "- ", "# ", "> ", "[a](b)", "```", "é", "1. ", "~~", "---", "<b>", "🎉"])
                hist.append(("digita", t)); a.digita(t)
            elif k < .75:
                t = r.choice(list(VK)); hist.append(("tecla", t)); a.tecla(t)
            else:
                t = r.choice(cmds); hist.append(("cmd", t)); a.cmd(t)
            if r.random() < .1:
                a.msg(a.ed, 0x0F)
            tot += 1
            if CADA and hist[-1][1] not in (120, 121):
                x = a.texto()
                a.cmd("desfazer")
                y = a.texto()
                a.cmd("refazer")
                assert a.texto() == x, f"refazer diferente\n antes {y!r}\n era {x!r}\n veio {a.texto()!r}"
        for _ in range(1200):
            if a.texto() == ini and not a.titulo().startswith("•"):
                break
            a.cmd("desfazer")
        assert a.texto() == ini, "desfazer não voltou ao original"
    except Exception as e:
        print(f"FALHOU semente {sys.argv[1]} volta {voltas}: {e}\n  últimas: {hist[-6:]}")
        a.mata()
        sys.exit(1)
    a.mata()
    shutil.rmtree(a.dados, ignore_errors=True)
    voltas += 1
print(f"semente {sys.argv[1]}: {tot} ações em {voltas} documentos, sem falha")
shutil.rmtree(TMP, ignore_errors=True)
