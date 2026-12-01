"""Bandeja e leitura da chave do relógio por APIs nativas do Windows."""

from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w


def vincular(dll, nome, retorno, *argumentos):
    funcao = getattr(dll, nome)
    funcao.restype = retorno
    funcao.argtypes = argumentos
    return funcao


user32 = c.WinDLL("user32", use_last_error=True)
kernel32 = c.WinDLL("kernel32", use_last_error=True)
shell32 = c.WinDLL("shell32", use_last_error=True)
advapi32 = c.WinDLL("advapi32", use_last_error=True)
WndProc = c.WINFUNCTYPE(c.c_ssize_t, w.HWND, w.UINT, w.WPARAM, w.LPARAM)

CREDENCIAL = "SmallTV Companheiro"
CRED_TYPE_GENERIC = 1
WM_CLOSE = 0x0010
WM_DESTROY = 0x0002
WM_NULL = 0
WM_CONTEXTMENU = 0x007B
WM_LBUTTONDBLCLK = 0x0203
WM_RBUTTONUP = 0x0205
WM_BANDEJA = 0x8001
NIM_ADD, NIM_DELETE, NIM_SETFOCUS, NIM_SETVERSION = 0, 2, 3, 4
NIF_MESSAGE, NIF_ICON, NIF_TIP, NIF_SHOWTIP = 1, 2, 4, 0x80
TPM_RIGHTBUTTON, TPM_RETURNCMD = 2, 0x100


class Credencial(c.Structure):
    _fields_ = [
        ("flags", w.DWORD), ("tipo", w.DWORD), ("alvo", w.LPWSTR), ("comentario", w.LPWSTR),
        ("alterada", w.FILETIME), ("tamanho", w.DWORD), ("segredo", c.c_void_p),
        ("persistencia", w.DWORD), ("quantidade_atributos", w.DWORD), ("atributos", c.c_void_p),
        ("alias", w.LPWSTR), ("usuario", w.LPWSTR),
    ]


def ler_chave():
    """CredReadW consulta exclusivamente a entrada genérica do SmallTV."""
    ponteiro = c.POINTER(Credencial)
    cred_read = vincular(advapi32, "CredReadW", w.BOOL, w.LPCWSTR, w.DWORD, w.DWORD, c.POINTER(ponteiro))
    cred_free = vincular(advapi32, "CredFree", None, c.c_void_p)
    credencial = ponteiro()
    if not cred_read(CREDENCIAL, CRED_TYPE_GENERIC, 0, c.byref(credencial)):
        raise c.WinError(c.get_last_error())
    try:
        entrada = credencial.contents
        if not entrada.segredo or entrada.tamanho not in (32, 33, 64, 66):
            raise ValueError("tamanho da chave inválido")
        bruto = c.string_at(entrada.segredo, entrada.tamanho)
        return bruto.decode("utf-16-le" if entrada.tamanho >= 64 else "ascii").rstrip("\x00")
    finally:
        cred_free(credencial)


@contextmanager
def instancia_unica():
    criar = vincular(kernel32, "CreateMutexW", w.HANDLE, c.c_void_p, w.BOOL, w.LPCWSTR)
    fechar = vincular(kernel32, "CloseHandle", w.BOOL, w.HANDLE)
    c.set_last_error(0)
    mutex = criar(None, False, r"Local\SmallTV-Companheiro")
    erro = c.get_last_error()
    if not mutex:
        raise c.WinError(erro)
    try:
        yield erro != 183  # ERROR_ALREADY_EXISTS
    finally:
        fechar(mutex)


def aviso(mensagem):
    mostrar = vincular(user32, "MessageBoxW", c.c_int, w.HWND, w.LPCWSTR, w.LPCWSTR, w.UINT)
    mostrar(None, mensagem, CREDENCIAL, 0x30)


class ClasseJanela(c.Structure):
    _fields_ = [
        ("style", w.UINT), ("wnd_proc", WndProc), ("cls_extra", c.c_int),
        ("wnd_extra", c.c_int), ("instancia", w.HINSTANCE), ("icone", w.HICON),
        ("cursor", w.HANDLE), ("fundo", w.HBRUSH), ("menu", w.LPCWSTR), ("nome", w.LPCWSTR),
    ]


class Notificacao(c.Structure):
    _fields_ = [
        ("tamanho", w.DWORD), ("janela", w.HWND), ("id", w.UINT), ("flags", w.UINT),
        ("mensagem", w.UINT), ("icone", w.HICON), ("dica", w.WCHAR * 128),
        ("estado", w.DWORD), ("mascara", w.DWORD), ("info", w.WCHAR * 256),
        ("versao", w.UINT), ("titulo", w.WCHAR * 64), ("flags_info", w.DWORD),
        ("guid", c.c_ubyte * 16), ("icone_balao", w.HICON),
    ]


