"""ar_sol: índice UV e qualidade do ar da sua cidade no relógio (miniapp Ar e Sol).

Consulta a Open-Meteo (sem chave e sem conta) e manda 2 campos à rede local: as_uv e as_ar. Só biblioteca padrão.

  python miniapps/ar-sol/ar_sol.py configurar --cidade "Campinas"
  python miniapps/ar-sol/ar_sol.py ver
  python miniapps/ar-sol/ar_sol.py enviar --relogio 192.168.0.50
"""
import argparse
import ipaddress
import json
import math
import os
import re
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

CAMPO_UV = "as_uv"
CAMPO_AR = "as_ar"
SEM_LEITURA = "--"
INTERVALO = 900        # s: a Open-Meteo atualiza o UV a cada 15 min e o ar a cada hora
IDADE_MAX = 5400       # s: leitura mais velha que isso não vai mais à tela (vira "--")
TTL_PADRAO = 2700      # s: se o PC parar de enviar, o relógio mostra SEM DADOS depois disso
ESPERA_ERRO = 300      # s: nova consulta depois de uma falha
ESPERA_LIMITE = 3600   # s: depois de um 429 (limite de uso da Open-Meteo)
ESPERA_RECUSA = 600    # s: depois de o relógio recusar a chave
TIMEOUT_API = 10

HOST_UV = "api.open-meteo.com"
HOST_AR = "air-quality-api.open-meteo.com"
HOST_BUSCA = "geocoding-api.open-meteo.com"
LEITURAS = {
    CAMPO_UV: ("UV", HOST_UV, "/v1/forecast", "uv_index", 0, 25),
    CAMPO_AR: ("Ar", HOST_AR, "/v1/air-quality", "us_aqi", 0, 1000),
}
AGENTE = "smalltv-pomodoro-ar-sol"


class Erro(Exception):
    """Falha esperada, com texto curto para a pessoa e quanto esperar antes de tentar de novo."""

    def __init__(self, texto, espera=ESPERA_ERRO):
        super().__init__(texto)
        self.espera = espera


# ---------- configuração local ----------

def pasta_estado():
    """Onde ficam ar_sol.json e ultimo.txt. Fora do repositório."""
    if os.environ.get("AR_SOL_DIR"):
        return os.environ["AR_SOL_DIR"]
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_STATE_HOME") or os.path.expanduser("~/.local/state")
    return os.path.join(base, "smalltv-ar-sol")


def caminho_config(pasta=None):
    return os.path.join(pasta or pasta_estado(), "ar_sol.json")


def gravar_atomico(caminho, texto):
    """Temporário na mesma pasta e os.replace: uma queda no meio deixa o arquivo antigo intacto."""
    pasta = os.path.dirname(caminho)
    os.makedirs(pasta, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".ar-sol-", suffix=".tmp")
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


def coordenada(valor, limite, nome):
    """Uma casa decimal (cerca de 11 km): basta para UV e ar, e a posição exata da casa não sai do PC."""
    if isinstance(valor, bool):
        raise ValueError("%s inválida" % nome)
    try:
        v = float(valor)
    except (TypeError, ValueError):
        raise ValueError("%s inválida" % nome) from None
    if not math.isfinite(v) or abs(v) > limite:
        raise ValueError("%s fora do intervalo (de -%d a %d)" % (nome, limite, limite))
    return round(v, 1)


def validar_config(conf):
    if not isinstance(conf, dict):
        raise ValueError("ar_sol.json inválido: esperado um objeto")
    return {"nome": str(conf.get("nome") or "")[:80], "lat": coordenada(conf.get("lat"), 90, "latitude"),
            "lon": coordenada(conf.get("lon"), 180, "longitude")}


def ler_config(pasta=None):
    caminho = caminho_config(pasta)
    try:
        with open(caminho, encoding="utf-8") as f:
            conf = json.load(f)
    except FileNotFoundError:
        raise ValueError("sem cidade: rode primeiro  ar_sol.py configurar --cidade \"Sua cidade\"") from None
    except (OSError, ValueError):
        raise ValueError("não consegui ler %s (JSON inválido?)" % caminho) from None
    return validar_config(conf)


