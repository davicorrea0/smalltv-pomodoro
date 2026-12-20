#!/usr/bin/env python3
"""social: leva o número de inscritos do YouTube e de seguidores do GitHub ao SmallTV Pomodoro.

Roda no PC, só com a biblioteca padrão do Python. Consulta as APIs oficiais a cada 5 minutos:

  - YouTube Data API v3: channels.list?part=statistics (forHandle=@canal ou id=UC...), campo statistics.subscriberCount,
    com a chave de API da própria pessoa (1 unidade de cota por consulta, de 10.000 por dia);
  - GitHub REST API: GET /users/{usuario}, campo followers, sem token (60 consultas por hora por IP).

e empurra só o resultado para o relógio, em POST /api/apps/data, em 2 campos de texto:
so_n (o número já curto, como "987", "12,4K" ou "1,23M"; "--" quando a leitura falhou) e so_r (a rede: "yt" ou "gh").
Com as duas redes configuradas, a tela mostra uma de cada vez e troca a cada 30 s.
Falha nunca vira 0: sem leitura boa nos últimos 15 minutos, so_n vai como "--". Se o PC parar de enviar, o ttl vence e
a tela mostra SEM DADOS.

Regra da K13: credencial não sai da máquina. A chave da YouTube Data API fica só em social.json, na pasta de estado
deste PC (fora do repositório), gravada de forma atômica. Ela vai somente ao www.googleapis.com, por HTTPS, no cabeçalho
x-goog-api-key (nunca na URL), e nunca é impressa, registrada nem enviada ao relógio. A chave de escrita do relógio
(criada no painel, Ajustes -> Home Assistant) vem da variável SMALLTV_CHAVE e vai só ao relógio da rede local.

Uso:
  social.py configurar [--youtube @canal|UC...] [--github usuario] [--decimal ,|.]   (pede a chave do YouTube sem eco)
  social.py ver                       (consulta as redes agora e mostra o que seria enviado; nada vai ao relógio)
  social.py enviar --relogio IP       (laço: consulta e empurra; --uma-vez envia uma vez e sai)

Inspirado no AWTRIX (contadores de redes sociais num relógio de pixels). Nenhum código, ícone ou logo foi copiado.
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
import urllib.error
import urllib.parse
import urllib.request

CAMPO_NUMERO = "so_n"
CAMPO_REDE = "so_r"
REDES = ("youtube", "github")
SIGLA = {"youtube": "yt", "github": "gh"}
NOME = {"youtube": "YouTube", "github": "GitHub"}
SEM_LEITURA = "--"
INTERVALO_CONSULTA = 300   # s: cada rede é consultada no máximo a cada 5 min
IDADE_MAX = 900            # s: leitura mais velha que isso não vai mais à tela (vira "--")
TTL_PADRAO = 900           # s: se o PC parar de enviar, o relógio mostra SEM DADOS depois disso
TROCA_PADRAO = 30          # s: com duas redes, quanto tempo cada uma fica na tela
ESPERA_DEFINITIVA = 3600   # s: depois de um erro que não se resolve sozinho (chave inválida, canal inexistente)
ESPERA_RECUSA = 600        # s: depois de o relógio recusar a chave
MAX_VALOR = 15             # bytes por valor no relógio 1.26.x (APPDATA_VALUE é 24 na 1.27)
TIMEOUT_API = 10

HOST_YOUTUBE = "www.googleapis.com"
URL_YOUTUBE = "https://" + HOST_YOUTUBE + "/youtube/v3/channels"
HOST_GITHUB = "api.github.com"
URL_GITHUB = "https://" + HOST_GITHUB + "/users/"
AGENTE = "smalltv-pomodoro-social"

RE_HANDLE = re.compile(r"@?[A-Za-z0-9._-]{3,30}")
RE_CANAL_ID = re.compile(r"UC[A-Za-z0-9_-]{22}")
RE_CHAVE_YT = re.compile(r"[A-Za-z0-9_-]{30,64}")
RE_USUARIO_GH = re.compile(r"[A-Za-z0-9](?:[A-Za-z0-9]|-(?=[A-Za-z0-9])){0,38}")


# ---------- configuração local ----------

def pasta_estado():
    """Onde ficam social.json (com a chave do YouTube) e ultimo.txt. Fora do repositório."""
    if os.environ.get("SOCIAL_DIR"):
        return os.environ["SOCIAL_DIR"]
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_STATE_HOME") or os.path.expanduser("~/.local/state")
    return os.path.join(base, "smalltv-social")


def caminho_config(pasta=None):
    return os.path.join(pasta or pasta_estado(), "social.json")


def gravar_atomico(caminho, texto):
    """Grava num temporário da mesma pasta (criado só para o dono: 0600 fora do Windows) e troca de uma vez com
    os.replace: quem lê nunca vê o arquivo pela metade, e uma queda no meio deixa o antigo intacto."""
    pasta = os.path.dirname(caminho)
    os.makedirs(pasta, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".social-", suffix=".tmp")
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


def validar_config(conf):
    """Confere o social.json sem repetir valores secretos nas mensagens. Devolve a configuração normalizada."""
    if not isinstance(conf, dict):
        raise ValueError("social.json inválido: esperado um objeto")
    saida = {"decimal": conf.get("decimal", ",")}
    if saida["decimal"] not in (",", "."):
        raise ValueError("social.json: decimal tem de ser \",\" ou \".\"")
    yt = conf.get("youtube")
    if yt:
        if not isinstance(yt, dict):
            raise ValueError("social.json: youtube tem de ser um objeto com canal e chave")
        canal, chave = str(yt.get("canal") or ""), str(yt.get("chave") or "")
        if not (RE_CANAL_ID.fullmatch(canal) or RE_HANDLE.fullmatch(canal)):
            raise ValueError("social.json: youtube.canal tem de ser @handle ou o ID do canal (UC...)")
        if not RE_CHAVE_YT.fullmatch(chave):
            raise ValueError("social.json: youtube.chave não parece uma chave de API do Google; rode social.py configurar")
        saida["youtube"] = {"canal": canal, "chave": chave}
    gh = conf.get("github")
    if gh:
        usuario = str(gh.get("usuario") or "") if isinstance(gh, dict) else ""
        if not RE_USUARIO_GH.fullmatch(usuario):
            raise ValueError("social.json: github.usuario inválido")
        saida["github"] = {"usuario": usuario}
    return saida


def ler_config(pasta=None):
    caminho = caminho_config(pasta)
    try:
        with open(caminho, encoding="utf-8") as f:
            conf = json.load(f)
    except FileNotFoundError:
        raise ValueError("sem %s: rode primeiro  social.py configurar" % caminho) from None
    except (OSError, ValueError):
        raise ValueError("não consegui ler %s (JSON inválido?)" % caminho) from None
    conf = validar_config(conf)
    if not any(r in conf for r in REDES):
        raise ValueError("nenhuma rede configurada: rode  social.py configurar --youtube @canal  ou  --github usuario")
    return conf


def redes_de(conf):
    return [r for r in REDES if r in conf]


# ---------- consulta às redes ----------

class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """Nenhum redirecionamento é seguido: o urllib levaria o x-goog-api-key (ou o Authorization do relógio) ao novo
    endereço."""

    def redirect_request(self, *args, **kwargs):
        return None


# APIs: proxy do ambiente permitido (HTTPS passa por túnel, o proxy não vê o cabeçalho), redirecionamento não.
_ABRIR_API = urllib.request.build_opener(_SemRedirecionar())
# Relógio: sem proxy (a chave de escrita iria para ele) e sem redirecionamento.
_ABRIR_RELOGIO = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


class Leitura:
    """Resultado de uma consulta: valor (inteiro >= 0) ou erro (texto curto, sem segredo) e quanto esperar."""

    def __init__(self, valor=None, erro=None, espera=INTERVALO_CONSULTA):
        self.valor, self.erro, self.espera = valor, erro, espera

    def __repr__(self):
        return "Leitura(valor=%r, erro=%r, espera=%r)" % (self.valor, self.erro, self.espera)


def _host_de(url):
    return urllib.parse.urlsplit(url).hostname or ""


def _get_json(url, cabecalhos, host_esperado, abrir, limite=65536):
    """GET HTTPS. Confere o host antes de mandar qualquer cabeçalho. Devolve (codigo, cabecalhos, json|None)."""
    if not url.startswith("https://") or _host_de(url) != host_esperado:
        raise ValueError("destino inesperado para a consulta")
    req = urllib.request.Request(url, method="GET")
    for k, v in cabecalhos.items():
        req.add_header(k, v)
    try:
        with abrir(req, timeout=TIMEOUT_API) as r:
            corpo, codigo, hdr = r.read(limite), getattr(r, "status", 200), r.headers
    except urllib.error.HTTPError as e:
        try:
            corpo = e.read(limite)
        except Exception:
            corpo = b""
        codigo, hdr = e.code, e.headers
    try:
        dados = json.loads(corpo.decode("utf-8"))
    except (ValueError, UnicodeDecodeError):
        dados = None
    return codigo, hdr, dados


def _motivos_google(dados):
    """Os 'reason' de um erro do Google (quotaExceeded, keyInvalid, API_KEY_INVALID...). Só códigos, nunca o texto."""
    motivos = set()
    erro = dados.get("error") if isinstance(dados, dict) else None
    if isinstance(erro, dict):
        for item in (erro.get("errors") or []) + (erro.get("details") or []):
            if isinstance(item, dict) and isinstance(item.get("reason"), str):
                motivos.add(item["reason"])
        if isinstance(erro.get("status"), str):
            motivos.add(erro["status"])
    return motivos


def ler_youtube(conf_yt, abrir=None):
    """Inscritos do canal. O YouTube arredonda o número público para baixo, em 3 algarismos significativos."""
    abrir = abrir or _ABRIR_API.open
    canal, chave = conf_yt["canal"], conf_yt["chave"]
    filtro = {"id": canal} if RE_CANAL_ID.fullmatch(canal) else {"forHandle": canal if canal.startswith("@") else "@" + canal}
    url = URL_YOUTUBE + "?" + urllib.parse.urlencode(dict(part="statistics", **filtro))
    try:
        codigo, _hdr, dados = _get_json(url, {"x-goog-api-key": chave, "Accept": "application/json"}, HOST_YOUTUBE, abrir)
    except (urllib.error.URLError, OSError) as e:
        return Leitura(erro="YouTube sem resposta (%s)" % type(getattr(e, "reason", e)).__name__)
    if codigo != 200:
        motivos = _motivos_google(dados)
        if motivos & {"quotaExceeded", "dailyLimitExceeded", "rateLimitExceeded", "RESOURCE_EXHAUSTED"}:
            return Leitura(erro="YouTube: cota da chave esgotada (reinicia à meia-noite do Pacífico)", espera=ESPERA_DEFINITIVA)
        if motivos & {"keyInvalid", "API_KEY_INVALID", "badRequest"} or codigo == 400:
            return Leitura(erro="YouTube recusou a chave (%d): confira com social.py configurar" % codigo, espera=ESPERA_DEFINITIVA)
        if codigo == 403:
            return Leitura(erro="YouTube recusou (403): ative a YouTube Data API v3 no projeto da chave e confira as restrições",
                           espera=ESPERA_DEFINITIVA)
        return Leitura(erro="YouTube respondeu %d" % codigo)
    itens = dados.get("items") if isinstance(dados, dict) else None
    if not itens:
        return Leitura(erro="YouTube: canal não encontrado (confira o @handle ou o ID)", espera=ESPERA_DEFINITIVA)
    est = itens[0].get("statistics") if isinstance(itens[0], dict) else None
    if not isinstance(est, dict):
        return Leitura(erro="YouTube: resposta sem statistics")
    if est.get("hiddenSubscriberCount") is True:
        return Leitura(erro="YouTube: o canal esconde o número de inscritos", espera=ESPERA_DEFINITIVA)
    bruto = est.get("subscriberCount")
    if isinstance(bruto, str) and bruto.isdigit():
        return Leitura(valor=int(bruto))
    if isinstance(bruto, int) and not isinstance(bruto, bool) and bruto >= 0:
        return Leitura(valor=bruto)
    return Leitura(erro="YouTube: resposta sem subscriberCount")


def ler_github(conf_gh, abrir=None, agora=None):
    """Seguidores do usuário, sem token. Perfil privado devolve 0 para quem não é o dono: veja o README."""
    abrir = abrir or _ABRIR_API.open
    agora = time.time() if agora is None else agora
    url = URL_GITHUB + urllib.parse.quote(conf_gh["usuario"], safe="")
    cab = {"Accept": "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28", "User-Agent": AGENTE}
    try:
        codigo, hdr, dados = _get_json(url, cab, HOST_GITHUB, abrir)
    except (urllib.error.URLError, OSError) as e:
        return Leitura(erro="GitHub sem resposta (%s)" % type(getattr(e, "reason", e)).__name__)
    if codigo in (403, 429):
        restante = (hdr.get("x-ratelimit-remaining") if hdr else None)
        if restante == "0" or codigo == 429:
            try:
                reinicio = int(hdr.get("x-ratelimit-reset"))
            except (TypeError, ValueError):
                reinicio = int(agora) + ESPERA_DEFINITIVA
            espera = max(60, min(reinicio - int(agora) + 5, ESPERA_DEFINITIVA))
            return Leitura(erro="GitHub: limite de 60 consultas por hora deste IP atingido", espera=espera)
        return Leitura(erro="GitHub recusou (%d)" % codigo, espera=ESPERA_DEFINITIVA)
    if codigo == 404:
        return Leitura(erro="GitHub: usuário não encontrado", espera=ESPERA_DEFINITIVA)
    if codigo != 200:
        return Leitura(erro="GitHub respondeu %d" % codigo)
    seg = dados.get("followers") if isinstance(dados, dict) else None
    if isinstance(seg, int) and not isinstance(seg, bool) and seg >= 0:
        return Leitura(valor=seg)
    return Leitura(erro="GitHub: resposta sem followers")


LEITORES = {"youtube": ler_youtube, "github": ler_github}


# ---------- o que vai à tela ----------

def curto(n, decimal=","):
    """Número em até 5 caracteres, sempre para baixo (nunca exagera): 9876, 12,4K, 999K, 1,00M, 123M, 1,23B.
    Até 9999 vai inteiro; daí em diante, 3 algarismos significativos, como o próprio YouTube faz."""
    n = int(n)
    if n < 0:
        raise ValueError("número negativo")
    if n < 10000:
        return str(n)
    for divisor, sufixo in ((10 ** 9, "B"), (10 ** 6, "M"), (10 ** 3, "K")):
        if n >= divisor:
            break
    inteiro = n // divisor
    if inteiro >= 100:
        return "%d%s" % (inteiro, sufixo)
    if inteiro >= 10:
        return "%d%s%d%s" % (inteiro, decimal, (n * 10 // divisor) % 10, sufixo)
    return "%d%s%02d%s" % (inteiro, decimal, (n * 100 // divisor) % 100, sufixo)


def valores(rede, estado, agora, decimal=","):
    """Os 2 campos de uma rede. Sem leitura boa nos últimos IDADE_MAX segundos, o número vai como "--" (nunca 0)."""
    e = estado.get(rede) or {}
    numero = SEM_LEITURA
    if e.get("valor") is not None and agora - e.get("quando", 0) <= IDADE_MAX:
        numero = curto(e["valor"], decimal)
    saida = {CAMPO_NUMERO: numero, CAMPO_REDE: SIGLA[rede]}
    assert all(len(v.encode("utf-8")) <= MAX_VALOR for v in saida.values())
    return saida


def montar(valores_, ttl=TTL_PADRAO):
    return json.dumps({"ttl": ttl, "values": valores_}, separators=(",", ":"))


def consultar(conf, estado, agora, leitores=None, abrir=None):
    """Consulta cada rede cuja vez chegou e atualiza o estado. Devolve as mensagens novas (sem segredo)."""
    leitores = leitores or LEITORES
    mensagens = []
    for rede in redes_de(conf):
        e = estado.setdefault(rede, {"valor": None, "quando": 0, "proxima": 0, "erro": None})
        if agora < e["proxima"]:
            continue
        kw = {"abrir": abrir} if abrir else {}
        if rede == "github":
            kw["agora"] = agora
        try:
            lido = leitores[rede](conf[rede], **kw)
        except ValueError:
            lido = Leitura(erro="%s: destino inesperado" % NOME[rede], espera=ESPERA_DEFINITIVA)
        e["proxima"] = agora + max(lido.espera, 60)
        if lido.erro:
            if lido.erro != e["erro"]:
                mensagens.append(lido.erro)
            e["erro"] = lido.erro
        else:
            e.update(valor=lido.valor, quando=agora, erro=None)
    return mensagens


# ---------- envio ao relógio ----------

def destino_seguro(texto):
    """Só IPv4 da rede local (privado, loopback ou link-local) ou nome .local: a chave de escrita nunca vai à internet."""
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
    """A chave de escrita do relógio (32 hex, criada no painel em Ajustes -> Home Assistant), de SMALLTV_CHAVE."""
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
            texto = "o relógio não tem /api/apps/data: falta o firmware com a rota de dados de fora"
        else:
            detalhe = e.read(80).decode("utf-8", "replace").strip().replace(chave, "[oculto]")
            texto = "recusado (%d): %s" % (e.code, detalhe)
            if "cheio" in detalhe:
                texto += " (o armazém de 30 campos é dividido entre todos os miniapps)"
        return Recusa(texto, e.code in (401, 403, 404, 429) or 300 <= e.code < 400)
    except (urllib.error.URLError, OSError) as e:
        return Recusa("sem resposta do relógio (%s)" % type(getattr(e, "reason", e)).__name__)


def gravar_ultimo(resultado, quando=None, pasta=None):
    """Registra só o horário e o resultado (nomes de campo e mensagens curtas), sem valores nem chaves."""
    try:
        instante = time.time() if quando is None else quando
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(instante)), resultado)
        gravar_atomico(os.path.join(pasta or pasta_estado(), "ultimo.txt"), linha)
    except Exception:
        pass


def _hora(t):
    return time.strftime("%H:%M:%S", time.localtime(t))


# ---------- comandos ----------

def cmd_configurar(args, perguntar_segredo=getpass.getpass, pasta=None):
    caminho = caminho_config(pasta)
    try:
        with open(caminho, encoding="utf-8") as f:
            atual = json.load(f)
        if not isinstance(atual, dict):
            atual = {}
    except (OSError, ValueError):
        atual = {}
    if args.decimal:
        atual["decimal"] = args.decimal
    if args.sem_youtube:
        atual.pop("youtube", None)
    if args.sem_github:
        atual.pop("github", None)
    if args.youtube:
        yt = dict(atual.get("youtube") or {})
        yt["canal"] = args.youtube.strip()
        if args.trocar_chave or not yt.get("chave"):
            print("Chave da YouTube Data API v3 (do seu projeto no Google Cloud; não aparece na tela):", flush=True)
            yt["chave"] = (perguntar_segredo("chave: ") or "").strip()
        atual["youtube"] = yt
    elif args.trocar_chave:
        if not atual.get("youtube"):
            raise ValueError("configure o canal primeiro: social.py configurar --youtube @canal")
        atual["youtube"]["chave"] = (perguntar_segredo("chave: ") or "").strip()
    if args.github:
        atual["github"] = {"usuario": args.github.strip().lstrip("@")}
    conf = validar_config(atual)
    gravar_atomico(caminho, json.dumps(conf, ensure_ascii=False, indent=2) + "\n")
    redes = redes_de(conf)
    print("gravado em %s (fica só neste PC): %s" % (caminho, ", ".join(NOME[r] for r in redes) if redes else "nenhuma rede"))
    return 0


def cmd_ver(args, agora=time.time, abrir=None, pasta=None):
    conf = ler_config(pasta)
    estado, t = {}, int(agora())
    consultar(conf, estado, t, abrir=abrir)
    for rede in redes_de(conf):
        e = estado[rede]
        rotulo = "inscritos" if rede == "youtube" else "seguidores"
        lido = ("%d %s" % (e["valor"], rotulo)) if e["valor"] is not None else ("sem leitura: " + (e["erro"] or "?"))
        print("%-8s %s -> %s" % (NOME[rede] + ":", lido, montar(valores(rede, estado, t, conf["decimal"]), args.ttl)))
        if rede == "github" and e["valor"] == 0:
            print("         aviso: o GitHub devolve 0 seguidores para perfil privado; confira se o perfil é público")
    return 0 if all(estado[r]["valor"] is not None for r in redes_de(conf)) else 1


def cmd_enviar(args, agora=time.time, dormir=time.sleep, abrir=None, abrir_relogio=None, pasta=None):
    host = destino_seguro(args.relogio or os.environ.get("SMALLTV_IP"))
    chave = chave_do_ambiente()
    conf = ler_config(pasta)
    redes = redes_de(conf)
    if args.rede:
        if args.rede not in redes:
            raise ValueError("a rede %s não está configurada" % args.rede)
        redes = [args.rede]
    ativa = {k: x for k, x in conf.items() if k not in REDES or k in redes}  # só as redes que vão à tela são consultadas
    estado, vez, ultimo, ultimo_envio, proxima_tentativa = {}, 0, None, 0, 0
    passo = args.trocar if len(redes) > 1 else 60
    while True:
        t = int(agora())
        try:
            for m in consultar(ativa, estado, t, abrir=abrir):
                print(_hora(t), m, flush=True)
            rede = redes[vez % len(redes)]
            vez += 1
            v = valores(rede, estado, t, conf["decimal"])
            if t >= proxima_tentativa and (v != ultimo or t - ultimo_envio >= args.ttl // 3):
                erro = enviar(host, montar(v, args.ttl), chave, abrir=abrir_relogio)
                if erro:
                    if getattr(erro, "definitiva", False):
                        proxima_tentativa = t + ESPERA_RECUSA
                        erro = Recusa(erro + "; nova tentativa em 10 min", True)
                    print(_hora(t), "erro:", erro, flush=True)
                    gravar_ultimo("erro: " + erro, t, pasta)
                else:
                    ultimo, ultimo_envio = v, t
                    situacao = "sem leitura" if v[CAMPO_NUMERO] == SEM_LEITURA else "ok"
                    gravar_ultimo("enviado %s,%s (%s, %s)" % (CAMPO_NUMERO, CAMPO_REDE, NOME[rede], situacao), t, pasta)
                    if args.uma_vez:
                        print(_hora(t), "enviado:", NOME[rede], v[CAMPO_NUMERO], flush=True)
            if args.uma_vez:
                return 0 if ultimo is not None and ultimo[CAMPO_NUMERO] != SEM_LEITURA else 1
        except Exception as err:
            if args.uma_vez:
                raise
            resultado = "erro inesperado: " + type(err).__name__
            gravar_ultimo(resultado, t, pasta)
            print(_hora(t), resultado, flush=True)
        dormir(passo)


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("configurar", help="grava social.json neste PC (pede a chave do YouTube sem eco)")
    c.add_argument("--youtube", help="@handle do canal ou o ID (UC...)")
    c.add_argument("--github", help="nome de usuário do GitHub")
    c.add_argument("--trocar-chave", action="store_true", help="pede a chave do YouTube de novo")
    c.add_argument("--sem-youtube", action="store_true", help="tira o YouTube (apaga a chave do arquivo)")
    c.add_argument("--sem-github", action="store_true", help="tira o GitHub")
    c.add_argument("--decimal", choices=(",", "."), help="separador decimal na tela (padrão ,: 12,4K)")
    c.set_defaults(f=cmd_configurar)
    v = sub.add_parser("ver", help="consulta as redes agora e mostra o que seria enviado; nada vai ao relógio")
    v.add_argument("--ttl", type=int, default=TTL_PADRAO)
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="consulta e empurra para o relógio")
    e.add_argument("--relogio", help="IP do relógio (ou variável SMALLTV_IP)")
    e.add_argument("--rede", choices=REDES, help="mostra só esta rede (padrão: todas as configuradas, uma por vez)")
    e.add_argument("--trocar", type=int, default=TROCA_PADRAO, help="segundos de cada rede na tela (padrão 30)")
    e.add_argument("--ttl", type=int, default=TTL_PADRAO, help="segundos de validade no relógio (60 a 86400)")
    e.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
    e.set_defaults(f=cmd_enviar)
    args = p.parse_args(argv)
    if not 60 <= getattr(args, "ttl", TTL_PADRAO) <= 86400:
        p.error("--ttl vai de 60 a 86400")
    if not 10 <= getattr(args, "trocar", TROCA_PADRAO) <= 600:
        p.error("--trocar vai de 10 a 600 s")
    try:
        return args.f(args)
    except ValueError as err:
        print("erro:", err, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(principal())
