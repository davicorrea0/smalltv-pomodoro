"""agenda: o próximo compromisso de hoje no relógio (miniapp Agenda).

Lê o seu calendário pelo endereço secreto iCal (Google Agenda, Outlook ou iCloud) neste PC e manda ao relógio só 2
campos: ag_h (o horário ou os minutos que faltam) e ag_t (o título). Só biblioteca padrão.

  python miniapps/agenda/agenda.py configurar
  python miniapps/agenda/agenda.py ver
  python miniapps/agenda/agenda.py enviar --relogio 192.168.0.50
"""
import argparse
import getpass
import ipaddress
import json
import os
import re
import sys
import tempfile
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ical  # noqa: E402  (vizinho deste arquivo; com python -I a pasta não entra sozinha no caminho)

CAMPO_HORA = "ag_h"
CAMPO_TITULO = "ag_t"
SEM_LEITURA, LIVRE, DIA, AGORA = "--", "LIVRE", "DIA", "AGORA"
AVISO_MIN = 15         # min: a partir daqui a tela conta os minutos que faltam
INTERVALO = 600        # s: consulta do calendário
IDADE_MAX = 7200       # s: calendário mais velho que isso não vai mais à tela (vira "--")
TTL_PADRAO = 900       # s: se o PC parar de enviar, o relógio mostra SEM DADOS depois disso
ESPERA_ERRO = 300      # s: nova consulta depois de uma falha
ESPERA_DEFINITIVA = 3600  # s: endereço recusado ou inexistente
ESPERA_RECUSA = 600    # s: depois de o relógio recusar a chave
PASSO = 20             # s: a tela muda na virada do minuto
MAX_TITULO = 18        # caracteres que cabem numa linha (pixel 2 = 12 px por letra)
MAX_VALOR = 24         # bytes por valor no relógio
MAX_CALENDARIO = 32 * 1024 * 1024
TIMEOUT_API = 30
AGENTE = "smalltv-pomodoro-agenda"
GENERICO = "Compromisso"


class Erro(Exception):
    """Falha esperada, com texto curto (nunca o endereço do calendário) e quanto esperar."""

    def __init__(self, texto, espera=ESPERA_ERRO):
        super().__init__(texto)
        self.espera = espera


# ---------- configuração local ----------

def pasta_estado():
    """Onde ficam calendario.json (com o endereço secreto) e ultimo.txt. Fora do repositório."""
    if os.environ.get("AGENDA_DIR"):
        return os.environ["AGENDA_DIR"]
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_STATE_HOME") or os.path.expanduser("~/.local/state")
    return os.path.join(base, "smalltv-agenda")


def caminho_config(pasta=None):
    return os.path.join(pasta or pasta_estado(), "calendario.json")