# ---------- consulta ----------

class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """Nenhum redirecionamento é seguido: o urllib levaria a chave do relógio ao novo endereço."""

    def redirect_request(self, *args, **kwargs):
        return None


_ABRIR_API = urllib.request.build_opener(_SemRedirecionar())
_ABRIR_RELOGIO = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


def pedir_json(host, caminho, parametros, abrir=None):
    abrir = abrir or _ABRIR_API.open
    url = "https://%s%s?%s" % (host, caminho, urllib.parse.urlencode(parametros))
    req = urllib.request.Request(url, headers={"Accept": "application/json", "User-Agent": AGENTE})
    try:
        with abrir(req, timeout=TIMEOUT_API) as r:
            dados = json.loads(r.read(65536).decode("utf-8"))
    except urllib.error.HTTPError as e:
        e.close()
        if e.code == 429:
            raise Erro("limite de uso da Open-Meteo atingido", ESPERA_LIMITE) from None
        raise Erro("Open-Meteo respondeu %d" % e.code) from None
    except (urllib.error.URLError, OSError) as e:
        raise Erro("Open-Meteo sem resposta (%s)" % type(getattr(e, "reason", e)).__name__) from None
    except ValueError:
        raise Erro("resposta da Open-Meteo não é JSON") from None
    if not isinstance(dados, dict):
        raise Erro("resposta inesperada da Open-Meteo")
    return dados


def buscar_cidade(nome, abrir=None):
    """Até 5 cidades com esse nome: [{nome, lat, lon}]."""
    dados = pedir_json(HOST_BUSCA, "/v1/search", {"name": nome, "count": 5, "language": "pt", "format": "json"}, abrir)
    achadas = []
    for c in dados.get("results") or []:
        try:
            rotulo = ", ".join(str(c[k]) for k in ("name", "admin1", "country") if c.get(k))
            achadas.append(validar_config({"nome": rotulo, "lat": c["latitude"], "lon": c["longitude"]}))
        except (AttributeError, KeyError, TypeError, ValueError):
            continue
    return achadas


def inteiro(v):
    """Arredonda como a OMS manda para o UV (0,5 sobe); o round() do Python levaria 2,5 a 2."""
    return int(math.floor(v + 0.5))


def ler(campo, conf, abrir=None):
    _nome, host, caminho, variavel, minimo, maximo = LEITURAS[campo]
    dados = pedir_json(host, caminho, {"latitude": conf["lat"], "longitude": conf["lon"], "current": variavel}, abrir)
    atual = dados.get("current")
    v = atual.get(variavel) if isinstance(atual, dict) else None
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
        raise Erro("a Open-Meteo não tem esse dado para a sua região agora")
    if not minimo <= v <= maximo:
        raise Erro("valor fora do esperado")
    return inteiro(v)


def consultar(conf, estado, agora, abrir=None):
    """Consulta o que estiver na vez. As duas leituras são independentes. Devolve as mensagens de falha novas."""
    mensagens = []
    for campo, (nome, *_resto) in LEITURAS.items():
        e = estado.setdefault(campo, {"valor": None, "quando": 0, "proxima": 0, "erro": None})
        if agora < e["proxima"]:
            continue
        try:
            e.update(valor=ler(campo, conf, abrir), quando=agora, erro=None, proxima=agora + INTERVALO)
        except Erro as err:
            texto = "%s: %s" % (nome, err)
            if texto != e["erro"]:
                mensagens.append(texto)
            e.update(erro=texto, proxima=agora + err.espera)
    return mensagens


def valores(estado, agora):
    """Os 2 campos. Sem leitura boa recente vai "--", nunca 0 (UV 0 é valor de verdade, à noite)."""
    saida = {}
    for campo in LEITURAS:
        e = estado.get(campo) or {}
        boa = e.get("valor") is not None and agora - e.get("quando", 0) <= IDADE_MAX
        saida[campo] = str(e["valor"]) if boa else SEM_LEITURA
    return saida


