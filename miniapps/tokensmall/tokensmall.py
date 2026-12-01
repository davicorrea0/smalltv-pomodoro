#!/usr/bin/env python3
"""tokensmall: leva o uso dos assistentes de IA (limites de 5 h e semanal) ao SmallTV Pomodoro.

Roda no PC, só com a biblioteca padrão do Python. Lê números que as próprias ferramentas já deixam no disco:

  - Claude Code: o JSON que ele entrega ao comando `statusLine` (campo `rate_limits`);
  - Codex: as linhas `rate_limits` dos arquivos de sessão em ~/.codex/sessions.

e empurra só o resultado (percentual e tempo até reiniciar) para o relógio, em POST /api/apps/data, em 6 campos de texto:
tk_c5 e tk_x5 (só o percentual da janela de 5 h, "42"), tk_c5r e tk_x5r (tempo até reiniciar dela, "2h13") e tk_c7 e
tk_x7 (janela de 7 dias, "71% 3d"). O percentual de 5 h vai separado porque a fonte grande da tela só desenha dígitos.
Janela de 5 h sem leitura vai como texto vazio nos dois campos (a tela mostra "SEM DADOS"); a de 7 dias, como "--".

Regra da K13: credencial não sai da máquina. Este programa NÃO abre arquivos de login (auth.json,
.credentials.json), NÃO chama API de assinatura e NÃO grava nem envia token, cookie, caminho de projeto ou texto de
conversa. O relógio recebe 6 textos curtos como "42", "2h13" e "71% 3d". A única coisa secreta que passa por aqui é a chave de
escrita do relógio (criada por você no painel, Ajustes -> Home Assistant): vem da variável de ambiente SMALLTV_CHAVE,
vai só ao relógio da rede local (Authorization: Bearer) e nunca é impressa nem gravada. A senha do painel não é usada.

Uso:
  tokensmall.py statusline            (comando do statusLine do Claude Code; grava os limites e imprime uma linha)
  tokensmall.py ver                   (mostra o que seria enviado, sem rede)
  tokensmall.py enviar --relogio IP   (laço: lê e empurra para o relógio; --uma-vez envia uma vez e sai)

Inspirado no TokenTV (https://github.com/click6067-ship-it/token-tv, MIT, click6067-ship-it): a ideia de mostrar os
limites num relógio de mesa é deles. Nenhum código foi copiado.
"""
import argparse
import datetime
import glob
import ipaddress
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request

# janela do limite (em minutos, como o Codex a descreve) -> sufixo do campo; ferramenta -> prefixo do campo
JANELAS = {300: "5", 10080: "7"}
PREFIXO = {"claude": "c", "codex": "x"}
SEM_RESET = -1
CAMPO = "tk_"       # prefixo dos campos no relógio (o armazém é dividido com outros miniapps)
MAX_CAMPOS = 6      # campos deste miniapp (o armazém do relógio tem 18, somados todos os remetentes: casa 12 + este 6)
MAX_VALOR = 15      # bytes por valor (APPDATA_VALUE)
MAX_NOME = 8        # caracteres do nome do campo (APPDATA_NAME)
MAX_TELA = 9        # caracteres do valor de 7 dias que a tela comporta ("100% 5h59") sem tocar no rótulo
MAX_PCT5 = 3        # caracteres de tk_?5: o inteiro de 0 a 100 ("100")
MAX_RESTO5 = 5      # caracteres de tk_?5r: o tempo até reiniciar ("2h13", "38m")
TTL_PADRAO = 900    # s: o relógio mostra "--" se o PC parar de enviar por tanto tempo
ARQUIVOS_CODEX = 30  # sessões mais recentes olhadas atrás da última leitura de limites (tolera subagentes sem rate_limits)
CAUDA_CODEX = 256 * 1024
IDADE_MAX = {"5": 3600, "7": 43200}
IDADE_MAX_DESKTOP = IDADE_MAX  # sem horário de reinício, uma leitura de 5 h com mais de 1 hora pode ser de uma janela já zerada
ESPERA_RECUSA = 600
_AGY_USAGE_CACHE = {"t": -1, "dados": {}}
# Fontes ativas: rodar o CLI oficial (codex app-server, agy -p /usage), que por sua vez consulta a conta. Desligadas por
# padrão; ligam com --consultar-cli ou TOKENSMALL_CONSULTAR_CLI=1. Sem elas, só leituras passivas (statusLine, sessões,
# plan-usage-history.json).
CONSULTAR_CLI = os.environ.get("TOKENSMALL_CONSULTAR_CLI") == "1"
INTERVALO_CLI = 300  # s: no máximo uma consulta a cada 5 min por CLI


