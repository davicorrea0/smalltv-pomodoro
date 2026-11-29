#!/usr/bin/env python3
"""tokensmall: leva o uso dos assistentes de IA (limites de 5 h e semanal) ao SmallTV Pomodoro.

Roda no PC, só com a biblioteca padrão do Python. Lê números que as próprias ferramentas já deixam no disco:

  - Claude Code: o JSON que ele entrega ao comando `statusLine` (campo `rate_limits`);
  - Codex: as linhas `rate_limits` dos arquivos de sessão em ~/.codex/sessions.

e empurra só o resultado (percentual e tempo até reiniciar) para o relógio, em POST /api/apps/data, em 8 campos de texto:
tk_c5 e tk_x5 (só o percentual da janela de 5 h, "42"), tk_c5r e tk_x5r (tempo até reiniciar dela, "2h13"), tk_c7 e
tk_x7 (janela de 7 dias, "71% 3d") e tk_c7p e tk_x7p (ritmo da semana: quanto da janela já passou, de 1 a 100, onde a
barra "deveria estar"). O percentual de 5 h vai separado porque a fonte grande da tela só desenha dígitos.
Janela de 5 h sem leitura vai como texto vazio nos dois campos (a tela mostra "SEM DADOS"); a de 7 dias, como "--".
Os hooks do Claude Code (`hooks instalar`) acrescentam um 9º campo, tk_ale: "1" quando o Claude Code precisa de você.

Regra da K13: credencial não sai da máquina. Este programa NÃO abre arquivos de login (auth.json,
.credentials.json), NÃO chama API de assinatura e NÃO grava nem envia token, cookie, caminho de projeto ou texto de
conversa. O relógio recebe 6 textos curtos como "42", "2h13" e "71% 3d". A única coisa secreta que passa por aqui é a chave de
escrita do relógio (criada por você no painel, Ajustes -> Home Assistant): vem da variável de ambiente SMALLTV_CHAVE,
vai só ao relógio da rede local (Authorization: Bearer) e nunca é impressa nem gravada. A senha do painel não é usada.

Uso:
  tokensmall.py statusline            (comando do statusLine do Claude Code; grava os limites e imprime uma linha)
  tokensmall.py ver                   (mostra o que seria enviado, sem rede)
  tokensmall.py enviar --relogio IP   (laço: lê e empurra para o relógio; --uma-vez envia uma vez e sai)
  tokensmall.py hook                  (comando dos hooks do Claude Code: avisa o relógio; nunca imprime nada)
  tokensmall.py hooks instalar|remover [--settings ARQUIVO] [--sim]   (instala/remove os hooks no settings do Claude Code)

Inspirado no TokenTV (https://github.com/click6067-ship-it/token-tv, MIT, click6067-ship-it): a ideia de mostrar os
limites num relógio de mesa é deles. Nenhum código foi copiado.
"""
import argparse
import ipaddress
import json
import math
import os
import re
import shutil
import sys
import tempfile
import time
import urllib.error
import urllib.request

# janela do limite (em minutos, como o Codex a descreve) -> sufixo do campo; ferramenta -> prefixo do campo
JANELAS = {300: "5", 10080: "7"}
PREFIXO = {"claude": "c", "codex": "x"}
CAMPO = "tk_"       # prefixo dos campos no relógio (o armazém é dividido com outros miniapps)
MAX_CAMPOS = 8      # campos de uso e ritmo, os 8 de um envio (+ tk_ale, dos hooks: 9 no armazém de 21, somados todos os remetentes: casa 12 + este 9)
MAX_VALOR = 15      # bytes por valor (APPDATA_VALUE)
MAX_NOME = 8        # caracteres do nome do campo (APPDATA_NAME)
MAX_TELA = 9        # caracteres do valor de 7 dias que a tela comporta ("100% 5h59") sem tocar no rótulo
MAX_PCT5 = 3        # caracteres de tk_?5: o inteiro de 0 a 100 ("100")
MAX_RESTO5 = 5      # caracteres de tk_?5r: o tempo até reiniciar ("2h13", "38m")
MAX_RITMO = 3       # caracteres de tk_?7p: o inteiro de 1 a 100
DURACAO_7D = 7 * 24 * 3600   # s: duração da janela semanal, para calcular o ritmo
CAMPO_ALERTA = "tk_ale"
TTL_PADRAO = 900    # s: o relógio mostra "--" se o PC parar de enviar por tanto tempo
ARQUIVOS_CODEX = 5  # sessões mais recentes olhadas atrás da última leitura de limites
CAUDA_CODEX = 256 * 1024
IDADE_MAX = {"5": 3600, "7": 43200}
ESPERA_RECUSA = 600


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