def gravar_atomico(caminho, texto):
    """Temporário na mesma pasta e os.replace: uma queda no meio deixa o arquivo antigo intacto."""
    pasta = os.path.dirname(caminho)
    os.makedirs(pasta, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".agenda-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(texto)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, caminho)
        tmp = None
    finally:
        if tmp:
            try:
                os.unlink(tmp)
            except OSError:
                pass


def validar_url(texto):
    """O endereço é um segredo: as mensagens nunca o repetem."""
    t = (texto or "").strip()
    if t.lower().startswith("webcal://"):
        t = "https://" + t[9:]
    try:
        u = urllib.parse.urlsplit(t)
        valido = u.scheme == "https" and u.hostname and not u.username and not u.password and u.port in (None, 443)
    except ValueError:
        valido = False
    if not valido or re.search(r"[\s\x00-\x1f\x7f]", t) or not t.isascii():
        raise ValueError("endereço inválido: cole o endereço secreto iCal inteiro, começando com https:// ou webcal://")
    return t


def validar_config(conf):
    if not isinstance(conf, dict):
        raise ValueError("calendario.json inválido: esperado um objeto")
    return {"url": validar_url(conf.get("url") if isinstance(conf.get("url"), str) else ""),
            "titulo": conf.get("titulo") is not False}


def ler_config(pasta=None):
    caminho = caminho_config(pasta)
    try:
        with open(caminho, encoding="utf-8") as f:
            conf = json.load(f)
    except FileNotFoundError:
        raise ValueError("sem calendário: rode primeiro  agenda.py configurar") from None
    except (OSError, ValueError):
        raise ValueError("não consegui ler %s (JSON inválido?)" % caminho) from None
    return validar_config(conf)


# ---------- calendário ----------

class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """Nenhum redirecionamento é seguido: o urllib levaria a chave do relógio ao novo endereço."""

    def redirect_request(self, *args, **kwargs):
        return None


_ABRIR_API = urllib.request.build_opener(_SemRedirecionar())
_ABRIR_RELOGIO = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


def baixar(url, abrir=None):
    abrir = abrir or _ABRIR_API.open
    req = urllib.request.Request(url, headers={"Accept": "text/calendar", "User-Agent": AGENTE})
    try:
        with abrir(req, timeout=TIMEOUT_API) as r:
            corpo = r.read(MAX_CALENDARIO + 1)
    except urllib.error.HTTPError as e:
        e.close()
        if 300 <= e.code < 400:
            raise Erro("o endereço do calendário redireciona para outro: copie o endereço final", ESPERA_DEFINITIVA) from None
        if e.code in (401, 403, 404, 410):
            raise Erro("calendário recusado (%d): o endereço secreto mudou? Rode agenda.py configurar" % e.code, ESPERA_DEFINITIVA) from None
        raise Erro("o calendário respondeu %d" % e.code) from None
    except (urllib.error.URLError, OSError) as e:
        raise Erro("calendário sem resposta (%s)" % type(getattr(e, "reason", e)).__name__) from None
    if len(corpo) > MAX_CALENDARIO:
        raise Erro("calendário grande demais (mais de 32 MB)", ESPERA_DEFINITIVA)
    texto = corpo.decode("utf-8-sig", "replace")
    if "BEGIN:VCALENDAR" not in texto[:2000].upper():
        raise Erro("o endereço não devolveu um calendário iCal", ESPERA_DEFINITIVA)
    return texto


def titulo_curto(texto, mostrar=True, privado=False):
    """Uma linha com o que a fonte do relógio sabe desenhar (letras latinas e russas), até 18 letras e 24 bytes."""
    if not mostrar or privado:
        return GENERICO
    t = unicodedata.normalize("NFKC", texto)
    t = "".join(c if 0x20 <= ord(c) < 0x7F or 0xC0 <= ord(c) <= 0xFF or 0x410 <= ord(c) <= 0x44F or c in "Ёё" else " " for c in t)
    t = " ".join(t.split())
    if len(t) > MAX_TITULO:
        t = t[:MAX_TITULO - 1].rstrip() + "."
    while len(t.encode("utf-8")) > MAX_VALOR:
        t = t[:-2].rstrip() + "."
    return t if any(c.isalnum() for c in t) else GENERICO


def fim_do_dia(agora):
    amanha = datetime.fromtimestamp(agora).date() + timedelta(days=1)
    return datetime(amanha.year, amanha.month, amanha.day).astimezone(timezone.utc)


def escolher(texto, agora, mostrar_titulo=True):
    """O que mostrar agora: ({ag_h, ag_t}, quantos eventos não deu para ler)."""
    t = datetime.fromtimestamp(agora, timezone.utc)
    achados, falhas = ical.eventos(texto, t, fim_do_dia(agora))
    hora_ = [e for e in achados if not e.dia_inteiro]
    proximo = next((e for e in hora_ if e.inicio > t), None)
    # do que está acontecendo, o que começou por último: um bloco de dia todo não esconde a reunião
    agora_ = max((e for e in hora_ if e.inicio <= t < e.fim), key=lambda e: e.inicio, default=None)
    faltam = -int(-(proximo.inicio - t).total_seconds() // 60) if proximo else None  # para cima: nunca 0 antes da hora
    if proximo and faltam <= AVISO_MIN:
        quando, e = str(faltam), proximo
    elif agora_:
        quando, e = AGORA, agora_
    elif proximo:
        quando, e = proximo.inicio.astimezone().strftime("%H:%M"), proximo
    else:
        dia = next((e for e in achados if e.dia_inteiro), None)
        if not dia:
            return {CAMPO_HORA: LIVRE, CAMPO_TITULO: ""}, falhas
        quando, e = DIA, dia
    return {CAMPO_HORA: quando, CAMPO_TITULO: titulo_curto(e.titulo, mostrar_titulo, e.privado)}, falhas


class Leitor:
    """Guarda o último calendário na memória e consulta de novo quando chega a vez."""

    def __init__(self, conf, abrir=None):
        self.conf, self.abrir = conf, abrir
        self.texto, self.quando, self.proxima, self.erro, self.falhas = None, 0, 0, None, 0

    def atualizar(self, agora):
        """Devolve as mensagens novas (sem endereço nem título)."""
        if agora < self.proxima:
            return []
        try:
            self.texto, self.quando, self.erro = baixar(self.conf["url"], self.abrir), agora, None
            self.proxima = agora + INTERVALO
            return []
        except Erro as e:
            novo, self.erro, self.proxima = str(e) != self.erro, str(e), agora + e.espera
            return [str(e)] if novo else []

    def valores(self, agora):
        if self.texto is None or agora - self.quando > IDADE_MAX:
            return {CAMPO_HORA: SEM_LEITURA, CAMPO_TITULO: ""}
        try:
            v, self.falhas = escolher(self.texto, agora, self.conf["titulo"])
            return v
        except ValueError:
            return {CAMPO_HORA: SEM_LEITURA, CAMPO_TITULO: ""}


def montar(v, ttl=TTL_PADRAO):
    return json.dumps({"ttl": ttl, "values": v}, ensure_ascii=False, separators=(",", ":"))


# ---------- envio ao relógio ----------

def destino_seguro(texto):
    """Só IPv4 da rede local ou nome .local: a chave de escrita nunca vai à internet."""
    t = (texto or "").strip()
    if t.lower().endswith(".local") and all(c.isalnum() or c in "-." for c in t) and len(t) <= 63:
        return t
    try:
        ip = ipaddress.IPv4Address(t)
    except ValueError:
        raise ValueError("use o IP do relógio (192.168.x.x) ou o nome .local dele") from None
    if not (ip.is_private or ip.is_loopback or ip.is_link_local):
        raise ValueError("o relógio tem de estar na rede local (IP privado)")
    return t


def chave_do_ambiente():
    chave = os.environ.get("SMALLTV_CHAVE") or ""
    if not re.fullmatch(r"[0-9a-fA-F]{32}", chave):
        raise ValueError("defina SMALLTV_CHAVE com a chave de escrita do relógio (32 caracteres hex, criada no painel em "
                         "Ajustes -> Home Assistant); a senha do painel não serve")
    return chave


class Recusa(str):
    def __new__(cls, texto, definitiva=False):
        obj = super().__new__(cls, texto)
        obj.definitiva = definitiva
        return obj


def enviar(host, corpo, chave, timeout=5, abrir=None):
    """POST /api/apps/data. Devolve None se o relógio aceitou, ou um texto curto com o motivo."""
    abrir = abrir or _ABRIR_RELOGIO.open
    req = urllib.request.Request("http://%s/api/apps/data" % host, data=corpo.encode("utf-8"), method="POST")
    req.add_header("Content-Type", "application/json")
    req.add_header("X-SmallTV", "1")
    req.add_header("Authorization", "Bearer " + chave)
    try:
        with abrir(req, timeout=timeout) as r:
            r.read(256)
        return None
    except urllib.error.HTTPError as e:
        if 300 <= e.code < 400:
            texto = "o relógio respondeu com redirecionamento (%d): recusado, nada foi seguido" % e.code
        elif e.code == 401:
            texto = "chave recusada (401): confira SMALLTV_CHAVE com a do painel (Ajustes -> Home Assistant)"
        elif e.code == 403:
            texto = "recusado (403): crie a chave no painel (Ajustes -> Home Assistant) e use o IP do relógio, não um nome"
        elif e.code == 429:
            texto = "o relógio pediu espera (429): tentativas demais com chave errada"
        elif e.code == 404:
            texto = "o relógio não tem /api/apps/data: atualize o firmware"
        else:
            detalhe = e.read(80).decode("utf-8", "replace").strip().replace(chave, "[oculto]")
            texto = "recusado (%d): %s" % (e.code, detalhe)
            if "cheio" in detalhe:
                texto += (" (o relógio guarda 30 campos, divididos entre todos os miniapps; este usa 2: pare de enviar "
                          "algum outro e espere os dados dele vencerem)")
        e.close()
        return Recusa(texto, e.code in (401, 403, 404, 429) or 300 <= e.code < 400)
    except (urllib.error.URLError, OSError) as e:
        return Recusa("sem resposta do relógio (%s)" % type(getattr(e, "reason", e)).__name__)


def gravar_ultimo(resultado, quando, pasta=None):
    """Só o horário e o resultado, sem chave, endereço nem título."""
    try:
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(quando)), resultado)
        gravar_atomico(os.path.join(pasta or pasta_estado(), "ultimo.txt"), linha)
    except Exception:
        pass


