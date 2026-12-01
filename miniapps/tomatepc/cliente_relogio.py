"""Cliente HTTP local para o SmallTV Pomodoro (biblioteca padrao apenas).

Regra K13:
- So conversa com IPv4 privado/loopback/link-local ou host *.local.
- Nunca usa proxy do ambiente/Windows e nunca segue redirecionamentos 30x.
- A chave de escrita vem de SMALLTV_CHAVE (32 hex) e nunca vai para disco nem log.
- A senha opcional do painel vem de SMALLTV_SENHA (somente /api/state e /api/cmd).
- Erros 401/403/404/429/3xx aplicam espera de 10 minutos sem travar o painel do navegador.
"""
import base64
import ipaddress
import json
import os
import re
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

ESPERA_RECUSA = 600
COMANDOS_VALIDOS = ("start", "pause", "toggle", "skip", "reset", "focus", "short", "long")


def pasta_estado():
    """Pasta de estado/config local do tomatepc (%LOCALAPPDATA%\\tomatepc no Windows)."""
    if os.environ.get("TOMATEPC_DIR"):
        return os.environ["TOMATEPC_DIR"]
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_STATE_HOME") or os.path.expanduser("~/.local/state")
    return os.path.join(base, "tomatepc")


def destino_seguro(texto):
    """Aceita somente IPv4 privado/loopback/link-local ou nome .local."""
    t = (texto or "").strip()
    if t.lower().endswith(".local") and all(c.isalnum() or c in "-." for c in t) and len(t) <= 63:
        return t
    try:
        ip = ipaddress.IPv4Address(t)
    except ValueError:
        raise ValueError("use o IP do relogio (192.168.x.x) ou o nome .local dele") from None
    if not (ip.is_private or ip.is_loopback or ip.is_link_local):
        raise ValueError("o relogio tem de estar na rede local (IP privado)")
    return t


class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """Nunca segue 30x para nao vazar Authorization nem trocar POST por GET."""

    def redirect_request(self, *args, **kwargs):
        return None


_ABRIR = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


def chave_do_ambiente(obrigatoria=True):
    """Le SMALLTV_CHAVE (32 hex) sem imprimir nem gravar em disco."""
    chave = (os.environ.get("SMALLTV_CHAVE") or "").strip()
    if not chave and not obrigatoria:
        return None
    if not re.fullmatch(r"[0-9a-fA-F]{32}", chave):
        raise ValueError(
            "defina SMALLTV_CHAVE com a chave de escrita do relogio (32 hex, "
            "criada no painel em Ajustes -> Home Assistant); a senha do painel nao serve"
        )
    return chave


def senha_do_ambiente():
    """Le SMALLTV_SENHA opcional para /api/state e /api/cmd."""
    s = os.environ.get("SMALLTV_SENHA")
    return s if s else None


def gravar_ultimo(resultado, quando=None, pasta=None):
    """Registra somente horario e status curto em ultimo.txt, sem segredos nem titulos."""
    tmp = None
    try:
        pasta = pasta or pasta_estado()
        os.makedirs(pasta, exist_ok=True)
        agora = time.time() if quando is None else quando
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(agora)), resultado)
        fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".ultimo-", suffix=".tmp")
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(linha)
        os.replace(tmp, os.path.join(pasta, "ultimo.txt"))
        tmp = None
    except Exception:
        if tmp:
            try:
                os.unlink(tmp)
            except OSError:
                pass


class Recusa(str):
    def __new__(cls, texto, definitiva=False, codigo=0):
        obj = super().__new__(cls, texto)
        obj.definitiva = definitiva
        obj.codigo = codigo
        return obj


def _basic_auth(senha):
    token = base64.b64encode(("admin:" + senha).encode("utf-8")).decode("ascii")
    return "Basic " + token


def _tratar_http(e, segredo=None, rota="apps"):
    if 300 <= e.code < 400:
        return Recusa("redirecionamento (%d) recusado" % e.code, True, e.code)
    if e.code == 401:
        if rota == "apps":
            return Recusa("chave recusada (401): confira SMALLTV_CHAVE", True, 401)
        return Recusa("senha recusada (401): confira SMALLTV_SENHA", True, 401)
    if e.code == 403:
        return Recusa("recusado (403): use IP/smalltv.local e ative a chave no painel", True, 403)
    if e.code == 404:
        return Recusa("rota ausente (404): atualize o firmware do relogio", True, 404)
    if e.code == 429:
        return Recusa("bloqueio temporario (429)", True, 429)
    try:
        detalhe = e.read(80).decode("utf-8", "replace").strip()
    except Exception:
        detalhe = ""
    if segredo:
        detalhe = detalhe.replace(segredo, "[oculto]")
    return Recusa("recusado (%d): %s" % (e.code, detalhe), False, e.code)


