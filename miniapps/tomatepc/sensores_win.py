"""Sensores de PC no Windows (apenas biblioteca padrao + ctypes/winreg).

Todos os acessos Win32 declaram argtypes e restype explicitos para seguranca em 64 bits.
Nao guarda logs de titulos de janelas nem gera janelas de console (CREATE_NO_WINDOW).
"""
import ctypes
from ctypes import wintypes
import json
import os
import queue
import shutil
import subprocess
import threading
import time

if os.name == "nt":
    import winreg


def _setup_win32():
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

    user32.GetForegroundWindow.argtypes = []
    user32.GetForegroundWindow.restype = wintypes.HWND

    user32.GetWindowTextLengthW.argtypes = [wintypes.HWND]
    user32.GetWindowTextLengthW.restype = ctypes.c_int

    user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetWindowTextW.restype = ctypes.c_int

    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD

    class LASTINPUTINFO(ctypes.Structure):
        _fields_ = [("cbSize", wintypes.UINT), ("dwTime", wintypes.DWORD)]

    user32.GetLastInputInfo.argtypes = [ctypes.POINTER(LASTINPUTINFO)]
    user32.GetLastInputInfo.restype = wintypes.BOOL

    user32.OpenInputDesktop.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    user32.OpenInputDesktop.restype = wintypes.HANDLE

    user32.CloseDesktop.argtypes = [wintypes.HANDLE]
    user32.CloseDesktop.restype = wintypes.BOOL

    kernel32.GetTickCount.argtypes = []
    kernel32.GetTickCount.restype = wintypes.DWORD

    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.OpenProcess.restype = wintypes.HANDLE

    kernel32.QueryFullProcessImageNameW.argtypes = [
        wintypes.HANDLE,
        wintypes.DWORD,
        wintypes.LPWSTR,
        ctypes.POINTER(wintypes.DWORD),
    ]
    kernel32.QueryFullProcessImageNameW.restype = wintypes.BOOL

    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel32.CloseHandle.restype = wintypes.BOOL

    class FILETIME(ctypes.Structure):
        _fields_ = [("dwLowDateTime", wintypes.DWORD), ("dwHighDateTime", wintypes.DWORD)]

    kernel32.GetSystemTimes.argtypes = [
        ctypes.POINTER(FILETIME),
        ctypes.POINTER(FILETIME),
        ctypes.POINTER(FILETIME),
    ]
    kernel32.GetSystemTimes.restype = wintypes.BOOL

    class MEMORYSTATUSEX(ctypes.Structure):
        _fields_ = [
            ("dwLength", wintypes.DWORD),
            ("dwMemoryLoad", wintypes.DWORD),
            ("ullTotalPhys", ctypes.c_uint64),
            ("ullAvailPhys", ctypes.c_uint64),
            ("ullTotalPageFile", ctypes.c_uint64),
            ("ullAvailPageFile", ctypes.c_uint64),
            ("ullTotalVirtual", ctypes.c_uint64),
            ("ullAvailVirtual", ctypes.c_uint64),
            ("ullAvailExtendedVirtual", ctypes.c_uint64),
        ]

    kernel32.GlobalMemoryStatusEx.argtypes = [ctypes.POINTER(MEMORYSTATUSEX)]
    kernel32.GlobalMemoryStatusEx.restype = wintypes.BOOL

    return user32, kernel32, LASTINPUTINFO, FILETIME, MEMORYSTATUSEX


if os.name == "nt":
    _U32, _K32, _LASTINPUTINFO, _FILETIME, _MEMORYSTATUSEX = _setup_win32()
else:
    _U32 = _K32 = _LASTINPUTINFO = _FILETIME = _MEMORYSTATUSEX = None

_PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
_DESKTOP_SWITCHDESKTOP = 0x0100
_CREATE_NO_WINDOW = 0x08000000


def ler_janela_ativa():
    """Retorna (exe_em_minusculas, titulo_janela) ou ('', '')."""
    if os.name != "nt":
        return "", ""
    try:
        hwnd = _U32.GetForegroundWindow()
        if not hwnd:
            return "", ""
        n = _U32.GetWindowTextLengthW(hwnd)
        titulo = ""
        if n > 0:
            buf = ctypes.create_unicode_buffer(min(n + 1, 512))
            _U32.GetWindowTextW(hwnd, buf, len(buf))
            titulo = buf.value
        pid = wintypes.DWORD(0)
        _U32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        exe = ""
        if pid.value:
            h = _K32.OpenProcess(_PROCESS_QUERY_LIMITED_INFORMATION, False, pid.value)
            if h:
                try:
                    pbuf = ctypes.create_unicode_buffer(512)
                    plen = wintypes.DWORD(len(pbuf))
                    if _K32.QueryFullProcessImageNameW(h, 0, pbuf, ctypes.byref(plen)):
                        exe = os.path.basename(pbuf.value).lower()
                finally:
                    _K32.CloseHandle(h)
        return exe, titulo
    except Exception:
        return "", ""


