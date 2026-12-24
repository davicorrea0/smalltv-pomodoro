"""cotacao: dólar, euro e bitcoin em reais no relógio (miniapp Cotação).

Consulta a AwesomeAPI (sem chave e sem conta) e manda 2 campos à rede local: ct_v e ct_m. Só biblioteca padrão.

  python miniapps/cotacao/cotacao.py ver
  python miniapps/cotacao/cotacao.py enviar --relogio 192.168.0.50
"""
import argparse
import ipaddress
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
from decimal import ROUND_DOWN, ROUND_HALF_UP, Decimal, InvalidOperation

CAMPO_VALOR = "ct_v"
CAMPO_MOEDA = "ct_m"
SEM_LEITURA = "--"
MOEDAS = ("usd", "eur", "btc")
URL = "https://economia.awesomeapi.com.br/json/last/"
INTERVALO = 600        # s: 144 consultas por dia
IDADE_MAX = 3600       # s: consulta mais velha que isso não vai mais à tela (vira "--")
TTL_PADRAO = 900       # s: se o PC parar de enviar, o relógio mostra SEM DADOS depois disso
ESPERA_ERRO = 300      # s: nova consulta depois de uma falha
ESPERA_LIMITE = 3600   # s: depois de um 429 (limite de uso)
ESPERA_RECUSA = 600    # s: depois de o relógio recusar a chave
TROCA_PADRAO = 30      # s: quanto tempo cada moeda fica na tela
ESTAVEL = Decimal("0.05")  # %: variação menor que isso não é subida nem queda
TIMEOUT_API = 10
AGENTE = "smalltv-pomodoro-cotacao"


class Erro(Exception):
    """Falha esperada, com texto curto e quanto esperar antes de tentar de novo."""

    def __init__(self, texto, espera=ESPERA_ERRO):
        super().__init__(texto)
        self.espera = espera


# ---------- consulta ----------

class _SemRedirecionar(urllib.request.HTTPRedirectHandler):
    """Nenhum redirecionamento é seguido: o urllib levaria a chave do relógio ao novo endereço."""

    def redirect_request(self, *args, **kwargs):
        return None


_ABRIR_API = urllib.request.build_opener(_SemRedirecionar())
_ABRIR_RELOGIO = urllib.request.build_opener(urllib.request.ProxyHandler({}), _SemRedirecionar())


def _decimal(v):
    try:
        d = Decimal(v) if isinstance(v, str) else None
    except InvalidOperation:
        return None
    return d if d is not None and d.is_finite() else None


def curto(v):
    """Até 5 caracteres: 5,65  99,99  280,1 vira 280; daí em diante 9,99K  99,9K  280K  1,02M, sempre para baixo."""
    if v < 100:
        t = v.quantize(Decimal("0.01"), ROUND_HALF_UP)
        if t < 100:
            return str(t).replace(".", ",")
    for divisor, sufixo in ((1, ""), (1000, "K"), (1000000, "M")):
        n = v / divisor
        if n < 1000:
            casas = 0 if not sufixo or n >= 100 else 1 if n >= 10 else 2
            return str(n.quantize(Decimal(1).scaleb(-casas), ROUND_DOWN)).replace(".", ",") + sufixo
    raise ValueError("valor grande demais")


def ler(moedas, abrir=None):
    """{moeda: (valor, sinal)} das que vieram boas."""
    abrir = abrir or _ABRIR_API.open
    req = urllib.request.Request(URL + ",".join(x.upper() + "-BRL" for x in moedas),
                                 headers={"Accept": "application/json", "User-Agent": AGENTE})
    try:
        with abrir(req, timeout=TIMEOUT_API) as r:
            dados = json.loads(r.read(65536).decode("utf-8"))
    except urllib.error.HTTPError as e:
        e.close()
        if e.code == 429:
            raise Erro("limite de uso da AwesomeAPI atingido", ESPERA_LIMITE) from None
        raise Erro("AwesomeAPI respondeu %d" % e.code) from None
    except (urllib.error.URLError, OSError) as e:
        raise Erro("AwesomeAPI sem resposta (%s)" % type(getattr(e, "reason", e)).__name__) from None
    except ValueError:
        raise Erro("resposta da AwesomeAPI não é JSON") from None
    saida = {}
    for x in moedas:
        c = dados.get(x.upper() + "BRL") if isinstance(dados, dict) else None
        valor, pct = (_decimal(c.get("bid")), _decimal(c.get("pctChange"))) if isinstance(c, dict) else (None, None)
        if valor is None or pct is None or not 0 < valor < 10 ** 9:
            continue
        saida[x] = (curto(valor), "=" if abs(pct) < ESTAVEL else "+" if pct > 0 else "-")
    if not saida:
        raise Erro("a AwesomeAPI não devolveu nenhuma das moedas")
    return saida


