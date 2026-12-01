"""Icone na bandeja do Windows (System Tray) e atalhos globais em ctypes puro.

Zero dependencias externas: desenha um icone pixel art 16x16 do tomate em memoria,
responde a clique duplo, menu de contexto, atalhos globais e reinicio do Explorer.
"""
import ctypes
from ctypes import wintypes
import os
import struct

LRESULT = ctypes.c_ssize_t
WPARAM = ctypes.c_size_t
LPARAM = ctypes.c_ssize_t

WM_NULL = 0x0000
WM_DESTROY = 0x0002
WM_COMMAND = 0x0111
WM_HOTKEY = 0x0312
WM_LBUTTONDBLCLK = 0x0203
WM_RBUTTONUP = 0x0205
WM_CONTEXTMENU = 0x007B
WM_APP = 0x8000
WM_TRAYICON = WM_APP + 1
WM_ATUALIZAR = WM_APP + 2
WM_FECHAR = WM_APP + 3

NIM_ADD = 0x00000000
NIM_MODIFY = 0x00000001
NIM_DELETE = 0x00000002
NIM_SETVERSION = 0x00000004
NIF_MESSAGE = 0x00000001
NIF_ICON = 0x00000002
NIF_TIP = 0x00000004
NOTIFYICON_VERSION_4 = 4

TPM_LEFTALIGN = 0x0000
TPM_BOTTOMALIGN = 0x0020
TPM_RIGHTBUTTON = 0x0002
TPM_RETURNCMD = 0x0100

MF_STRING = 0x00000000
MF_SEPARATOR = 0x00000800
MF_CHECKED = 0x00000008
MF_UNCHECKED = 0x00000000

MOD_ALT = 0x0001
MOD_CONTROL = 0x0002
MOD_NOREPEAT = 0x4000

HK_TOGGLE = 1
HK_SKIP = 2
HK_FESTA = 3
HK_PAUSAR_COMP = 4

ID_TOGGLE = 1001
ID_SKIP = 1002
ID_RESET = 1003
ID_FESTA = 1004
ID_IA = 1005
ID_MOSTRAR = 1006
ID_OPT_AFK = 1007
ID_OPT_DISTR = 1008
ID_OPT_MUSICA = 1009
ID_PAUSAR_COMP = 1010
ID_ABRIR_PAINEL = 1011
ID_ABRIR_PASTA = 1012
ID_SAIR = 1013

CORES_ESTADO = {
    "OK": (0x5F, 0xF0, 0xE0),
    "FOCO": (0x7D, 0xD3, 0xFC),
    "DISTR": (0xFF, 0xC4, 0x28),
    "AFK": (0x9A, 0xA4, 0xB8),
    "MUSICA": (0xC4, 0xA6, 0xFF),
    "CALL": (0xFF, 0x3B, 0x30),
    "IA": (0xFF, 0xD2, 0x3F),
    "FESTA": (0x3B, 0xE0, 0x7F),
    "QUENTE": (0xFF, 0x8A, 0x3D),
    "PAUSADO": (0x7A, 0x84, 0x99),
}

_TOMATE_16 = [
    "......gGGg......",
    "....gGGGGGGg....",
    "...rRRgGGgRRr...",
    "..rRRRRggRRRRr..",
    ".rRhhRRRRRRRRRr.",
    ".rRhRRRRRRRRRRr.",
    "rRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRr",
    "rRRRRkRRRRkRRRRr",
    "rRRRRkRRRRkRRRRr",
    "rRRpRRRRRRRRpRRr",
    ".rRRRRkRRkRRRRr.",
    ".rRRRRRkkRRRRRr.",
    "..rrRRRRRRRRrr..",
    "....rrrrrrrr....",
    "................",
]

_PAL_TOMATE = {
    "R": (0xE8, 0x40, 0x2F, 0xFF),
    "r": (0xA8, 0x26, 0x1E, 0xFF),
    "h": (0xFF, 0x91, 0x78, 0xFF),
    "G": (0x60, 0xC4, 0x54, 0xFF),
    "g": (0x2E, 0x80, 0x34, 0xFF),
    "k": (0x28, 0x0E, 0x0C, 0xFF),
    "p": (0xFF, 0xA0, 0xA0, 0xFF),
}


