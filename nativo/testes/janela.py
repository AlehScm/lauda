"""Comanda o Lauda por mensagens de janela, sem usar o mouse nem o teclado da pessoa."""
import ctypes as C, os, shutil, struct, subprocess, sys, tempfile, time, zlib
from ctypes import wintypes as W
from pathlib import Path

u, g, k32 = C.WinDLL("user32", use_last_error=True), C.WinDLL("gdi32"), C.WinDLL("kernel32")
for f, a in {"SendMessageW": [W.HWND, W.UINT, C.c_size_t, C.c_ssize_t], "PostMessageW": [W.HWND, W.UINT, C.c_size_t, C.c_ssize_t]}.items():
    getattr(u, f).argtypes = a
    getattr(u, f).restype = C.c_ssize_t
u.GetDC.restype = u.FindWindowExW.restype = C.c_void_p
u.FindWindowExW.argtypes = [C.c_void_p, C.c_void_p, C.c_wchar_p, C.c_wchar_p]
for f in ("CreateCompatibleDC", "CreateCompatibleBitmap", "SelectObject"):
    getattr(g, f).restype = C.c_void_p
g.CreateCompatibleDC.argtypes = [C.c_void_p]
g.CreateCompatibleBitmap.argtypes = [C.c_void_p, C.c_int, C.c_int]
g.SelectObject.argtypes = [C.c_void_p, C.c_void_p]
g.GetDIBits.argtypes = [C.c_void_p, C.c_void_p, W.UINT, W.UINT, C.c_void_p, C.c_void_p, W.UINT]
g.DeleteDC.argtypes = g.DeleteObject.argtypes = [C.c_void_p]
u.PrintWindow.argtypes = [C.c_void_p, C.c_void_p, W.UINT]
u.ReleaseDC.argtypes = [C.c_void_p, C.c_void_p]
u.SetProcessDpiAwarenessContext(C.c_void_p(-4))

EXE = Path(os.environ.get("LAUDA_EXE", Path(__file__).resolve().parents[2] / "saida" / "Lauda.exe"))
CMD = dict(salvar=102, bruto=108, localizar=106, substituir=107, desfazer=120, refazer=121, tudo=125, pdf=104, como=103, texto=200, h1=201, h2=202, negrito=207, italico=208, riscado=209, codigo=210, lista=211, numerada=212, tarefas=213, link=214, tabela=216, bloco=217, citacao=218, regua=219, tablinha=240, tabcoluna=241, tabtiralinha=242, tabtiracoluna=243, tabdir=246, prox=501, troca=503, todos=504, fechabusca=505, aviso1=520, aviso2=521)
VK = dict(esq=0x25, cima=0x26, dir=0x27, baixo=0x28, enter=13, back=8, tab=9, home=0x24, fim=0x23, delete=0x2E, pgdn=0x22)