def montar(v, ttl=TTL_PADRAO):
    return json.dumps({"ttl": ttl, "values": v}, separators=(",", ":"))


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
    """Só o horário e o resultado, sem chave nem cidade."""
    try:
        linha = "%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(quando)), resultado)
        gravar_atomico(os.path.join(pasta or pasta_estado(), "ultimo.txt"), linha)
    except Exception:
        pass


def _hora(t):
    return time.strftime("%H:%M:%S", time.localtime(t))


# ---------- comandos ----------

def cmd_configurar(args, abrir=None, pasta=None):
    if args.cidade:
        achadas = buscar_cidade(args.cidade.strip(), abrir)
        if not achadas:
            raise ValueError("cidade não encontrada; tente outro nome ou use --lat e --lon")
        if not 1 <= args.opcao <= len(achadas):
            raise ValueError("--opcao vai de 1 a %d" % len(achadas))
        if len(achadas) > 1:
            print("Cidades encontradas (escolha outra com --opcao N):")
            for i, c in enumerate(achadas, 1):
                print(" %s %d. %s" % ("*" if i == args.opcao else " ", i, c["nome"]))
        conf = achadas[args.opcao - 1]
    elif args.lat is not None and args.lon is not None:
        conf = validar_config({"nome": "", "lat": args.lat, "lon": args.lon})
    else:
        raise ValueError("informe --cidade, ou --lat e --lon juntos")
    gravar_atomico(caminho_config(pasta), json.dumps(conf, ensure_ascii=False, indent=2) + "\n")
    print("gravado em %s (fica só neste PC): %s" % (caminho_config(pasta), conf["nome"] or "%s, %s" % (conf["lat"], conf["lon"])))
    return 0


def cmd_ver(args, agora=time.time, abrir=None, pasta=None):
    conf, estado, t = ler_config(pasta), {}, int(agora())
    for m in consultar(conf, estado, t, abrir):
        print(m)
    v = valores(estado, t)
    print("UV %s, ar %s (US AQI) -> %s" % (v[CAMPO_UV], v[CAMPO_AR], montar(v, args.ttl)))
    return 1 if SEM_LEITURA in v.values() else 0


def cmd_enviar(args, agora=time.time, dormir=time.sleep, abrir=None, abrir_relogio=None, pasta=None):
    host = destino_seguro(args.relogio or os.environ.get("SMALLTV_IP"))
    chave, conf = chave_do_ambiente(), ler_config(pasta)
    estado, ultimo, ultimo_envio, proxima = {}, None, 0, 0
    while True:
        t = int(agora())
        for m in consultar(conf, estado, t, abrir):
            print(_hora(t), m, flush=True)
        v = valores(estado, t)
        if t >= proxima and (v != ultimo or t - ultimo_envio >= args.ttl // 3):
            erro = enviar(host, montar(v, args.ttl), chave, abrir=abrir_relogio)
            if erro:
                if erro.definitiva:
                    proxima = t + ESPERA_RECUSA
                print(_hora(t), "erro:", erro + ("; nova tentativa em 10 min" if erro.definitiva and not args.uma_vez else ""), flush=True)
                gravar_ultimo("erro: " + erro, t, pasta)
            else:
                ultimo, ultimo_envio = v, t
                gravar_ultimo("enviado (%s)" % ("com falha de leitura" if SEM_LEITURA in v.values() else "ok"), t, pasta)
                if args.uma_vez:
                    print(_hora(t), "enviado: UV %s, ar %s" % (v[CAMPO_UV], v[CAMPO_AR]), flush=True)
        if args.uma_vez:
            return 0 if ultimo is not None and SEM_LEITURA not in ultimo.values() else 1
        dormir(60)


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("configurar", help="escolhe a cidade e grava ar_sol.json neste PC")
    c.add_argument("--cidade", help="nome da cidade")
    c.add_argument("--opcao", type=int, default=1, help="qual das cidades encontradas usar (padrão 1)")
    c.add_argument("--lat", help="latitude, no lugar da cidade")
    c.add_argument("--lon", help="longitude, no lugar da cidade")
    c.set_defaults(f=cmd_configurar)
    v = sub.add_parser("ver", help="consulta agora e mostra o que seria enviado; nada vai ao relógio")
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="consulta e envia ao relógio")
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