class Leitor:
    def __init__(self, moedas, abrir=None):
        self.moedas, self.abrir = moedas, abrir
        self.lido, self.quando, self.proxima, self.erro = {}, 0, 0, None

    def atualizar(self, agora):
        """Consulta se chegou a vez. Devolve as mensagens de falha novas."""
        if agora < self.proxima:
            return []
        try:
            self.lido, self.quando, self.erro = ler(self.moedas, self.abrir), agora, None
            self.proxima = agora + INTERVALO
            return []
        except Erro as e:
            novo, self.erro, self.proxima = str(e) != self.erro, str(e), agora + e.espera
            return [str(e)] if novo else []

    def valores(self, agora, vez):
        """Os 2 campos da moeda da vez. Sem leitura recente vai "--" e nenhuma moeda: nunca um valor inventado."""
        if not self.lido or agora - self.quando > IDADE_MAX:
            return {CAMPO_VALOR: SEM_LEITURA, CAMPO_MOEDA: ""}
        boas = [x for x in self.moedas if x in self.lido]
        x = boas[vez % len(boas)]
        return {CAMPO_VALOR: self.lido[x][0], CAMPO_MOEDA: x.upper() + self.lido[x][1]}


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


def _hora(t):
    return time.strftime("%H:%M:%S", time.localtime(t))


# ---------- comandos ----------

def escolher_moedas(texto):
    lista = [x.strip().lower() for x in texto.split(",") if x.strip()]
    if not lista or len(set(lista)) != len(lista) or set(lista) - set(MOEDAS):
        raise ValueError("--moedas aceita usd, eur e btc, separadas por vírgula")
    return lista


def cmd_ver(args, agora=time.time, abrir=None):
    leitor, t = Leitor(escolher_moedas(args.moedas), abrir), int(agora())
    for m in leitor.atualizar(t):
        print(m)
    for i in range(max(1, len(leitor.lido))):
        print(montar(leitor.valores(t, i), args.ttl))
    return 0 if len(leitor.lido) == len(leitor.moedas) else 1


def cmd_enviar(args, agora=time.time, dormir=time.sleep, abrir=None, abrir_relogio=None):
    host = destino_seguro(args.relogio or os.environ.get("SMALLTV_IP"))
    chave, leitor = chave_do_ambiente(), Leitor(escolher_moedas(args.moedas), abrir)
    ultimo, ultimo_envio, proxima, vez = None, 0, 0, 0
    while True:
        t = int(agora())
        for m in leitor.atualizar(t):
            print(_hora(t), m, flush=True)
        v = leitor.valores(t, vez)
        vez += 1
        if t >= proxima and (v != ultimo or t - ultimo_envio >= args.ttl // 3):
            erro = enviar(host, montar(v, args.ttl), chave, abrir=abrir_relogio)
            if erro:
                if erro.definitiva:
                    proxima = t + ESPERA_RECUSA
                print(_hora(t), "erro:", erro + ("; nova tentativa em 10 min" if erro.definitiva and not args.uma_vez else ""), flush=True)
            else:
                ultimo, ultimo_envio = v, t
                if args.uma_vez:
                    print(_hora(t), "enviado:", v[CAMPO_MOEDA], v[CAMPO_VALOR], flush=True)
        if args.uma_vez:
            return 0 if ultimo is not None and ultimo[CAMPO_VALOR] != SEM_LEITURA else 1
        dormir(args.trocar)


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    v = sub.add_parser("ver", help="consulta agora e mostra o que seria enviado; nada vai ao relógio")
    v.set_defaults(f=cmd_ver)
    e = sub.add_parser("enviar", help="consulta e envia ao relógio")
    e.add_argument("--relogio", help="IP do relógio (ou variável SMALLTV_IP)")
    e.add_argument("--trocar", type=int, default=TROCA_PADRAO, help="segundos de cada moeda na tela (10 a 600, padrão 30)")
    e.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
    e.set_defaults(f=cmd_enviar)
    for s in (v, e):
        s.add_argument("--moedas", default=",".join(MOEDAS), help="quais mostrar, em ordem (padrão usd,eur,btc)")
        s.add_argument("--ttl", type=int, default=TTL_PADRAO, help="segundos de validade no relógio (900 a 86400)")
    args = p.parse_args(argv)
    if not 900 <= args.ttl <= 86400:
        p.error("--ttl vai de 900 a 86400")
    if not 10 <= getattr(args, "trocar", TROCA_PADRAO) <= 600:
        p.error("--trocar vai de 10 a 600")
    try:
        return args.f(args)
    except (ValueError, Erro) as err:
        print("erro:", err, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(principal())