def ler_inatividade_s():
    """Retorna (segundos_sem_teclado_ou_mouse, tela_bloqueada)."""
    if os.name != "nt":
        return 0.0, False
    bloqueado = False
    try:
        hdesk = _U32.OpenInputDesktop(0, False, _DESKTOP_SWITCHDESKTOP)
        if not hdesk:
            bloqueado = True
        else:
            _U32.CloseDesktop(hdesk)
    except Exception:
        pass
    try:
        lii = _LASTINPUTINFO()
        lii.cbSize = ctypes.sizeof(_LASTINPUTINFO)
        if not _U32.GetLastInputInfo(ctypes.byref(lii)):
            return 0.0, bloqueado
        agora = _K32.GetTickCount()
        diff_ms = (agora - lii.dwTime) & 0xFFFFFFFF
        return diff_ms / 1000.0, bloqueado
    except Exception:
        return 0.0, bloqueado


def _nome_consentimento(subchave):
    if "#" in subchave:
        return os.path.basename(subchave.replace("#", "\\")).lower()
    return subchave.split("_")[0].lower()


def _subchave_ativa(key):
    try:
        start, _ = winreg.QueryValueEx(key, "LastUsedTimeStart")
        stop, _ = winreg.QueryValueEx(key, "LastUsedTimeStop")
        return int(start) > 0 and int(stop) == 0
    except OSError:
        return False


def ler_mic_cam(ignorar=None):
    """Consulta o ConsentStore do Windows; retorna (mic_ativo, cam_ativo, nome_app)."""
    if os.name != "nt":
        return False, False, ""
    ignorar_l = [x.lower() for x in (ignorar or [])]
    mic_ativo = False
    cam_ativo = False
    app_achado = ""

    def varrer(recurso):
        base = r"Software\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\%s" % recurso
        for sufixo in ("", r"\NonPackaged"):
            try:
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER, base + sufixo) as root:
                    i = 0
                    while True:
                        try:
                            nome = winreg.EnumKey(root, i)
                            i += 1
                        except OSError:
                            break
                        if nome == "NonPackaged":
                            continue
                        app = _nome_consentimento(nome)
                        if any(ig in app for ig in ignorar_l):
                            continue
                        try:
                            with winreg.OpenKey(root, nome) as sub:
                                if _subchave_ativa(sub):
                                    return True, app
                        except OSError:
                            continue
            except OSError:
                continue
        return False, ""

    mic_ativo, app_m = varrer("microphone")
    cam_ativo, app_c = varrer("webcam")
    app_achado = app_m or app_c
    return mic_ativo, cam_ativo, app_achado


def _ft_int(ft):
    return (ft.dwHighDateTime << 32) | ft.dwLowDateTime


class MonitorCarga:
    """Le CPU % (GetSystemTimes), RAM % (GlobalMemoryStatusEx) e GPU % opcional (nvidia-smi)."""

    def __init__(self, monitorar_gpu=True):
        self.monitorar_gpu = monitorar_gpu
        self._nvidia = shutil.which("nvidia-smi") if os.name == "nt" else None
        self._ult_idle = None
        self._ult_kernel = None
        self._ult_user = None
        self._ult_gpu_at = 0.0
        self._ult_gpu_pct = 0.0
        self._amostrar_cpu()

    def _amostrar_cpu(self):
        if os.name != "nt":
            return 0.0
        idle, kernel, user = _FILETIME(), _FILETIME(), _FILETIME()
        if not _K32.GetSystemTimes(ctypes.byref(idle), ctypes.byref(kernel), ctypes.byref(user)):
            return 0.0
        i_now, k_now, u_now = _ft_int(idle), _ft_int(kernel), _ft_int(user)
        if self._ult_idle is None:
            self._ult_idle, self._ult_kernel, self._ult_user = i_now, k_now, u_now
            return 0.0
        di = i_now - self._ult_idle
        dk = k_now - self._ult_kernel
        du = u_now - self._ult_user
        self._ult_idle, self._ult_kernel, self._ult_user = i_now, k_now, u_now
        total = dk + du
        if total <= 0:
            return 0.0
        uso = (total - di) * 100.0 / total
        return max(0.0, min(100.0, uso))

    def _ler_ram(self):
        if os.name != "nt":
            return 0.0
        st = _MEMORYSTATUSEX()
        st.dwLength = ctypes.sizeof(_MEMORYSTATUSEX)
        if _K32.GlobalMemoryStatusEx(ctypes.byref(st)):
            return float(st.dwMemoryLoad)
        return 0.0

    def _ler_gpu(self, agora):
        if not self.monitorar_gpu or not self._nvidia:
            return 0.0
        if agora - self._ult_gpu_at < 10.0:
            return self._ult_gpu_pct
        self._ult_gpu_at = agora
        try:
            res = subprocess.run(
                [self._nvidia, "--query-gpu=utilization.gpu", "--format=csv,noheader,nounits"],
                capture_output=True,
                text=True,
                timeout=2,
                creationflags=_CREATE_NO_WINDOW,
            )
            if res.returncode == 0 and res.stdout.strip():
                vals = [float(l.strip()) for l in res.stdout.splitlines() if l.strip()]
                if vals:
                    self._ult_gpu_pct = max(0.0, min(100.0, max(vals)))
        except Exception:
            pass
        return self._ult_gpu_pct

    def ler(self, agora=None):
        agora = time.monotonic() if agora is None else agora
        return self._amostrar_cpu(), self._ler_ram(), self._ler_gpu(agora)