def pasta_estado():
    """Onde o statusLine deixa os limites do Claude (só percentuais e horários)."""
    if os.environ.get("TOKENSMALL_DIR"):
        return os.environ["TOKENSMALL_DIR"]
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_STATE_HOME") or os.path.expanduser("~/.local/state")
    return os.path.join(base, "tokensmall")


def pasta_codex():
    return os.environ.get("CODEX_HOME") or os.path.expanduser("~/.codex")


def numero(v):
    """Percentual válido (finito, 0 a 1000) ou None. Nunca transforma "sem dado" em 0."""
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or v < 0 or v > 1000:
        return None
    return float(v)


def instante(v):
    """Epoch em segundos (inteiro positivo razoável) ou None."""
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or v < 1_000_000_000 or v > 4_000_000_000:
        return None
    return int(v)


def _iso_para_epoch(texto):
    if not isinstance(texto, str) or not texto.strip():
        return None
    s = texto.strip()
    if s.endswith("Z"):
        s = s[:-1] + "+00:00"
    try:
        dt = datetime.datetime.fromisoformat(s)
    except ValueError:
        return None
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=datetime.timezone.utc)
    return instante(dt.timestamp())


# ---------- Claude Code (statusLine) e Claude Desktop ----------

def limites_do_statusline(texto):
    """Do JSON do statusLine, só rate_limits.five_hour e seven_day: {"5": {"pct","reset"}, "7": {...}}.
    Nada mais do JSON (cwd, session_id, transcript_path, custo) é lido para fora desta função."""
    dados = json.loads(texto)
    rl = dados.get("rate_limits") if isinstance(dados, dict) else None
    saida = {}
    for chave, janela in (("five_hour", "5"), ("seven_day", "7")):
        j = rl.get(chave) if isinstance(rl, dict) else None
        if isinstance(j, dict):
            pct, reset = numero(j.get("used_percentage")), instante(j.get("resets_at"))
            if pct is not None and reset:
                saida[janela] = {"pct": pct, "reset": reset}
    return saida


def gravar_claude(limites, agora, pasta=None):
    """Grava o estado do Claude de forma atômica. Só números."""
    pasta = pasta or pasta_estado()
    os.makedirs(pasta, exist_ok=True)
    corpo = json.dumps({"t": agora, "limites": limites}, separators=(",", ":"))
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".claude-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(corpo)
        os.replace(tmp, os.path.join(pasta, "claude.json"))
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def _idade_aceita(janela, momento, agora, limites_idade=IDADE_MAX):
    return (isinstance(momento, (int, float)) and not isinstance(momento, bool) and math.isfinite(momento)
            and -300 <= agora - momento <= limites_idade[janela])


def _arquivos_claude_desktop(base=None):
    padroes = []
    if base is not None:
        padroes.extend((
            os.path.join(base, "plan-usage-history.json"),
            os.path.join(base, "*", "plan-usage-history.json"),
        ))
    elif os.name == "nt":
        la = os.environ.get("LOCALAPPDATA") or ""
        ap = os.environ.get("APPDATA") or ""
        if la:
            padroes.append(os.path.join(la, "Claude-Data", "*", "plan-usage-history.json"))
        if ap:
            padroes.append(os.path.join(ap, "Claude", "plan-usage-history.json"))
    elif sys.platform == "darwin":
        padroes.append(os.path.expanduser("~/Library/Application Support/Claude/plan-usage-history.json"))
    else:
        cfg = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
        padroes.append(os.path.join(cfg, "Claude", "plan-usage-history.json"))
    achados = []
    for p in padroes:
        for arq in glob.glob(p):
            try:
                achados.append((os.path.getmtime(arq), arq))
            except OSError:
                pass
    achados.sort(reverse=True)
    return [arq for _, arq in achados]