# ---------- Claude Code: statusLine ----------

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


def _idade_aceita(janela, momento, agora):
    return (isinstance(momento, (int, float)) and not isinstance(momento, bool) and math.isfinite(momento)
            and -300 <= agora - momento <= IDADE_MAX[janela])


def ler_claude(pasta=None, agora=None):
    try:
        with open(os.path.join(pasta or pasta_estado(), "claude.json"), encoding="utf-8") as f:
            dados = json.load(f)
        limites = dados.get("limites", {})
        momento = instante(dados.get("t"))
        return {j: (numero(v.get("pct")), instante(v.get("reset"))) for j, v in limites.items()
                if j in ("5", "7") and isinstance(v, dict)
                and (agora is None or _idade_aceita(j, momento, agora))}
    except (OSError, ValueError, AttributeError):
        return {}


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


def _limites_da_linha(linha):
    """Do JSON de uma linha de sessão, só payload.rate_limits (primary/secondary): {"5": (pct, reset), ...}."""
    try:
        obj = json.loads(linha)
    except ValueError:
        return None
    payload = obj.get("payload") if isinstance(obj, dict) else None
    rl = payload.get("rate_limits") if isinstance(payload, dict) else None
    if not isinstance(rl, dict):
        return None
    saida = {}
    for chave in ("primary", "secondary"):
        j = rl.get(chave)
        if not isinstance(j, dict):
            continue
        minutos = j.get("window_minutes")
        janela = JANELAS.get(minutos) if isinstance(minutos, int) and not isinstance(minutos, bool) else None
        pct, reset = numero(j.get("used_percent")), instante(j.get("resets_at"))
        if janela and pct is not None and reset:
            saida[janela] = (pct, reset)
    return saida or None


def ler_codex(home=None, agora=None):
    """Última leitura de limites do Codex, olhando só as linhas que contêm "rate_limits" no fim das sessões mais novas.
    Não abre arquivo de login nem nenhum outro arquivo fora de sessions/."""
    raiz = os.path.join(home or pasta_codex(), "sessions")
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
        for linha in reversed(cauda.splitlines()):
            if '"rate_limits"' not in linha:
                continue
            achado = _limites_da_linha(linha)
            if achado:
                if agora is None:
                    return achado
                return {j: valor for j, valor in achado.items() if _idade_aceita(j, momento, agora)}
    return {}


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


def ritmo(falta):
    """Onde a barra da semana "deveria estar": quanto da janela de 7 dias já passou, inteiro de 1 a 100 (nunca 0: o relógio
    trata "0" como ausente). `falta` é o tempo até reiniciar, em segundos."""
    passou = 100.0 * (1.0 - falta / float(DURACAO_7D))
    return max(1, min(100, int(round(passou))))


def valores(leituras, agora):
    """{"tk_c5": "42", "tk_c5r": "2h13", "tk_c7": "71% 3d", "tk_c7p": "57", ...}. Janela de 5 h gera dois campos (percentual
    inteiro e tempo até reiniciar); a de 7 dias, dois ("71% 3d" e o ritmo). Janela cujo reinício já passou, ou sem leitura,
    fica de fora (completar() a preenche: "" na de 5 h, "--" no texto de 7 dias e "" no ritmo).
    leituras: {"claude": {"5": (pct, reset)}, "codex": {...}}."""
    saida = {}
    for ferramenta, prefixo in PREFIXO.items():
        for janela, (pct, reset) in sorted(leituras.get(ferramenta, {}).items()):
            if pct is None or not reset or reset <= agora:
                continue
            inteiro, falta = min(100, int(round(pct))), resto(reset - agora)
            if janela == "5":
                saida[CAMPO + prefixo + "5"] = "%d" % inteiro
                saida[CAMPO + prefixo + "5r"] = falta
            else:
                saida[CAMPO + prefixo + janela] = "%d%% %s" % (inteiro, falta)
                saida[CAMPO + prefixo + "7p"] = "%d" % ritmo(reset - agora)
    for nome, v in saida.items():
        limite = (MAX_RITMO if nome.endswith("p") else MAX_RESTO5 if nome.endswith("5r")
                  else MAX_PCT5 if nome.endswith("5") else MAX_TELA)
        assert len(v.encode()) <= MAX_VALOR and len(v) <= limite, v
    assert len(saida) <= MAX_CAMPOS
    return saida