class Bandeja:
    def __init__(self, nome, painel, pausa, pausado, log, falha):
        self.nome = nome
        self.painel = painel
        self.pausa = pausa
        self.pausado = pausado
        self.log = log
        self.falha = falha
        self.dados = Notificacao()
        self.notify = vincular(shell32, "Shell_NotifyIconW", w.BOOL, w.DWORD, c.POINTER(Notificacao))
        self.def_proc = vincular(user32, "DefWindowProcW", c.c_ssize_t, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
        self.destruir = vincular(user32, "DestroyWindow", w.BOOL, w.HWND)
        self.quit = vincular(user32, "PostQuitMessage", None, c.c_int)
        self.wnd_proc = WndProc(self._mensagem)
        registrar_mensagem = vincular(user32, "RegisterWindowMessageW", w.UINT, w.LPCWSTR)
        self.taskbar_created = registrar_mensagem("TaskbarCreated")
        self.versao4 = False

    def _adicionar_icone(self):
        if not self.notify(NIM_ADD, c.byref(self.dados)):
            raise OSError("falha ao adicionar ícone da bandeja")
        self.versao4 = bool(self.notify(NIM_SETVERSION, c.byref(self.dados)))

    def _mensagem(self, janela, mensagem, wparam, lparam):
        try:
            if mensagem == WM_BANDEJA:
                evento = lparam & 0xFFFF
                contexto = WM_CONTEXTMENU if self.versao4 else WM_RBUTTONUP
                if evento == contexto:
                    self._menu(janela)
                elif evento == WM_LBUTTONDBLCLK:
                    self.painel()
                return 0
            if mensagem == WM_CLOSE:
                self.destruir(janela)
                return 0
            if mensagem == WM_DESTROY:
                self.notify(NIM_DELETE, c.byref(self.dados))
                self.quit(0)
                return 0
            if self.taskbar_created and mensagem == self.taskbar_created:
                self._adicionar_icone()
                return 0
        except Exception:
            self.falha()
            return 0
        return self.def_proc(janela, mensagem, wparam, lparam)

    def _menu(self, janela):
        criar = vincular(user32, "CreatePopupMenu", w.HMENU)
        destruir = vincular(user32, "DestroyMenu", w.BOOL, w.HMENU)
        adicionar = vincular(user32, "AppendMenuW", w.BOOL, w.HMENU, w.UINT, c.c_size_t, w.LPCWSTR)
        posicao = vincular(user32, "GetCursorPos", w.BOOL, c.POINTER(w.POINT))
        primeiro_plano = vincular(user32, "SetForegroundWindow", w.BOOL, w.HWND)
        exibir = vincular(user32, "TrackPopupMenu", w.BOOL, w.HMENU, w.UINT, c.c_int, c.c_int,
                          c.c_int, w.HWND, c.c_void_p)
        postar = vincular(user32, "PostMessageW", w.BOOL, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
        itens = (
            ("Abrir painel do relógio", self.painel),
            ("Retomar envios" if self.pausado() else "Pausar envios", self.pausa),
            ("Ver log", self.log),
            ("Sair", lambda: self.destruir(janela)),
        )
        menu = criar()
        if not menu:
            raise c.WinError(c.get_last_error())
        try:
            for id_item, (rotulo, _) in enumerate(itens, 1):
                if not adicionar(menu, 0, id_item, rotulo):
                    raise c.WinError(c.get_last_error())
            ponto = w.POINT()
            posicao(c.byref(ponto))
            primeiro_plano(janela)
            selecao = exibir(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, ponto.x, ponto.y, 0, janela, None)
            postar(janela, WM_NULL, 0, 0)
        finally:
            destruir(menu)
        self.notify(NIM_SETFOCUS, c.byref(self.dados))
        if 1 <= selecao <= len(itens):
            itens[selecao - 1][1]()

    def executar(self):
        obter_instancia = vincular(kernel32, "GetModuleHandleW", w.HMODULE, w.LPCWSTR)
        registrar_classe = vincular(user32, "RegisterClassW", w.WORD, c.POINTER(ClasseJanela))
        remover_classe = vincular(user32, "UnregisterClassW", w.BOOL, w.LPCWSTR, w.HINSTANCE)
        criar_janela = vincular(user32, "CreateWindowExW", w.HWND, w.DWORD, w.LPCWSTR, w.LPCWSTR,
                                w.DWORD, c.c_int, c.c_int, c.c_int, c.c_int,
                                w.HWND, w.HMENU, w.HINSTANCE, c.c_void_p)
        carregar_icone = vincular(user32, "LoadIconW", w.HICON, w.HINSTANCE, c.c_void_p)
        mensagem = vincular(user32, "GetMessageW", w.BOOL, c.POINTER(w.MSG), w.HWND, w.UINT, w.UINT)
        traduzir = vincular(user32, "TranslateMessage", w.BOOL, c.POINTER(w.MSG))
        despachar = vincular(user32, "DispatchMessageW", c.c_ssize_t, c.POINTER(w.MSG))
        janela_viva = vincular(user32, "IsWindow", w.BOOL, w.HWND)
        classe = ClasseJanela(wnd_proc=self.wnd_proc, instancia=obter_instancia(None), nome="SmallTVCompanheiroTray")
        if not registrar_classe(c.byref(classe)):
            raise c.WinError(c.get_last_error())
        janela = None
        try:
            janela = criar_janela(0, classe.nome, self.nome, 0, 0, 0, 0, 0, None, None, classe.instancia, None)
            if not janela:
                raise c.WinError(c.get_last_error())
            self.dados.tamanho = c.sizeof(self.dados)
            self.dados.janela = janela
            self.dados.id = 1
            self.dados.flags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP
            self.dados.mensagem = WM_BANDEJA
            self.dados.icone = carregar_icone(None, 32512)  # IDI_APPLICATION
            self.dados.dica = self.nome
            self.dados.versao = 4  # NOTIFYICON_VERSION_4
            self._adicionar_icone()
            msg = w.MSG()
            while True:
                status = mensagem(c.byref(msg), None, 0, 0)
                if status == 0:
                    break
                if status == -1:
                    raise c.WinError(c.get_last_error())
                traduzir(c.byref(msg))
                despachar(c.byref(msg))
        finally:
            if janela and janela_viva(janela):
                self.destruir(janela)
            remover_classe(classe.nome, classe.instancia)