def pixels_tomate_rgba(estado="OK"):
    """Gera grade 16x16 (topo->baixo) em RGBA com bolinha de status no canto."""
    cor_dot = CORES_ESTADO.get((estado or "OK").upper(), CORES_ESTADO["OK"])
    grade = []
    for y, linha in enumerate(_TOMATE_16):
        row = []
        for x, ch in enumerate(linha):
            if ch == ".":
                row.append((0, 0, 0, 0))
            else:
                row.append(_PAL_TOMATE[ch])
        grade.append(row)
    # Indicador 4x4 no canto inferior direito (contorno escuro + miolo colorido)
    for dy in range(4):
        for dx in range(4):
            y, x = 12 + dy, 12 + dx
            borda = dy in (0, 3) or dx in (0, 3)
            grade[y][x] = (0x14, 0x18, 0x22, 0xFF) if borda else (cor_dot[0], cor_dot[1], cor_dot[2], 0xFF)
    return grade


def montar_dib_icone(estado="OK"):
    """Monta buffer DIB 32-bit BGRA (16x16) para CreateIconFromResourceEx."""
    grade = pixels_tomate_rgba(estado)
    cab = struct.pack("<IiiHHIIiiII", 40, 16, 32, 1, 32, 0, 16 * 16 * 4, 0, 0, 0, 0)
    xor_bits = bytearray()
    for y in range(15, -1, -1):  # DIB e de baixo para cima
        for r, g, b, a in grade[y]:
            xor_bits.extend((b, g, r, a))
    and_mask = b"\x00" * (16 * 4)  # 16 linhas * 4 bytes alinhados a DWORD
    return cab + bytes(xor_bits) + and_mask