def completar(valores_):
    """Os 8 campos do pacote em cada envio: janela de 5 h sem leitura vai como "" nos dois campos (a tela mostra "SEM
    DADOS"); a de 7 dias, como "--" no texto e "" no ritmo. Assim um campo antigo nunca fica na tela, tanto se o relógio mescla o envio
    com o conjunto atual quanto se o substitui. Sem nenhuma leitura devolve {} (nada é enviado e o ttl esvazia a tela)."""
    if not valores_:
        return {}
    saida = {}
    for p in PREFIXO.values():
        saida[CAMPO + p + "5"] = valores_.get(CAMPO + p + "5", "")
        saida[CAMPO + p + "5r"] = valores_.get(CAMPO + p + "5r", "")
        saida[CAMPO + p + "7"] = valores_.get(CAMPO + p + "7", "--")
        saida[CAMPO + p + "7p"] = valores_.get(CAMPO + p + "7p", "")
    return saida


def montar(valores_, ttl=TTL_PADRAO):
    return json.dumps({"ttl": ttl, "values": valores_}, separators=(",", ":"))


def coletar(agora, pasta=None, home=None):
    return {"claude": ler_claude(pasta, agora), "codex": ler_codex(home, agora)}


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


def gravar_ultimo(resultado, quando=None, pasta=None, nome="ultimo.txt", hora=True):
    """Registra somente o horário e o resultado, sem corpo nem valores."""
    tmp = None
    try:
        pasta = pasta or pasta_estado()
        os.makedirs(pasta, exist_ok=True)
        instante_atual = time.time() if quando is None else quando
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(instante_atual)), resultado)
        if not hora:
            linha = "%s\n" % resultado
        fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".ultimo-", suffix=".tmp")
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(linha)
        os.replace(tmp, os.path.join(pasta, nome))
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


# ---------- hooks do Claude Code ----------

# Notification: só estes notification_type pedem você (os demais, como auth_success, são ignorados). Stop (o Claude
# terminou) e UserPromptSubmit (você voltou e escreveu) levam o relógio ao estado normal.
TIPOS_ALERTA = frozenset({"permission_prompt", "idle_prompt", "elicitation_dialog", "elicitation_url_dialog",
                          "agent_needs_input"})
EVENTOS_HOOK = ("Notification", "Stop", "UserPromptSubmit")
TTL_ALERTA = 3600       # s: o alerta é fixo; só some com o estado normal ou, se nada chegar, em 1 h
TTL_NORMAL = 300
HOOK_TIMEOUT = 1.5      # s de rede; o settings pede timeout 2 ao Claude Code
ESPERA_HOOK_REDE = 30   # s sem tentar de novo depois de uma falha de rede (relógio desligado não atrasa cada prompt)
LIMITE_ENTRADA = 65536  # caracteres lidos do JSON do evento (o resto é descartado sem olhar)


def estado_do_evento(texto):
    """Do JSON que o Claude Code entrega ao hook, só hook_event_name e notification_type são lidos. Devolve "1" (alerta),
    "0" (normal) ou None (evento que não interessa). Nada mais do JSON (mensagem, cwd, transcrição) sai desta função."""
    dados = json.loads(texto)
    if not isinstance(dados, dict):
        return None
    evento = dados.get("hook_event_name")
    if evento == "Notification":
        tipo = dados.get("notification_type")
        return "1" if isinstance(tipo, str) and tipo in TIPOS_ALERTA else None
    if evento in ("Stop", "UserPromptSubmit"):
        return "0"
    return None


def _espera_ativa(agora, pasta):
    try:
        with open(os.path.join(pasta, "hook-espera.txt"), encoding="utf-8") as f:
            return agora < float(f.read().strip())
    except (OSError, ValueError):
        return False