class ClienteRelogio:
    """Mantem host, credenciais em memoria e backoff separado para chave e painel."""

    def __init__(self, host, chave=None, senha=None, timeout=5, agora=time.time):
        self.host = destino_seguro(host)
        self.chave = chave
        self.senha = senha
        self.timeout = timeout
        self.agora = agora
        self._proxima_chave = 0.0
        self._proxima_painel = 0.0

    def em_espera_chave(self):
        return self.agora() < self._proxima_chave

    def em_espera_painel(self):
        return self.agora() < self._proxima_painel

    def enviar_dados(self, valores, ttl=120):
        """POST /api/apps/data. Retorna None em sucesso ou Recusa."""
        if not self.chave:
            return Recusa("SMALLTV_CHAVE ausente", True, 401)
        if self.em_espera_chave():
            return Recusa("aguardando backoff da chave", False, 0)
        corpo = json.dumps({"ttl": int(ttl), "values": valores}, separators=(",", ":")).encode("utf-8")
        req = urllib.request.Request("http://%s/api/apps/data" % self.host, data=corpo, method="POST")
        req.add_header("Content-Type", "application/json")
        req.add_header("X-SmallTV", "1")
        req.add_header("Authorization", "Bearer " + self.chave)
        try:
            with _ABRIR.open(req, timeout=self.timeout) as r:
                r.read(256)
            return None
        except urllib.error.HTTPError as e:
            rec = _tratar_http(e, self.chave, "apps")
            if rec.definitiva:
                self._proxima_chave = self.agora() + ESPERA_RECUSA
            return rec
        except (urllib.error.URLError, OSError) as e:
            return Recusa("sem resposta do relogio (%s)" % getattr(e, "reason", e))

    def mostrar_agora(self, pkg="pc-tomate", secs=15):
        """POST /api/apps/show. Retorna (True, None) ou (False, Recusa); 409 ocupado e tratado como benigno."""
        if not self.chave:
            return False, Recusa("SMALLTV_CHAVE ausente", True, 401)
        if self.em_espera_chave():
            return False, Recusa("aguardando backoff da chave", False, 0)
        s = max(5, min(60, int(secs)))
        corpo = json.dumps({"pkg": pkg, "s": s}, separators=(",", ":")).encode("utf-8")
        req = urllib.request.Request("http://%s/api/apps/show" % self.host, data=corpo, method="POST")
        req.add_header("Content-Type", "application/json")
        req.add_header("X-SmallTV", "1")
        req.add_header("Authorization", "Bearer " + self.chave)
        try:
            with _ABRIR.open(req, timeout=self.timeout) as r:
                r.read(256)
            return True, None
        except urllib.error.HTTPError as e:
            if e.code == 409:
                return False, Recusa("ocupado (409)", False, 409)
            rec = _tratar_http(e, self.chave, "apps")
            if rec.definitiva:
                self._proxima_chave = self.agora() + ESPERA_RECUSA
            return False, rec
        except (urllib.error.URLError, OSError) as e:
            return False, Recusa("sem resposta do relogio (%s)" % getattr(e, "reason", e))

    def ler_estado_pomodoro(self):
        """GET /api/state. Retorna (dict, None) ou (None, Recusa)."""
        if self.em_espera_painel():
            return None, Recusa("aguardando backoff do painel", False, 0)
        req = urllib.request.Request("http://%s/api/state" % self.host, method="GET")
        if self.senha:
            req.add_header("Authorization", _basic_auth(self.senha))
        try:
            with _ABRIR.open(req, timeout=self.timeout) as r:
                dados = json.loads(r.read(4096).decode("utf-8", "replace"))
            return dados, None
        except urllib.error.HTTPError as e:
            rec = _tratar_http(e, self.senha, "painel")
            if rec.definitiva:
                self._proxima_painel = self.agora() + ESPERA_RECUSA
            return None, rec
        except (urllib.error.URLError, OSError, ValueError) as e:
            return None, Recusa("falha ao ler estado (%s)" % getattr(e, "reason", e))

    def comando_pomodoro(self, cmd):
        """POST /api/cmd com formulario c=<cmd>. Retorna (dict|None, None|Recusa)."""
        if cmd not in COMANDOS_VALIDOS:
            return None, Recusa("comando invalido: %s" % cmd, False, 400)
        if self.em_espera_painel():
            return None, Recusa("aguardando backoff do painel", False, 0)
        corpo = urllib.parse.urlencode({"c": cmd}).encode("ascii")
        req = urllib.request.Request("http://%s/api/cmd" % self.host, data=corpo, method="POST")
        req.add_header("Content-Type", "application/x-www-form-urlencoded")
        req.add_header("X-SmallTV", "1")
        if self.senha:
            req.add_header("Authorization", _basic_auth(self.senha))
        try:
            with _ABRIR.open(req, timeout=self.timeout) as r:
                dados = json.loads(r.read(4096).decode("utf-8", "replace"))
            return dados, None
        except urllib.error.HTTPError as e:
            rec = _tratar_http(e, self.senha, "painel")
            if rec.definitiva:
                self._proxima_painel = self.agora() + ESPERA_RECUSA
            return None, rec
        except (urllib.error.URLError, OSError, ValueError) as e:
            return None, Recusa("falha no comando (%s)" % getattr(e, "reason", e))