if os.name == "nt":
    WNDPROC = ctypes.WINFUNCTYPE(LRESULT, wintypes.HWND, wintypes.UINT, WPARAM, LPARAM)

    class POINT(ctypes.Structure):
        _fields_ = [("x", wintypes.LONG), ("y", wintypes.LONG)]

    class MSG(ctypes.Structure):
        _fields_ = [
            ("hwnd", wintypes.HWND),
            ("message", wintypes.UINT),
            ("wParam", WPARAM),
            ("lParam", LPARAM),
            ("time", wintypes.DWORD),
            ("pt", POINT),
        ]

    class WNDCLASSEXW(ctypes.Structure):
        _fields_ = [
            ("cbSize", wintypes.UINT),
            ("style", wintypes.UINT),
            ("lpfnWndProc", WNDPROC),
            ("cbClsExtra", ctypes.c_int),
            ("cbWndExtra", ctypes.c_int),
            ("hInstance", wintypes.HANDLE),
            ("hIcon", wintypes.HANDLE),
            ("hCursor", wintypes.HANDLE),
            ("hbrBackground", wintypes.HANDLE),
            ("lpszMenuName", wintypes.LPCWSTR),
            ("lpszClassName", wintypes.LPCWSTR),
            ("hIconSm", wintypes.HANDLE),
        ]

    class GUID(ctypes.Structure):
        _fields_ = [
            ("Data1", wintypes.DWORD),
            ("Data2", wintypes.WORD),
            ("Data3", wintypes.WORD),
            ("Data4", ctypes.c_ubyte * 8),
        ]

    class NOTIFYICONDATAW(ctypes.Structure):
        _fields_ = [
            ("cbSize", wintypes.DWORD),
            ("hWnd", wintypes.HWND),
            ("uID", wintypes.UINT),
            ("uFlags", wintypes.UINT),
            ("uCallbackMessage", wintypes.UINT),
            ("hIcon", wintypes.HANDLE),
            ("szTip", wintypes.WCHAR * 128),
            ("dwState", wintypes.DWORD),
            ("dwStateMask", wintypes.DWORD),
            ("szInfo", wintypes.WCHAR * 256),
            ("uTimeoutOrVersion", wintypes.UINT),
            ("szInfoTitle", wintypes.WCHAR * 64),
            ("dwInfoFlags", wintypes.DWORD),
            ("guidItem", GUID),
            ("hBalloonIcon", wintypes.HANDLE),
        ]

    _U32 = ctypes.WinDLL("user32", use_last_error=True)
    _K32 = ctypes.WinDLL("kernel32", use_last_error=True)
    _S32 = ctypes.WinDLL("shell32", use_last_error=True)

    _K32.GetModuleHandleW.argtypes = [wintypes.LPCWSTR]
    _K32.GetModuleHandleW.restype = wintypes.HANDLE

    _U32.RegisterClassExW.argtypes = [ctypes.POINTER(WNDCLASSEXW)]
    _U32.RegisterClassExW.restype = wintypes.ATOM

    _U32.CreateWindowExW.argtypes = [
        wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        wintypes.HWND, wintypes.HANDLE, wintypes.HANDLE, wintypes.LPVOID,
    ]
    _U32.CreateWindowExW.restype = wintypes.HWND

    _U32.DestroyWindow.argtypes = [wintypes.HWND]
    _U32.DestroyWindow.restype = wintypes.BOOL

    _U32.DefWindowProcW.argtypes = [wintypes.HWND, wintypes.UINT, WPARAM, LPARAM]
    _U32.DefWindowProcW.restype = LRESULT

    _U32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, WPARAM, LPARAM]
    _U32.PostMessageW.restype = wintypes.BOOL

    _U32.PostQuitMessage.argtypes = [ctypes.c_int]
    _U32.PostQuitMessage.restype = None

    _U32.GetMessageW.argtypes = [ctypes.POINTER(MSG), wintypes.HWND, wintypes.UINT, wintypes.UINT]
    _U32.GetMessageW.restype = wintypes.BOOL

    _U32.TranslateMessage.argtypes = [ctypes.POINTER(MSG)]
    _U32.TranslateMessage.restype = wintypes.BOOL

    _U32.DispatchMessageW.argtypes = [ctypes.POINTER(MSG)]
    _U32.DispatchMessageW.restype = LRESULT

    _U32.RegisterWindowMessageW.argtypes = [wintypes.LPCWSTR]
    _U32.RegisterWindowMessageW.restype = wintypes.UINT

    _U32.CreateIconFromResourceEx.argtypes = [
        ctypes.c_char_p, wintypes.DWORD, wintypes.BOOL, wintypes.DWORD,
        ctypes.c_int, ctypes.c_int, wintypes.UINT,
    ]
    _U32.CreateIconFromResourceEx.restype = wintypes.HANDLE

    _U32.DestroyIcon.argtypes = [wintypes.HANDLE]
    _U32.DestroyIcon.restype = wintypes.BOOL

    _U32.CreatePopupMenu.argtypes = []
    _U32.CreatePopupMenu.restype = wintypes.HANDLE

    _U32.AppendMenuW.argtypes = [wintypes.HANDLE, wintypes.UINT, ctypes.c_size_t, wintypes.LPCWSTR]
    _U32.AppendMenuW.restype = wintypes.BOOL

    _U32.DestroyMenu.argtypes = [wintypes.HANDLE]
    _U32.DestroyMenu.restype = wintypes.BOOL

    _U32.SetForegroundWindow.argtypes = [wintypes.HWND]
    _U32.SetForegroundWindow.restype = wintypes.BOOL

    _U32.GetCursorPos.argtypes = [ctypes.POINTER(POINT)]
    _U32.GetCursorPos.restype = wintypes.BOOL

    _U32.TrackPopupMenu.argtypes = [
        wintypes.HANDLE, wintypes.UINT, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, wintypes.HWND, wintypes.LPVOID,
    ]
    _U32.TrackPopupMenu.restype = wintypes.BOOL

    _U32.RegisterHotKey.argtypes = [wintypes.HWND, ctypes.c_int, wintypes.UINT, wintypes.UINT]
    _U32.RegisterHotKey.restype = wintypes.BOOL

    _U32.UnregisterHotKey.argtypes = [wintypes.HWND, ctypes.c_int]
    _U32.UnregisterHotKey.restype = wintypes.BOOL

    _S32.Shell_NotifyIconW.argtypes = [wintypes.DWORD, ctypes.POINTER(NOTIFYICONDATAW)]
    _S32.Shell_NotifyIconW.restype = wintypes.BOOL
else:
    _U32 = _K32 = _S32 = None


def criar_hicon(estado="OK"):
    """Cria um HICON 16x16 em memoria para o estado informado."""
    if os.name != "nt":
        return None
    dib = montar_dib_icone(estado)
    return _U32.CreateIconFromResourceEx(dib, len(dib), True, 0x00030000, 16, 16, 0)


def destruir_hicon(hicon):
    if os.name == "nt" and hicon:
        _U32.DestroyIcon(hicon)