def _definir_espera(ate, pasta):
    try:
        os.makedirs(pasta, exist_ok=True)
        with open(os.path.join(pasta, "hook-espera.txt"), "w", encoding="utf-8") as f:
            f.write("%d" % ate)
    except OSError:
        pass


ARQ_CHAVE = "chave.txt"        # na pasta de estado: a chave de escrita do relógio, criada À MÃO por você (o hook não a lê do ambiente)
ARQ_RELOGIO = "relogio.txt"    # opcional: o IP do relógio (senão, a variável SMALLTV_IP)
ARQ_ESTADO = "hook-estado.txt"  # último estado que o relógio aceitou ("1" ou "0"): evita um envio a cada Stop e a cada mensagem


def _primeira_linha(caminho):
    with open(caminho, encoding="utf-8") as f:
        return f.readline().strip()


def chave_do_arquivo(pasta):
    """A chave de escrita do relógio, de <pasta de estado>/chave.txt. O hook roda dentro do Claude Code: uma variável de
    ambiente dele seria visível para o modelo (um `env` na sessão a mandaria para a conversa), então ela vem de um arquivo
    que só você lê (em Linux e macOS, recusa o arquivo se outro usuário puder lê-lo). Nunca é impressa nem gravada."""
    caminho = os.path.join(pasta, ARQ_CHAVE)
    try:
        modo = os.stat(caminho).st_mode
    except OSError:
        raise ValueError("sem %s na pasta de estado (crie à mão, só com a chave de escrita do relógio)" % ARQ_CHAVE) from None
    if os.name != "nt" and modo & 0o077:
        raise ValueError("%s legível por outros usuários: use chmod 600" % ARQ_CHAVE)
    chave = _primeira_linha(caminho)
    if not re.fullmatch(r"[0-9a-fA-F]{32}", chave):
        raise ValueError("%s não tem uma chave de escrita (32 caracteres hex)" % ARQ_CHAVE)
    return chave


def _relogio_do_hook(pasta):
    try:
        return destino_seguro(os.environ.get("SMALLTV_IP") or _primeira_linha(os.path.join(pasta, ARQ_RELOGIO)))
    except OSError:
        raise ValueError("sem IP do relógio (variável SMALLTV_IP ou %s na pasta de estado)" % ARQ_RELOGIO) from None


def _estado_enviado(pasta):
    try:
        return _primeira_linha(os.path.join(pasta, ARQ_ESTADO))
    except OSError:
        return ""


def cmd_hook(entrada=None, agora=None, pasta=None):
    """Hook do Claude Code. NUNCA imprime nada (o stdout de UserPromptSubmit entraria na conversa) e SEMPRE devolve 0
    (um 2 em Stop faria o Claude continuar). Sem relógio ou chave configurados, não faz nada. Não lê credencial do
    Claude nem do Codex: usa só a chave de escrita do relógio, que lê de arquivo (chave_do_arquivo)."""
    try:
        pasta = pasta or pasta_estado()
        agora = time.time() if agora is None else agora
        if entrada is None:
            entrada = ""
            if sys.stdin is not None and not sys.stdin.isatty():
                entrada = sys.stdin.read(LIMITE_ENTRADA)
        estado = estado_do_evento(entrada)
        if estado is None:
            return 0
        if estado == "0" and _estado_enviado(pasta) != "1":
            return 0   # nada aceso: não há o que apagar (ausente já é normal), e o hook de cada mensagem sai sem rede
        host = _relogio_do_hook(pasta)
        chave = chave_do_arquivo(pasta)
        if _espera_ativa(agora, pasta):
            return 0
        corpo = montar({CAMPO_ALERTA: estado}, TTL_ALERTA if estado == "1" else TTL_NORMAL)
        erro = enviar(host, corpo, chave, HOOK_TIMEOUT)
        if erro:
            _definir_espera(agora + (ESPERA_RECUSA if getattr(erro, "definitiva", False) else ESPERA_HOOK_REDE), pasta)
        else:
            gravar_ultimo(estado, agora, pasta, ARQ_ESTADO, hora=False)
        gravar_ultimo(("erro: " + erro) if erro else "enviado %s=%s" % (CAMPO_ALERTA, estado), agora, pasta, "hook.txt")
    except Exception as err:
        try:
            motivo = str(err) if isinstance(err, ValueError) else type(err).__name__
            gravar_ultimo("hook ignorado: " + motivo, agora, pasta, "hook.txt")
        except Exception:
            pass
    return 0