class Lauda:
    def __init__(self, *args, dados=None, tamanho=(1080, 900), extra=""):
        self.dados = dados or tempfile.mkdtemp(prefix="lauda-dados-")
        ini = Path(self.dados) / "lauda.ini"
        if not ini.exists():
            ini.write_text(f"largura={tamanho[0]}\naltura={tamanho[1]}\n{extra}", encoding="utf8")
        si = subprocess.STARTUPINFO()
        si.dwFlags, si.wShowWindow = 1, 4
        self.t0 = time.perf_counter()
        self.p = subprocess.Popen([str(EXE), *map(str, args)], env={**os.environ, "LAUDA_DADOS": self.dados}, startupinfo=si)
        self.h = self.ed = None
        while time.perf_counter() - self.t0 < 10 and not self.ed:
            self.h = self.janela()
            self.ed = self.h and u.FindWindowExW(self.h, None, "LaudaEditor", None)
            if not self.ed:
                time.sleep(0.002)
        assert self.ed, "a janela não abriu"
        while not u.IsWindowVisible(W.HWND(self.h)):
            time.sleep(0.002)
        self.msg(self.ed, 0x0F)
        self.abriu = (time.perf_counter() - self.t0) * 1000

    def janela(self):
        r = []

        @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, _):
            pid, n = W.DWORD(), C.create_unicode_buffer(32)
            u.GetWindowThreadProcessId(W.HWND(h), C.byref(pid))
            u.GetClassNameW(W.HWND(h), n, 32)
            if pid.value == self.p.pid and n.value == "LaudaJanela":
                r.append(h)
            return True
        u.EnumWindows(cb, 0)
        return r[0] if r else None

    def msg(self, h, m, w=0, l=0):
        C.set_last_error(0)
        r = u.SendMessageW(h, m, w, l)
        if not r and C.get_last_error():
            time.sleep(.2)
            assert self.p.poll() is None, f"o app caiu: {self.p.returncode:#x}"
        return r

    def cmd(self, *ns):
        for n in ns:
            self.msg(self.h, 0x111, CMD[n] if isinstance(n, str) else n)

    def tecla(self, *ns):
        for n in ns:
            self.msg(self.ed, 0x100, VK[n])

    def digita(self, s):
        for c in s:
            if c == "\n":
                self.tecla("enter")
            else:
                b = c.encode("utf-16-le")
                for i in range(0, len(b), 2):
                    self.msg(self.ed, 0x102, b[i] | b[i + 1] << 8)

    def texto(self, h=None):
        h = h or self.ed
        n = self.msg(h, 0x0E)
        b = C.create_unicode_buffer(n + 1)
        self.msg(h, 0x0D, n + 1, C.addressof(b))
        return b[:n]

    def por(self, h, s):
        b = C.create_unicode_buffer(s)
        self.msg(h, 0x0C, 0, C.addressof(b))

    def titulo(self):
        return self.texto(self.h)

    def sel(self, a=None, b=None):
        if a is None:
            x, y = W.DWORD(), W.DWORD()
            self.msg(self.ed, 0xB0, C.addressof(x), C.addressof(y))
            return x.value, y.value
        self.msg(self.ed, 0xB1, a, a if b is None else b)

    def em(self, s, fim=False):
        i = self.texto().index(s)
        self.sel(i + (len(s) if fim else 0))

    def foto(self, arq):
        r = W.RECT()
        u.GetWindowRect(W.HWND(self.h), C.byref(r))
        w, h = r.right - r.left, r.bottom - r.top
        d = u.GetDC(None)
        m, b = g.CreateCompatibleDC(d), g.CreateCompatibleBitmap(d, w, h)
        g.SelectObject(m, b)
        u.PrintWindow(self.h, m, 2)
        bi = struct.pack("IiiHHIIiiII", 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
        px = C.create_string_buffer(w * h * 4)
        g.GetDIBits(m, b, 0, h, px, C.create_string_buffer(bi, 44), 0)
        g.DeleteDC(m), g.DeleteObject(b), u.ReleaseDC(None, d)
        a = bytearray(px.raw)
        a[0::4], a[2::4] = a[2::4], a[0::4]
        a[3::4] = b"\xff" * (w * h)
        lin = b"".join(b"\0" + a[y * w * 4:(y + 1) * w * 4] for y in range(h))
        ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
        Path(arq).write_bytes(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + ch(b"IDAT", zlib.compress(lin, 3)) + ch(b"IEND", b""))

    def dialogo(self, t=6):
        r = []

        @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, _):
            pid, n = W.DWORD(), C.create_unicode_buffer(32)
            u.GetWindowThreadProcessId(W.HWND(h), C.byref(pid))
            u.GetClassNameW(W.HWND(h), n, 32)
            if pid.value == self.p.pid and n.value == "#32770" and u.IsWindowVisible(W.HWND(h)):
                r.append(h)
            return True
        espera(lambda: (r.clear(), u.EnumWindows(cb, 0), r)[2], t)
        return r[0] if r else None

    def responde(self, i):
        d = self.dialogo()
        assert d, "nenhum diálogo apareceu"
        time.sleep(.2)
        u.PostMessageW(d, 0x400 + 102, 100 + i, 0)
        assert espera(lambda: not self.dialogo(0.01)), "o diálogo não fechou"

    def salvar_em(self, arq):
        d = self.dialogo()
        assert d, "o diálogo de salvar não abriu"
        time.sleep(.8)
        ach = []

        @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, _):
            n = C.create_unicode_buffer(32)
            u.GetClassNameW(W.HWND(h), n, 32)
            if n.value == "Edit" and u.GetDlgCtrlID(W.HWND(h)) == 1001:
                ach.append(h)
            return True
        u.EnumChildWindows(W.HWND(d), cb, 0)
        sug = self.texto(ach[0])
        self.msg(ach[0], 0xB1, 0, -1)
        for c in str(arq):
            self.msg(ach[0], 0x102, ord(c))
        time.sleep(.3)
        assert self.texto(ach[0]) == str(arq), "o nome não entrou no diálogo; nada foi salvo"
        u.PostMessageW(d, 0x111, 1, 0)
        assert espera(lambda: not self.dialogo(0.01)), "o diálogo de salvar não fechou"
        return sug

    def posta(self, n):
        u.PostMessageW(self.h, 0x111, CMD.get(n, n), 0)

    def memoria(self):
        class P(C.Structure):
            _fields_ = [("cb", W.DWORD), ("pf", W.DWORD)] + [(f"x{i}", C.c_size_t) for i in range(9)]
        p = P()
        p.cb = C.sizeof(p)
        C.WinDLL("psapi").GetProcessMemoryInfo(C.c_void_p(int(self.p._handle)), C.byref(p), p.cb)
        return p.x1 / 2**20, p.x8 / 2**20

    def mata(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()


def espera(f, t=5):
    fim = time.time() + t
    while time.time() < fim:
        if f():
            return True
        time.sleep(0.03)
    return False
