"""Testes da Cotação (só biblioteca padrão; nenhuma rede de verdade).

Rodar da raiz do repositório:  python -I miniapps/cotacao/test_cotacao.py
"""
import contextlib
import importlib.util
import io
import json
import os
import re
import types
import unittest
import urllib.error
from decimal import Decimal

AQUI = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("cotacao", os.path.join(AQUI, "cotacao.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

CHAVE = "0123456789abcdef0123456789abcdef"
AGORA = 1_794_700_000
BOA = {"USDBRL": {"bid": "5.6487", "pctChange": "0.0602"}, "EURBRL": {"bid": "6.0543", "pctChange": "-0.47"}, "BTCBRL": {"bid": "280171", "pctChange": "0"}}


class Resp(io.BytesIO):
    status = 200


class API:
    def __init__(self, r):
        self.r, self.urls = r, []

    def __call__(self, req, timeout=None):
        self.urls.append(req.full_url)
        if isinstance(self.r, int):
            raise urllib.error.HTTPError(req.full_url, self.r, "erro", {}, io.BytesIO(b""))
        if isinstance(self.r, Exception):
            raise self.r
        return Resp(self.r if isinstance(self.r, bytes) else json.dumps(self.r).encode())


class Cotacao(unittest.TestCase):
    def test_curto(self):
        for v, esperado in (("5.6487", "5,65"), ("0.004", "0,00"), ("99.994", "99,99"), ("99.996", "99"), ("280.9", "280"), ("999.9", "999"),
                            ("1000", "1,00K"), ("9999", "9,99K"), ("99999", "99,9K"), ("280171", "280K"), ("999999", "999K"), ("1023456", "1,02M")):
            self.assertEqual(m.curto(Decimal(v)), esperado, v)
            self.assertLessEqual(len(esperado), 5)

    def test_leitura_e_sinal(self):
        api = API(BOA)
        self.assertEqual(m.ler(["usd", "eur", "btc"], api), {"usd": ("5,65", "+"), "eur": ("6,05", "-"), "btc": ("280K", "=")})
        self.assertEqual(api.urls, ["https://economia.awesomeapi.com.br/json/last/USD-BRL,EUR-BRL,BTC-BRL"])

    def test_moeda_ruim_sai_do_rodizio(self):
        for ruim in (None, {}, {"bid": "0", "pctChange": "1"}, {"bid": "x", "pctChange": "1"}, {"bid": "NaN", "pctChange": "1"}, {"bid": "5"}, {"bid": 5.6, "pctChange": "1"}, {"bid": "-5", "pctChange": "1"}):
            le = m.Leitor(["usd", "eur"], API(dict(BOA, USDBRL=ruim)))
            le.atualizar(AGORA)
            self.assertEqual([le.valores(AGORA, i)["ct_m"] for i in range(3)], ["EUR-"] * 3, ruim)

    def test_falha_nunca_mostra_valor(self):
        for r in (500, 429, 302, urllib.error.URLError(OSError("x")), b"<html>", b"[]", {}, {"status": 404}):
            le = m.Leitor(["usd"], API(r))
            self.assertEqual(len(le.atualizar(AGORA)), 1, r)
            self.assertEqual(le.valores(AGORA, 0), {"ct_v": "--", "ct_m": ""}, r)

    def test_ultima_leitura_vale_uma_hora_e_ritmo(self):
        api = API(BOA)
        le = m.Leitor(["usd"], api)
        for t in range(0, 3600, 30):
            le.atualizar(AGORA + t)
        self.assertEqual(len(api.urls), 6)
        le.abrir, quando = API(500), le.quando
        self.assertEqual(len(le.atualizar(quando + 600)), 1)
        self.assertEqual(le.atualizar(quando + 900), [])
        self.assertEqual(le.valores(quando + 3600, 0)["ct_v"], "5,65")
        self.assertEqual(le.valores(quando + 3601, 0)["ct_v"], "--")

    def test_envio_uma_vez(self):
        ambiente = dict(os.environ)
        self.addCleanup(lambda: (os.environ.clear(), os.environ.update(ambiente)))
        os.environ["SMALLTV_CHAVE"] = CHAVE
        enviados = []

        def relogio(req, timeout=None):
            enviados.append((req.full_url, req.get_header("Authorization"), json.loads(req.data)))
            return Resp(b"ok")

        args = types.SimpleNamespace(relogio="192.168.0.50", ttl=900, uma_vez=True, moedas="btc,usd", trocar=30)
        with contextlib.redirect_stdout(io.StringIO()) as saida:
            self.assertEqual(m.cmd_enviar(args, lambda: AGORA, None, API(BOA), relogio), 0)
            self.assertEqual(m.cmd_enviar(args, lambda: AGORA, None, API(500), relogio), 1)
        self.assertEqual(enviados[0], ("http://192.168.0.50/api/apps/data", "Bearer " + CHAVE, {"ttl": 900, "values": {"ct_v": "280K", "ct_m": "BTC="}}))
        self.assertNotIn(CHAVE, saida.getvalue())

    def test_opcoes(self):
        for ruim in ("", "usd,usd", "ars", "usd;eur"):
            with self.assertRaises(ValueError):
                m.escolher_moedas(ruim)
        for ruim in ("8.8.8.8", "exemplo.com"):
            with self.assertRaises(ValueError):
                m.destino_seguro(ruim)

    def test_pacote_so_le_os_dois_campos(self):
        with open(os.path.join(AQUI, "cotacao.json"), encoding="utf-8") as f:
            texto = f.read()
        self.assertEqual(set(re.findall(r"x\.([a-z0-9_]+)", texto)), {m.CAMPO_VALOR, m.CAMPO_MOEDA})
        self.assertEqual(set(re.findall(r"x\.ct_m=(\w+.)", texto)), {x.upper() + s for x in m.MOEDAS for s in "+-="})


if __name__ == "__main__":
    unittest.main()