# ---------- instalar e remover os hooks no settings do Claude Code ----------

def caminho_settings(arg=None):
    return arg or os.path.join(os.path.expanduser("~"), ".claude", "settings.json")


def comando_hook():
    """python "…/tokensmall.py" hook, com barras normais (o shell do Claude Code no Windows é o Git Bash). Sem chave nem IP:
    esses vêm do ambiente em que o Claude Code roda."""
    exe, script = (os.path.abspath(x).replace("\\", "/") for x in (sys.executable, __file__))
    for caminho in (exe, script):
        if any(c in caminho for c in '"$`%\r\n'):
            raise ValueError("caminho com caractere que o shell interpretaria: " + caminho)
    return '"%s" "%s" hook' % (exe, script)


def _nosso(handler):
    cmd = handler.get("command") if isinstance(handler, dict) else None
    return isinstance(cmd, str) and re.search(r'tokensmall\.py"? hook\s*$', cmd) is not None


def _grupos(dados, evento):
    hooks = dados.get("hooks")
    if hooks is not None and not isinstance(hooks, dict):
        raise ValueError('"hooks" do settings não é um objeto; nada foi alterado')
    lista = (hooks or {}).get(evento)
    if lista is not None and not isinstance(lista, list):
        raise ValueError("hooks.%s do settings não é uma lista; nada foi alterado" % evento)
    for g in lista or []:
        if not isinstance(g, dict) or not isinstance(g.get("hooks", []), list):
            raise ValueError("hooks.%s tem um item que não reconheço; nada foi alterado" % evento)
    return lista or []


def tirar_hooks(dados):
    """Remove só os handlers do tokensmall (os dos outros ficam). Devolve quantos saíram."""
    removidos = 0
    for evento in EVENTOS_HOOK:
        grupos = _grupos(dados, evento)
        novos = []
        for g in grupos:
            antes = g.get("hooks", [])
            depois = [h for h in antes if not _nosso(h)]
            removidos += len(antes) - len(depois)
            if len(depois) == len(antes):
                novos.append(g)          # grupo que não é nosso: intacto
            elif depois:
                novos.append(dict(g, hooks=depois))   # grupo misto: só o nosso handler sai
        if novos:
            dados["hooks"][evento] = novos
        elif grupos:
            del dados["hooks"][evento]
    if removidos and "hooks" in dados and not dados["hooks"]:
        del dados["hooks"]
    return removidos


def mesclar_hooks(dados, comando):
    """Acrescenta os hooks do tokensmall sem apagar os existentes (e troca os nossos, se já estavam, pelo comando atual)."""
    tirar_hooks(dados)
    hooks = dados.setdefault("hooks", {})
    for evento in EVENTOS_HOOK:
        hooks.setdefault(evento, []).append({"hooks": [{"type": "command", "command": comando, "timeout": 2}]})
    return dados


def _ler_settings(caminho):
    try:
        with open(caminho, encoding="utf-8-sig") as f:
            texto = f.read()
    except FileNotFoundError:
        return {}, False
    if not texto.strip():
        return {}, True
    dados = json.loads(texto)
    if not isinstance(dados, dict):
        raise ValueError("o settings não é um objeto JSON; nada foi alterado")
    return dados, True


def _gravar_settings(caminho, dados, existia, agora):
    """Backup ao lado (só se o arquivo existia) e troca atômica. Devolve o caminho do backup ou None."""
    pasta = os.path.dirname(os.path.abspath(caminho))
    os.makedirs(pasta, exist_ok=True)
    backup = None
    if existia:
        base = "%s.tokensmall-%s" % (caminho, time.strftime("%Y%m%d-%H%M%S", time.localtime(agora)))
        backup, n = base + ".bak", 1
        while os.path.exists(backup):    # dois backups no mesmo segundo nunca se sobrescrevem
            n += 1
            backup = "%s-%d.bak" % (base, n)
        shutil.copy2(caminho, backup)
        if os.path.getsize(backup) != os.path.getsize(caminho):
            raise OSError("o backup não ficou igual ao original; nada foi alterado")
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".settings-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(json.dumps(dados, indent=2, ensure_ascii=False) + "\n")
        os.replace(tmp, caminho)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise
    return backup