def ler_claude_desktop(base=None, agora=None):
    """Lê apenas percentuais (fh/sd) e timestamp de plan-usage-history.json do Claude Desktop (sem org/credenciais)."""
    for caminho in _arquivos_claude_desktop(base):
        try:
            with open(caminho, encoding="utf-8") as f:
                dados = json.load(f)
        except (OSError, ValueError):
            continue
        amostras = dados.get("samples") if isinstance(dados, dict) else None
        if not isinstance(amostras, list):
            continue
        melhor_t, melhor_fh, melhor_sd = None, None, None
        for item in amostras:
            if not isinstance(item, dict):
                continue
            t_raw = item.get("t")
            if isinstance(t_raw, bool) or not isinstance(t_raw, (int, float)) or not math.isfinite(t_raw):
                continue
            momento = instante(int(t_raw // 1000))
            u = item.get("u")
            if not momento or not isinstance(u, dict):
                continue
            fh, sd = numero(u.get("fh")), numero(u.get("sd"))
            if fh is None and sd is None:
                continue
            if melhor_t is None or momento >= melhor_t:
                melhor_t, melhor_fh, melhor_sd = momento, fh, sd
        if melhor_t is None:
            continue
        saida = {}
        if melhor_fh is not None and (agora is None or _idade_aceita("5", melhor_t, agora, IDADE_MAX_DESKTOP)):
            saida["5"] = (melhor_fh, SEM_RESET)
        if melhor_sd is not None and (agora is None or _idade_aceita("7", melhor_t, agora, IDADE_MAX_DESKTOP)):
            saida["7"] = (melhor_sd, SEM_RESET)
        if saida:
            return saida
    return {}


def ler_claude(pasta=None, agora=None):
    achado = {}
    try:
        with open(os.path.join(pasta or pasta_estado(), "claude.json"), encoding="utf-8") as f:
            dados = json.load(f)
        limites = dados.get("limites", {})
        momento = instante(dados.get("t"))
        achado = {j: (numero(v.get("pct")), instante(v.get("reset"))) for j, v in limites.items()
                  if j in ("5", "7") and isinstance(v, dict)
                  and (agora is None or _idade_aceita(j, momento, agora))}
    except (OSError, ValueError, AttributeError):
        achado = {}
    if pasta is None and not os.environ.get("TOKENSMALL_DIR") and ("5" not in achado or "7" not in achado):
        desk = ler_claude_desktop(agora=agora)
        for j in ("5", "7"):
            if j not in achado and j in desk:
                achado[j] = desk[j]
    return achado


# ---------- Antigravity: statusLine + agy -p /usage ----------

def limites_do_statusline_antigravity(texto, agora=None):
    """Extrai janela de 5 h de statusLine do Antigravity CLI (só percentual e reset)."""
    dados = json.loads(texto)
    if not isinstance(dados, dict):
        return {}
    quota = dados.get("quota")
    if not isinstance(quota, dict):
        return {}
    agora_s = int(time.time()) if agora is None else agora
    candidatos_5h = []
    candidatos_geral = []
    for nome, q in quota.items():
        if not isinstance(q, dict) or q.get("disabled"):
            continue
        frac = numero(q.get("remaining_fraction"))
        if frac is None or frac > 1.0:
            continue
        used = max(0.0, min(100.0, (1.0 - frac) * 100.0))
        reset = _iso_para_epoch(q.get("reset_time"))
        if not reset:
            ris = q.get("reset_in_seconds")
            if isinstance(ris, (int, float)) and not isinstance(ris, bool) and ris > 0:
                reset = instante(agora_s + int(ris))
        if not reset:
            continue
        chave = str(nome).lower()
        ris = q.get("reset_in_seconds")
        eh_5h = ("five" in chave or "5h" in chave or "5_hour" in chave
                 or (isinstance(ris, (int, float)) and not isinstance(ris, bool) and 0 < ris <= 21600 and "week" not in chave and "7d" not in chave))
        if eh_5h:
            candidatos_5h.append((used, reset))
        else:
            candidatos_geral.append((used, reset))
    alvo = candidatos_5h or candidatos_geral
    if not alvo:
        return {}
    used, reset = max(alvo, key=lambda x: x[0])
    return {"5": {"pct": round(used, 2), "reset": reset}}


def gravar_antigravity(limites, agora, pasta=None):
    """Grava o estado do Antigravity de forma atômica. Só números."""
    pasta = pasta or pasta_estado()
    os.makedirs(pasta, exist_ok=True)
    corpo = json.dumps({"t": agora, "limites": limites}, separators=(",", ":"))
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".antigravity-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(corpo)
        os.replace(tmp, os.path.join(pasta, "antigravity.json"))
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def _limites_do_agy_usage(texto):
    """Lê a saída tabular oficial de `agy -p /usage` e extrai a cota de 5 h."""
    ativos = []
    sem_reset = []
    for linha in (texto or "").splitlines():
        partes = [p.strip() for p in linha.split("\t")]
        if len(partes) < 3:
            continue
        rotulo = partes[1].lower()
        if "five hour" not in rotulo and "five-hour" not in rotulo and "5h" not in rotulo:
            continue
        m = re.search(r"(\d+(?:\.\d+)?)\s*%", partes[2])
        if not m:
            continue
        val = numero(float(m.group(1)))
        if val is None:
            continue
        used = max(0.0, min(100.0, 100.0 - val)) if "remaining" in rotulo else max(0.0, min(100.0, val))
        reset = _iso_para_epoch(partes[3]) if len(partes) > 3 else None
        if reset:
            ativos.append((used, reset))
        else:
            sem_reset.append(used)
    if ativos:
        ativos.sort(key=lambda x: (x[0], -x[1]), reverse=True)
        return {"5": ativos[0]}
    if sem_reset:
        return {"5": (max(sem_reset), SEM_RESET)}
    return {}


def _ler_agy_usage(timeout=12):
    exe = shutil.which("agy") or (shutil.which("agy.exe") if os.name == "nt" else None)
    if not exe:
        return {}
    kw = {
        "stdin": subprocess.DEVNULL,
        "stdout": subprocess.PIPE,
        "stderr": subprocess.DEVNULL,
        "text": True,
        "encoding": "utf-8",
        "errors": "replace",
        "timeout": timeout,
    }
    no_win = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    if os.name == "nt" and no_win:
        kw["creationflags"] = no_win
    try:
        res = subprocess.run([exe, "-p", "/usage"], **kw)
    except (OSError, subprocess.SubprocessError):
        return {}
    return _limites_do_agy_usage(res.stdout)


def _ler_agy_usage_cached(agora=None, ttl=INTERVALO_CLI):
    now = int(time.time()) if agora is None else agora
    if _AGY_USAGE_CACHE["t"] >= 0 and 0 <= now - _AGY_USAGE_CACHE["t"] < ttl:
        return dict(_AGY_USAGE_CACHE["dados"])
    dados = _ler_agy_usage()
    _AGY_USAGE_CACHE["t"] = now
    _AGY_USAGE_CACHE["dados"] = dict(dados)
    return dict(dados)


def ler_antigravity(pasta=None, agora=None):
    achado = {}
    try:
        with open(os.path.join(pasta or pasta_estado(), "antigravity.json"), encoding="utf-8") as f:
            dados = json.load(f)
        limites = dados.get("limites", {})
        momento = instante(dados.get("t"))
        achado = {j: (numero(v.get("pct")), instante(v.get("reset"))) for j, v in limites.items()
                  if j == "5" and isinstance(v, dict)
                  and (agora is None or _idade_aceita(j, momento, agora))}
    except (OSError, ValueError, AttributeError):
        achado = {}
    if CONSULTAR_CLI and pasta is None and not os.environ.get("TOKENSMALL_DIR") and "5" not in achado:
        return _ler_agy_usage_cached(agora)
    return achado


# ---------- Codex: arquivos de sessão ----------

def _ordenados(pasta):
    try:
        return sorted(os.listdir(pasta), reverse=True)
    except OSError:
        return []


def sessoes_recentes(raiz, quantas=ARQUIVOS_CODEX):
    """Os arquivos rollout-*.jsonl mais novos de sessions/AAAA/MM/DD, do mais novo para o mais velho."""
    achados = []
    for ano in _ordenados(raiz):
        for mes in _ordenados(os.path.join(raiz, ano)):
            for dia in _ordenados(os.path.join(raiz, ano, mes)):
                d = os.path.join(raiz, ano, mes, dia)
                for nome in _ordenados(d):
                    if nome.startswith("rollout-") and nome.endswith(".jsonl"):
                        achados.append(os.path.join(d, nome))
                        if len(achados) >= quantas:
                            return achados
    return achados


_CODEX_APP_CACHE = {"t": -1, "dados": {}}


def _limites_de_objeto(rl):
    """Do objeto rate_limits/rateLimits, só janelas 5 h / 7 d (percentual e resets_at/resetsAt)."""
    if not isinstance(rl, dict):
        return None
    saida = {}
    for chave in ("primary", "secondary"):
        j = rl.get(chave)
        if not isinstance(j, dict):
            continue
        minutos = j.get("window_minutes") if j.get("window_minutes") is not None else j.get("windowDurationMins")
        janela = JANELAS.get(minutos) if isinstance(minutos, int) and not isinstance(minutos, bool) else None
        raw_pct = j.get("used_percent") if j.get("used_percent") is not None else j.get("usedPercent")
        raw_reset = j.get("resets_at") if j.get("resets_at") is not None else j.get("resetsAt")
        pct, reset = numero(raw_pct), instante(raw_reset)
        if janela and pct is not None and reset:
            saida[janela] = (pct, reset)
    return saida or None


def _limites_da_linha(linha):
    """Do JSON de uma linha de sessão, só payload.rate_limits (primary/secondary): {"5": (pct, reset), ...}."""
    try:
        obj = json.loads(linha)
    except ValueError:
        return None
    payload = obj.get("payload") if isinstance(obj, dict) else None
    rl = payload.get("rate_limits") if isinstance(payload, dict) else None
    return _limites_de_objeto(rl)


def _ler_codex_app_server(timeout=6):
    """Lê limites via JSON-RPC local oficial (`codex app-server --stdio`, account/rateLimits/read)."""
    exe = shutil.which("codex") or (shutil.which("codex.CMD") if os.name == "nt" else None)
    if not exe:
        return {}
    kw = {
        "stdin": subprocess.PIPE,
        "stdout": subprocess.PIPE,
        "stderr": subprocess.DEVNULL,
        "text": True,
        "encoding": "utf-8",
        "errors": "replace",
    }
    no_win = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    if os.name == "nt" and no_win:
        kw["creationflags"] = no_win
    try:
        p = subprocess.Popen([exe, "app-server", "--stdio"], **kw)
    except OSError:
        return {}
    timer = threading.Timer(timeout, p.terminate)
    timer.daemon = True
    timer.start()
    try:
        reqs = (
            json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"clientInfo": {"name": "tokensmall", "version": "1.0"}}}) + "\n"
            + json.dumps({"jsonrpc": "2.0", "method": "initialized"}) + "\n"
            + json.dumps({"jsonrpc": "2.0", "id": 2, "method": "account/rateLimits/read", "params": {}}) + "\n"
        )
        p.stdin.write(reqs)
        p.stdin.flush()
        while True:
            linha = p.stdout.readline()
            if not linha:
                break
            try:
                obj = json.loads(linha)
            except ValueError:
                continue
            if isinstance(obj, dict) and obj.get("id") == 2:
                res = obj.get("result") if isinstance(obj.get("result"), dict) else None
                rl = res.get("rateLimits") if res else None
                return _limites_de_objeto(rl) or {}
    except Exception:
        return {}
    finally:
        timer.cancel()
        try:
            p.terminate()
            p.wait(timeout=2)
        except Exception:
            try:
                p.kill()
            except Exception:
                pass
    return {}