class BandejaWindows:
    """Icone de bandeja + menu + atalhos globais executando no loop Win32."""

    def __init__(self, estado_inicial, ler_snapshot, ao_comando):
        self.ler_snapshot = ler_snapshot
        self.ao_comando = ao_comando
        self._estado_atual = estado_inicial or "OK"
        self._dica_atual = "Tomate PC"
        self._hicon = None
        self._hwnd = None
        self._atom = None
        self._hinst = None
        self._wm_taskbar = 0
        self._wndproc = None
        self._nid_ativo = False
        self._atalhos_ok = []

    def atualizar_visual(self, estado, dica):
        """Seguro para chamar de outra thread: posta atualizacao para a thread da janela."""
        self._estado_atual = estado or "OK"
        self._dica_atual = (dica or "Tomate PC")[:127]
        if self._hwnd and os.name == "nt":
            _U32.PostMessageW(self._hwnd, WM_ATUALIZAR, 0, 0)

    def fechar(self):
        if self._hwnd and os.name == "nt":
            _U32.PostMessageW(self._hwnd, WM_FECHAR, 0, 0)

    def _aplicar_icone(self, adicionar=False):
        novo = criar_hicon(self._estado_atual)
        antigo = self._hicon
        if novo:
            self._hicon = novo
        nid = NOTIFYICONDATAW()
        nid.cbSize = ctypes.sizeof(NOTIFYICONDATAW)
        nid.hWnd = self._hwnd
        nid.uID = 1
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP
        nid.uCallbackMessage = WM_TRAYICON
        nid.hIcon = self._hicon
        nid.szTip = self._dica_atual[:127]
        ok = _S32.Shell_NotifyIconW(NIM_ADD if adicionar else NIM_MODIFY, ctypes.byref(nid))
        if adicionar and ok:
            nid.uTimeoutOrVersion = NOTIFYICON_VERSION_4
            _S32.Shell_NotifyIconW(NIM_SETVERSION, ctypes.byref(nid))
            self._nid_ativo = True
        if novo and antigo:
            destruir_hicon(antigo)

    def _abrir_menu(self):
        snap = self.ler_snapshot()
        hmenu = _U32.CreatePopupMenu()
        if not hmenu:
            return
        try:
            fase = snap.get("pomo_resumo", "Pomodoro parado")
            pc_resumo = snap.get("pc_resumo", "PC ativo")
            _U32.AppendMenuW(hmenu, MF_STRING, ID_TOGGLE, "%s  (Ctrl+Alt+P)" % (
                "Pausar Pomodoro" if snap.get("pomo_running") else "Iniciar / retomar Pomodoro"
            ))
            _U32.AppendMenuW(hmenu, MF_STRING, ID_SKIP, "Pular fase  (Ctrl+Alt+S)")
            _U32.AppendMenuW(hmenu, MF_STRING, ID_RESET, "Zerar Pomodoro")
            _U32.AppendMenuW(hmenu, MF_SEPARATOR, 0, None)
            _U32.AppendMenuW(hmenu, MF_STRING, ID_FESTA, "Comemorar tarefa  (Ctrl+Alt+D)")
            _U32.AppendMenuW(hmenu, MF_STRING, ID_IA, "Testar alerta IA")
            _U32.AppendMenuW(hmenu, MF_STRING, ID_MOSTRAR, "Mostrar no relogio agora")
            _U32.AppendMenuW(hmenu, MF_SEPARATOR, 0, None)
            _U32.AppendMenuW(hmenu, MF_STRING | (MF_CHECKED if snap.get("auto_pausar_afk") else MF_UNCHECKED),
                             ID_OPT_AFK, "Pausar foco se AFK")
            _U32.AppendMenuW(hmenu, MF_STRING | (MF_CHECKED if snap.get("vigiar_distr") else MF_UNCHECKED),
                             ID_OPT_DISTR, "Alertar distracao fora do foco")
            _U32.AppendMenuW(hmenu, MF_STRING | (MF_CHECKED if snap.get("priorizar_musica") else MF_UNCHECKED),
                             ID_OPT_MUSICA, "Priorizar musica")
            _U32.AppendMenuW(hmenu, MF_STRING | (MF_CHECKED if snap.get("pausado") else MF_UNCHECKED),
                             ID_PAUSAR_COMP, "Pausar companheiro  (Ctrl+Alt+M)")
            _U32.AppendMenuW(hmenu, MF_SEPARATOR, 0, None)
            _U32.AppendMenuW(hmenu, MF_STRING, ID_ABRIR_PAINEL, "Abrir painel (%s · %s)" % (fase, pc_resumo))
            _U32.AppendMenuW(hmenu, MF_STRING, ID_ABRIR_PASTA, "Abrir pasta de configuracao")
            _U32.AppendMenuW(hmenu, MF_SEPARATOR, 0, None)
            _U32.AppendMenuW(hmenu, MF_STRING, ID_SAIR, "Sair")

            pt = POINT()
            _U32.GetCursorPos(ctypes.byref(pt))
            _U32.SetForegroundWindow(self._hwnd)
            cmd = _U32.TrackPopupMenu(
                hmenu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                pt.x, pt.y, 0, self._hwnd, None,
            )
            _U32.PostMessageW(self._hwnd, WM_NULL, 0, 0)
            if cmd:
                self._tratar_comando(cmd)
        finally:
            _U32.DestroyMenu(hmenu)

    def _tratar_comando(self, cmd):
        mapa = {
            ID_TOGGLE: "toggle",
            ID_SKIP: "skip",
            ID_RESET: "reset",
            ID_FESTA: "festa",
            ID_IA: "ia",
            ID_MOSTRAR: "mostrar",
            ID_OPT_AFK: "opt_afk",
            ID_OPT_DISTR: "opt_distr",
            ID_OPT_MUSICA: "opt_musica",
            ID_PAUSAR_COMP: "pausar_comp",
            ID_ABRIR_PAINEL: "abrir_painel",
            ID_ABRIR_PASTA: "abrir_pasta",
            ID_SAIR: "sair",
        }
        acao = mapa.get(cmd)
        if acao == "sair":
            _U32.DestroyWindow(self._hwnd)
        elif acao:
            self.ao_comando(acao)

    def _wnd_proc(self, hwnd, msg, wparam, lparam):
        if msg == self._wm_taskbar and self._wm_taskbar:
            self._aplicar_icone(adicionar=True)
            return 0
        if msg == WM_ATUALIZAR:
            self._aplicar_icone(adicionar=not self._nid_ativo)
            return 0
        if msg == WM_FECHAR:
            _U32.DestroyWindow(hwnd)
            return 0
        if msg == WM_HOTKEY:
            hk = {HK_TOGGLE: "toggle", HK_SKIP: "skip", HK_FESTA: "festa", HK_PAUSAR_COMP: "pausar_comp"}.get(wparam)
            if hk:
                self.ao_comando(hk)
            return 0
        if msg == WM_TRAYICON:
            ev = lparam & 0xFFFF
            if ev in (WM_RBUTTONUP, WM_CONTEXTMENU):
                self._abrir_menu()
            elif ev == WM_LBUTTONDBLCLK:
                self.ao_comando("toggle")
            return 0
        if msg == WM_COMMAND:
            self._tratar_comando(wparam & 0xFFFF)
            return 0
        if msg == WM_DESTROY:
            self._limpar()
            _U32.PostQuitMessage(0)
            return 0
        return _U32.DefWindowProcW(hwnd, msg, wparam, lparam)

    def _limpar(self):
        for hk in self._atalhos_ok:
            _U32.UnregisterHotKey(self._hwnd, hk)
        self._atalhos_ok.clear()
        if self._nid_ativo and self._hwnd:
            nid = NOTIFYICONDATAW()
            nid.cbSize = ctypes.sizeof(NOTIFYICONDATAW)
            nid.hWnd = self._hwnd
            nid.uID = 1
            _S32.Shell_NotifyIconW(NIM_DELETE, ctypes.byref(nid))
            self._nid_ativo = False
        if self._hicon:
            destruir_hicon(self._hicon)
            self._hicon = None

    def executar(self):
        """Abre janela oculta, registra icone/atalhos e entra no loop de mensagens."""
        if os.name != "nt":
            raise RuntimeError("Bandeja disponivel apenas no Windows")
        self._wm_taskbar = _U32.RegisterWindowMessageW("TaskbarCreated")
        self._hinst = _K32.GetModuleHandleW(None)
        self._wndproc = WNDPROC(self._wnd_proc)
        classe = "TomatePcTrayWnd_%d" % os.getpid()
        wc = WNDCLASSEXW()
        wc.cbSize = ctypes.sizeof(WNDCLASSEXW)
        wc.lpfnWndProc = self._wndproc
        wc.hInstance = self._hinst
        wc.lpszClassName = classe
        self._atom = _U32.RegisterClassExW(ctypes.byref(wc))
        if not self._atom:
            raise OSError("RegisterClassExW falhou: %d" % ctypes.get_last_error())
        self._hwnd = _U32.CreateWindowExW(
            0, classe, "Tomate PC", 0, 0, 0, 0, 0, None, None, self._hinst, None
        )
        if not self._hwnd:
            raise OSError("CreateWindowExW falhou: %d" % ctypes.get_last_error())
        self._aplicar_icone(adicionar=True)
        for hid, vk in ((HK_TOGGLE, ord("P")), (HK_SKIP, ord("S")), (HK_FESTA, ord("D")), (HK_PAUSAR_COMP, ord("M"))):
            if _U32.RegisterHotKey(self._hwnd, hid, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, vk):
                self._atalhos_ok.append(hid)
        msg = MSG()
        while _U32.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
            _U32.TranslateMessage(ctypes.byref(msg))
            _U32.DispatchMessageW(ctypes.byref(msg))