def cmd_hooks(args, agora=None, perguntar=input, interativo=None):
    caminho = caminho_settings(args.settings)
    agora = time.time() if agora is None else agora
    dados, existia = _ler_settings(caminho)
    if args.acao == "instalar":
        comando = comando_hook()
        novo = mesclar_hooks(json.loads(json.dumps(dados)), comando)
        print("Vou acrescentar a %s hooks de %s, sem tocar nos que já existem:" % (caminho, ", ".join(EVENTOS_HOOK)))
        print("  comando: " + comando)
        print("  timeout: 2 s; o hook não imprime nada e o comando não leva chave nem IP")
        print("  a chave de escrita vai em %s (criada por você, só com a chave); o IP, em SMALLTV_IP ou %s"
              % (os.path.join(pasta_estado(), ARQ_CHAVE), ARQ_RELOGIO))
    else:
        novo = json.loads(json.dumps(dados))
        if tirar_hooks(novo) == 0:
            print("Nenhum hook do tokensmall em %s; nada a remover." % caminho)
            return 0
        print("Vou remover de %s só os hooks do tokensmall; os outros ficam." % caminho)
    if existia:
        print("  backup antes: %s.tokensmall-<data>.bak" % caminho)
    if not args.sim:
        if interativo is None:
            interativo = sys.stdin is not None and sys.stdin.isatty()
        if not interativo:
            print("erro: sem terminal para confirmar; confira o que vai mudar e rode de novo com --sim", file=sys.stderr)
            return 2
        if perguntar("Confirma? Digite SIM para continuar: ").strip().upper() != "SIM":
            print("Cancelado; nada foi alterado.")
            return 1
    backup = _gravar_settings(caminho, novo, existia, agora)
    print("Feito." + (" Backup em " + backup if backup else ""))
    return 0


# ---------- linha de comando ----------

def cmd_statusline(args):
    """Nunca falha nem imprime erro: o texto sai na barra de status do Claude Code."""
    try:
        limites = limites_do_statusline(sys.stdin.read())
        if limites:
            gravar_claude(limites, int(time.time()))
        if not args.silencioso:
            partes = ["%s %d%%" % ({"5": "5h", "7": "7d"}[j], round(v["pct"])) for j, v in sorted(limites.items())]
            print(" · ".join(partes))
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
    while True:
        instante_atual = int(agora())
        try:
            v = completar(valores(coletar(instante_atual), instante_atual))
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
    if (argv if argv is not None else sys.argv[1:])[:1] == ["hook"]:
        return cmd_hook()   # chamado pelo Claude Code: sem argparse, que sairia com código 2 em argumento estranho
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("statusline", help="comando do statusLine do Claude Code")
    s.add_argument("--silencioso", action="store_true", help="não imprime a linha de status")
    s.set_defaults(f=cmd_statusline)
    v = sub.add_parser("ver", help="mostra o que seria enviado, sem rede")
    v.add_argument("--ttl", type=int, default=TTL_PADRAO)
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="empurra os limites para o relógio")
    e.add_argument("--relogio", help="IP do relógio (ou variável SMALLTV_IP)")
    e.add_argument("--intervalo", type=int, default=60, help="segundos entre leituras (padrão 60)")
    e.add_argument("--ttl", type=int, default=TTL_PADRAO, help="segundos de validade no relógio (10 a 86400)")
    e.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
    e.set_defaults(f=cmd_enviar)
    h = sub.add_parser("hooks", help="instala ou remove os hooks do Claude Code no settings.json")
    h.add_argument("acao", choices=("instalar", "remover"))
    h.add_argument("--settings", help="arquivo de settings (padrão: ~/.claude/settings.json)")
    h.add_argument("--sim", action="store_true", help="confirma sem perguntar (use depois de conferir o que vai mudar)")
    h.set_defaults(f=cmd_hooks)
    args = p.parse_args(argv)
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