_PS_SMTC_SCRIPT = r"""
$ErrorActionPreference = 'SilentlyContinue'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager,Windows.Media.Control,ContentType=WindowsRuntime]
$asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
  $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
})[0]
function Await($op, $t) {
  $m = $asTaskGeneric.MakeGenericMethod($t)
  $task = $m.Invoke($null, @($op))
  $task.Wait(1500) | Out-Null
  return $task.Result
}
$mgr = Await ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager]::RequestAsync()) ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager])
while ($true) {
  $out = @{ playing = $false; title = ''; artist = ''; app = '' }
  try {
    $sess = $mgr.GetCurrentSession()
    if ($sess) {
      $pb = $sess.GetPlaybackInfo()
      $st = [string]$pb.PlaybackStatus
      if ($st -eq 'Playing') {
        $props = Await ($sess.TryGetMediaPropertiesAsync()) ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionMediaProperties])
        $out.playing = $true
        if ($props) {
          $out.title = [string]$props.Title
          $out.artist = [string]$props.Artist
        }
        $out.app = [string]$sess.SourceAppUserModelId
      }
    }
  } catch {}
  [Console]::Out.WriteLine(($out | ConvertTo-Json -Compress))
  [Console]::Out.Flush()
  Start-Sleep -Seconds 3
}
"""


class LeitorMidiaSMTC:
    """Mantem UM unico PowerShell oculto lendo SMTC em segundo plano."""

    def __init__(self):
        self._lock = threading.Lock()
        self._estado = {"playing": False, "title": "", "artist": "", "app": ""}
        self._proc = None
        self._parar = threading.Event()
        self._thread = None
        if os.name == "nt":
            self._thread = threading.Thread(target=self._loop, name="tomatepc-smtc", daemon=True)
            self._thread.start()

    def _loop(self):
        while not self._parar.is_set():
            try:
                self._proc = subprocess.Popen(
                    ["powershell.exe", "-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden", "-Command", _PS_SMTC_SCRIPT],
                    stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,
                    stdin=subprocess.DEVNULL,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    creationflags=_CREATE_NO_WINDOW,
                )
                for linha in self._proc.stdout:
                    if self._parar.is_set():
                        break
                    linha = linha.strip()
                    if not linha or not linha.startswith("{"):
                        continue
                    try:
                        d = json.loads(linha)
                        with self._lock:
                            self._estado = {
                                "playing": bool(d.get("playing")),
                                "title": str(d.get("title") or ""),
                                "artist": str(d.get("artist") or ""),
                                "app": str(d.get("app") or ""),
                            }
                    except ValueError:
                        pass
            except Exception:
                pass
            finally:
                self._matar_proc()
            if not self._parar.is_set():
                self._parar.wait(5.0)

    def _matar_proc(self):
        p = self._proc
        self._proc = None
        if p is not None:
            try:
                p.terminate()
                p.wait(timeout=1.5)
            except Exception:
                try:
                    p.kill()
                except Exception:
                    pass

    def ler(self):
        with self._lock:
            e = self._estado
            return e["playing"], e["title"], e["artist"], e["app"]

    def fechar(self):
        self._parar.set()
        self._matar_proc()