def _ler_codex_app_server_cached(agora=None, ttl=INTERVALO_CLI):
    now = int(time.time()) if agora is None else agora
    if _CODEX_APP_CACHE["t"] >= 0 and 0 <= now - _CODEX_APP_CACHE["t"] < ttl:
        return dict(_CODEX_APP_CACHE["dados"])
    dados = _ler_codex_app_server()
    _CODEX_APP_CACHE["t"] = now
    _CODEX_APP_CACHE["dados"] = dict(dados)
    return dict(dados)


def ler_codex(home=None, agora=None):
    """Última leitura de limites do Codex (sessions/ e, sem home/CODEX_HOME explícito, app-server local)."""
    raiz = os.path.join(home or pasta_codex(), "sessions")
    achado = {}
    for caminho in sessoes_recentes(raiz):
        try:
            with open(caminho, "rb") as f:
                momento = os.fstat(f.fileno()).st_mtime
                f.seek(0, os.SEEK_END)
                tam = f.tell()
                f.seek(max(0, tam - CAUDA_CODEX))
                cauda = f.read().decode("utf-8", "replace")
        except OSError:
            continue
        lido = None
        for linha in reversed(cauda.splitlines()):
            if '"rate_limits"' not in linha:
                continue
            lido = _limites_da_linha(linha)
            if lido:
                achado = lido if agora is None else {j: valor for j, valor in lido.items() if _idade_aceita(j, momento, agora)}
                break
        if lido:
            break
    if CONSULTAR_CLI and home is None and not os.environ.get("CODEX_HOME") and ("5" not in achado or "7" not in achado):
        app = _ler_codex_app_server_cached(agora)
        for j in ("5", "7"):
            if j not in achado and j in app:
                achado[j] = app[j]
    return achado