def _hora(t):
    return time.strftime("%H:%M:%S", time.localtime(t))


# ---------- comandos ----------

def cmd_configurar(args, perguntar=getpass.getpass, pasta=None):
    print("Cole o endereço secreto iCal do seu calendário (não aparece na tela):", flush=True)
    conf = {"url": validar_url(perguntar("endereço: ")), "titulo": not args.sem_titulo}
    gravar_atomico(caminho_config(pasta), json.dumps(conf, indent=2) + "\n")
    print("gravado em %s (fica só neste PC)" % caminho_config(pasta))
    return 0


def _aviso_falhas(n):
    return "%d evento(s) com uma regra que este leitor não entende ficaram de fora" % n


def cmd_ver(args, agora=time.time, abrir=None, pasta=None):
    leitor, t = Leitor(ler_config(pasta), abrir), int(agora())
    for m in leitor.atualizar(t):
        print(m)
    v = leitor.valores(t)
    if leitor.falhas:
        print(_aviso_falhas(leitor.falhas))
    print(montar(v, args.ttl))
    return 1 if v[CAMPO_HORA] == SEM_LEITURA else 0


def cmd_enviar(args, agora=time.time, dormir=time.sleep, abrir=None, abrir_relogio=None, pasta=None):
    host = destino_seguro(args.relogio or os.environ.get("SMALLTV_IP"))
    chave, leitor = chave_do_ambiente(), Leitor(ler_config(pasta), abrir)
    ultimo, ultimo_envio, proxima, falhas = None, 0, 0, 0
    while True:
        t = int(agora())
        for m in leitor.atualizar(t):
            print(_hora(t), m, flush=True)
        v = leitor.valores(t)
        if leitor.falhas != falhas:
            falhas = leitor.falhas
            if falhas:
                print(_hora(t), _aviso_falhas(falhas), flush=True)
        if t >= proxima and (v != ultimo or t - ultimo_envio >= args.ttl // 3):
            erro = enviar(host, montar(v, args.ttl), chave, abrir=abrir_relogio)
            if erro:
                if erro.definitiva:
                    proxima = t + ESPERA_RECUSA
                print(_hora(t), "erro:", erro + ("; nova tentativa em 10 min" if erro.definitiva and not args.uma_vez else ""), flush=True)
                gravar_ultimo("erro: " + erro, t, pasta)
            else:
                ultimo, ultimo_envio = v, t
                gravar_ultimo("enviado (%s)" % ("sem leitura" if v[CAMPO_HORA] == SEM_LEITURA else "ok"), t, pasta)
                if args.uma_vez:
                    print(_hora(t), "enviado", flush=True)
        if args.uma_vez:
            return 0 if ultimo is not None and ultimo[CAMPO_HORA] != SEM_LEITURA else 1
        dormir(PASSO)


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("configurar", help="grava o endereço secreto do calendário neste PC (pedido sem eco)")
    c.add_argument("--sem-titulo", action="store_true", help="o relógio mostra só \"Compromisso\", nunca o título")
    c.set_defaults(f=cmd_configurar)
    v = sub.add_parser("ver", help="lê o calendário agora e mostra o que seria enviado; nada vai ao relógio")
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="lê o calendário e envia ao relógio")
    e.add_argument("--relogio", help="IP do relógio (ou variável SMALLTV_IP)")
    e.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
    e.set_defaults(f=cmd_enviar)
    for s in (v, e):
        s.add_argument("--ttl", type=int, default=TTL_PADRAO, help="segundos de validade no relógio (300 a 86400)")
    args = p.parse_args(argv)
    if not 300 <= getattr(args, "ttl", TTL_PADRAO) <= 86400:
        p.error("--ttl vai de 300 a 86400")
    try:
        return args.f(args)
    except (ValueError, Erro) as err:
        print("erro:", err, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(principal())
