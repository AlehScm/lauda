"""Compila o Lauda. Uso: python compilar.py [app|testes|instalador]"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

RAIZ = Path(__file__).resolve().parent
FONTE, SAIDA = RAIZ / "nativo", RAIZ / "saida"
ZIG = RAIZ / "ferramentas" / "ziglang" / "zig.exe"
ALVO = ["-target", "x86_64-windows-gnu"]
OPC = ["-std=c++20", "-Os", "-Wall", "-Wno-unknown-pragmas", "-fno-exceptions", "-fno-rtti", "-ffunction-sections", "-fdata-sections"]
LIBS = "d2d1 d3d11 dwrite ole32 oleaut32 shell32 uuid user32 gdi32 comdlg32 comctl32 windowscodecs dwmapi winhttp bcrypt uxtheme imm32 advapi32 shlwapi winspool".split()


def rodar(*cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.stderr.strip() or r.returncode:
        print((r.stdout + r.stderr).strip()[:6000])
    if r.returncode:
        sys.exit(r.returncode)


def objetos(arquivos):
    (SAIDA / "obj").mkdir(parents=True, exist_ok=True)
    cab = max(p.stat().st_mtime for p in FONTE.glob("*.h"))
    objs = [SAIDA / "obj" / (a.stem + ("_t" if a.parent.name == "testes" else "") + ".o") for a in arquivos]
    faltam = [(a, o) for a, o in zip(arquivos, objs) if not o.exists() or o.stat().st_mtime < max(cab, a.stat().st_mtime)]
    with ThreadPoolExecutor(min(6, os.cpu_count() or 2)) as ex:
        falhas = [f for f in ex.map(lambda x: subprocess.run([str(ZIG), "c++", *ALVO, *OPC, "-c", str(x[0]), "-o", str(x[1])], capture_output=True, text=True, encoding="utf-8", errors="replace"), faltam)]
    for f in falhas:
        if f.stderr.strip():
            print(f.stderr.strip()[:5000])
    if any(f.returncode for f in falhas):
        sys.exit(1)
    return objs


def app():
    objs = objetos(sorted(FONTE.glob("*.cpp")))
    res = SAIDA / "obj" / "lauda.res"
    rodar(ZIG, "rc", "/:auto-includes", "gnu", "/c65001", "/fo", res, FONTE / "lauda.rc")
    rodar(ZIG, "c++", *ALVO, "-Os", "-s", "-municode", "-o", SAIDA / "Lauda.exe", *objs, res, "-Wl,--subsystem,windows", "-Wl,--gc-sections", *[f"-l{l}" for l in LIBS])
    print(f"Lauda.exe: {(SAIDA / 'Lauda.exe').stat().st_size / 1024:.0f} KB")


def testes():
    objs = objetos([FONTE / "testes" / "base.cpp", FONTE / "md.cpp", FONTE / "arquivo.cpp"])
    rodar(ZIG, "c++", *ALVO, "-Os", "-o", SAIDA / "teste-base.exe", *objs, *[f"-l{l}" for l in LIBS])
    sys.exit(subprocess.run([str(SAIDA / "teste-base.exe")]).returncode)


def instalador():
    app()
    cache = Path(os.environ["LOCALAPPDATA"]) / "electron-builder/Cache"
    nsis = os.environ.get("MAKENSIS") or next((str(p) for p in cache.glob("nsis-3*/**/Bin/makensis.exe")), "makensis")
    rodar(nsis, "/V2", "/INPUTCHARSET", "UTF8", RAIZ / "instalador.nsi")


if __name__ == "__main__":
    if not ZIG.exists():
        rodar(sys.executable, "-m", "pip", "install", "-q", "--target", RAIZ / "ferramentas", "ziglang==0.17.1")
    {"app": app, "testes": testes, "instalador": instalador}[sys.argv[1] if len(sys.argv) > 1 else "app"]()