# ---------- o que vai para o relógio ----------

def resto(segundos):
    """Tempo até reiniciar, curto para caber no cartão do relógio: 45m, 2h13, 23h, 5d."""
    m = max(0, (int(segundos) + 59) // 60)
    if m < 60:
        return "%dm" % m
    if m < 6 * 60:
        return "%dh%02d" % (m // 60, m % 60)
    if m < 48 * 60:
        return "%dh" % (m // 60)
    return "%dd" % (m // (24 * 60))


def valores(leituras, agora):
    """{"tk_c5": "42", "tk_c5r": "2h13", "tk_c7": "71% 3d", ...}. Janela de 5 h gera dois campos (percentual inteiro e
    tempo até reiniciar); a de 7 dias, um ("71% 3d"). Janela cujo reinício já passou, ou sem leitura, fica de fora
    (completar() a preenche: "" na de 5 h, "--" na de 7 dias).
    leituras: {"claude": {"5": (pct, reset)}, "codex": {...}, "antigravity": {...}}."""
    saida = {}
    for ferramenta, prefixo in (*PREFIXO.items(), ("antigravity", "a")):
        janelas = sorted(leituras.get(ferramenta, {}).items())
        for janela, (pct, reset) in janelas:
            if ferramenta == "antigravity" and janela != "5":
                continue
            if pct is None or not reset or (reset != SEM_RESET and reset <= agora):
                continue
            inteiro = min(100, int(round(pct)))
            falta = "--" if reset == SEM_RESET else resto(reset - agora)
            if janela == "5":
                saida[CAMPO + prefixo + "5"] = "%d" % inteiro
                saida[CAMPO + prefixo + "5r"] = falta
            else:
                saida[CAMPO + prefixo + janela] = ("%d%%" % inteiro) if reset == SEM_RESET else ("%d%% %s" % (inteiro, falta))
    for nome, v in saida.items():
        limite = MAX_RESTO5 if nome.endswith("5r") else MAX_PCT5 if nome.endswith("5") else MAX_TELA
        assert len(v.encode()) <= MAX_VALOR and len(v) <= limite, v
    assert len(saida) <= MAX_CAMPOS + 2
    return saida


def completar(valores_, incluir_antigravity=False):
    """Os 6 campos do pacote em cada envio (e tk_a5/tk_a5r quando Antigravity presente): janela de 5 h sem leitura vai
    como "" nos dois campos (a tela mostra "SEM DADOS"); a de 7 dias, como "--". Sem nenhuma leitura devolve {}."""
    if not valores_:
        return {}
    saida = {}
    for p in PREFIXO.values():
        saida[CAMPO + p + "5"] = valores_.get(CAMPO + p + "5", "")
        saida[CAMPO + p + "5r"] = valores_.get(CAMPO + p + "5r", "")
        saida[CAMPO + p + "7"] = valores_.get(CAMPO + p + "7", "--")
    if incluir_antigravity or (CAMPO + "a5") in valores_ or (CAMPO + "a5r") in valores_:
        saida[CAMPO + "a5"] = valores_.get(CAMPO + "a5", "")
        saida[CAMPO + "a5r"] = valores_.get(CAMPO + "a5r", "")
    return saida


def montar(valores_, ttl=TTL_PADRAO):
    return json.dumps({"ttl": ttl, "values": valores_}, separators=(",", ":"))


def coletar(agora, pasta=None, home=None):
    return {"claude": ler_claude(pasta, agora), "codex": ler_codex(home, agora), "antigravity": ler_antigravity(pasta, agora)}


# ---------- envio ----------

def destino_seguro(texto):
    """Só IPv4 da rede local (privado, loopback ou link-local) ou nome .local: a senha do painel, se houver, e os
    números nunca vão para a internet. O relógio exige o IP (ou o .local dele) no cabeçalho Host."""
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


class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """O relógio nunca redireciona. Seguir um 30x trocaria o POST por GET e levaria o Authorization a outro endereço."""

    def redirect_request(self, *args, **kwargs):
        return None


# Sem proxy (nem o do ambiente nem o do Windows: a senha do painel iria para o proxy) e sem seguir redirecionamento.
_ABRIR = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


def chave_do_ambiente():
    """A chave de escrita do relógio (32 hex, criada no painel em Ajustes -> Home Assistant), de SMALLTV_CHAVE.
    Recusa qualquer outra coisa (por exemplo a senha do painel) antes de abrir uma conexão, sem repetir o valor."""
    chave = os.environ.get("SMALLTV_CHAVE") or ""
    if not re.fullmatch(r"[0-9a-fA-F]{32}", chave):
        raise ValueError("defina SMALLTV_CHAVE com a chave de escrita do relógio (32 caracteres hex, criada no painel em "
                         "Ajustes -> Home Assistant); a senha do painel não serve")
    return chave


def autenticacao(chave):
    """Cabeçalhos de autenticação do relógio, num lugar só: Authorization: Bearer <chave de escrita>."""
    return {"Authorization": "Bearer " + chave}


class Recusa(str):
    def __new__(cls, texto, definitiva=False):
        obj = super().__new__(cls, texto)
        obj.definitiva = definitiva
        return obj


def gravar_ultimo(resultado, quando=None, pasta=None):
    """Registra somente o horário e o resultado, sem corpo nem valores."""
    tmp = None
    try:
        pasta = pasta or pasta_estado()
        os.makedirs(pasta, exist_ok=True)
        instante_atual = time.time() if quando is None else quando
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(instante_atual)), resultado)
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


def _campos_enviados(corpo):
    try:
        dados = json.loads(corpo)
        nomes = dados.get("values", {}).keys()
        return ",".join(sorted(n for n in nomes if isinstance(n, str)))
    except (ValueError, AttributeError):
        return ""


def enviar(host, corpo, chave, timeout=5):
    """POST /api/apps/data. Devolve None se o relógio aceitou, ou um texto curto com o motivo."""
    req = urllib.request.Request("http://%s/api/apps/data" % host, data=corpo.encode("utf-8"), method="POST")
    req.add_header("Content-Type", "application/json")
    req.add_header("X-SmallTV", "1")
    for nome, valor in autenticacao(chave).items():
        req.add_header(nome, valor)
    try:
        with _ABRIR.open(req, timeout=timeout) as r:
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
            texto = "o relógio não tem /api/apps/data: falta o firmware com a rota de dados de fora"
        else:
            detalhe = e.read(80).decode("utf-8", "replace").strip().replace(chave, "[oculto]")
            texto = "recusado (%d): %s" % (e.code, detalhe)
        return Recusa(texto, e.code in (401, 403, 404, 429) or 300 <= e.code < 400)
    except (urllib.error.URLError, OSError) as e:
        return Recusa("sem resposta do relógio (%s)" % getattr(e, "reason", e))


# ---------- linha de comando ----------

def cmd_statusline(args):
    """Nunca falha nem imprime erro: grava rate_limits do Claude Code ou quota do Antigravity CLI."""
    try:
        bruto = sys.stdin.read()
        dados = json.loads(bruto)
        agora_s = int(time.time())
        if isinstance(dados, dict) and "rate_limits" in dados:
            limites = limites_do_statusline(bruto)
            if limites:
                gravar_claude(limites, agora_s)
            if not args.silencioso:
                partes = ["%s %d%%" % ({"5": "5h", "7": "7d"}[j], round(v["pct"])) for j, v in sorted(limites.items())]
                print(" · ".join(partes))
        elif isinstance(dados, dict) and (dados.get("product") == "antigravity" or "quota" in dados):
            limites = limites_do_statusline_antigravity(bruto, agora_s)
            if limites:
                gravar_antigravity(limites, agora_s)
            if not args.silencioso and "5" in limites:
                print("agy %d%%" % round(limites["5"]["pct"]))
    except Exception:
        pass
    return 0


def cmd_ver(args):
    agora = int(time.time())
    v = completar(valores(coletar(agora), agora))
    print(montar(v, args.ttl) if v else "sem leitura (abra o Claude Code ou o Codex e use uma vez)")
    return 0


def cmd_enviar(args, agora=time.time, dormir=time.sleep):
    host = destino_seguro(args.relogio or os.environ.get("SMALLTV_IP"))
    chave = chave_do_ambiente()
    ultimo, ultimo_envio, avisou, proxima_tentativa = None, 0, False, 0
    enviou_antigravity = False
    while True:
        instante_atual = int(agora())
        try:
            bruto = valores(coletar(instante_atual), instante_atual)
            if "tk_a5" in bruto or "tk_a5r" in bruto:
                enviou_antigravity = True
            v = completar(bruto, incluir_antigravity=enviou_antigravity)
            if not v:
                gravar_ultimo("sem leitura", instante_atual)
                if not avisou:
                    print("sem leitura de limites ainda; o relógio mostra '--'", flush=True)
                    avisou = True
            elif instante_atual >= proxima_tentativa and (v != ultimo or instante_atual - ultimo_envio >= args.ttl // 3):
                erro = enviar(host, montar(v, args.ttl), chave)
                mensagem = ("erro: " + erro) if erro else "enviado " + ", ".join(sorted(v))
                if erro and getattr(erro, "definitiva", False):
                    proxima_tentativa = instante_atual + ESPERA_RECUSA
                    mensagem += "; nova tentativa em 10 min"
                print(time.strftime("%H:%M:%S", time.localtime(instante_atual)), mensagem, flush=True)
                gravar_ultimo(("erro: " + erro) if erro else "enviado " + _campos_enviados(montar(v, args.ttl)), instante_atual)
                if not erro:
                    ultimo, ultimo_envio, avisou = v, instante_atual, False
            if args.uma_vez:
                return 0 if v else 1
        except Exception as err:
            if args.uma_vez:
                raise
            resultado = "erro inesperado: " + type(err).__name__
            gravar_ultimo(resultado, instante_atual)
            print(time.strftime("%H:%M:%S", time.localtime(instante_atual)), resultado, flush=True)
        dormir(args.intervalo)


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("statusline", help="comando do statusLine do Claude Code")
    s.add_argument("--silencioso", action="store_true", help="não imprime a linha de status")
    s.set_defaults(f=cmd_statusline)
    v = sub.add_parser("ver", help="mostra o que seria enviado, sem rede")
    v.add_argument("--ttl", type=int, default=TTL_PADRAO)
    v.add_argument("--consultar-cli", action="store_true", help="também pergunta ao codex app-server e ao agy -p /usage (o CLI consulta a conta; no máximo a cada 5 min)")
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="empurra os limites para o relógio")
    e.add_argument("--relogio", help="IP do relógio (ou variável SMALLTV_IP)")
    e.add_argument("--intervalo", type=int, default=60, help="segundos entre leituras (padrão 60)")
    e.add_argument("--ttl", type=int, default=TTL_PADRAO, help="segundos de validade no relógio (10 a 86400)")
    e.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
    e.add_argument("--consultar-cli", action="store_true", help="também pergunta ao codex app-server e ao agy -p /usage (o CLI consulta a conta; no máximo a cada 5 min)")
    e.set_defaults(f=cmd_enviar)
    args = p.parse_args(argv)
    global CONSULTAR_CLI
    if getattr(args, "consultar_cli", False):
        CONSULTAR_CLI = True
    if getattr(args, "ttl", 900) < 10 or getattr(args, "ttl", 900) > 86400:
        p.error("--ttl vai de 10 a 86400")
    if getattr(args, "intervalo", 60) < 5:
        p.error("--intervalo mínimo é 5 s")
    try:
        return args.f(args)
    except ValueError as err:
        print("erro:", err, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(principal())
