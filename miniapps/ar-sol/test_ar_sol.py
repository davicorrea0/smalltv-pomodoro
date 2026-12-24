"""Testes do ar_sol (só biblioteca padrão; nenhuma rede de verdade).

Rodar da raiz do repositório:  python -I miniapps/ar-sol/test_ar_sol.py
"""
import contextlib
import http.server
import importlib.util
import io
import json
import os
import tempfile
import threading
import types
import unittest
import urllib.error
import urllib.parse

AQUI = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("ar_sol", os.path.join(AQUI, "ar_sol.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

CHAVE = "0123456789abcdef0123456789abcdef"  # chave de escrita do relógio, falsa
AGORA = 1_794_700_000
CONF = {"nome": "Exemplo", "lat": -22.9, "lon": -47.1}


class Resp(io.BytesIO):
    status = 200


class API:
    """Devolve a resposta combinada de cada host e guarda o que foi pedido. Número = código de erro HTTP."""

    def __init__(self, uv=7.4, ar=42, busca=None):
        self.r = {m.HOST_UV: {"current": {"uv_index": uv}} if not isinstance(uv, (dict, urllib.error.URLError)) else uv,
                  m.HOST_AR: {"current": {"us_aqi": ar}} if not isinstance(ar, (dict, urllib.error.URLError)) else ar,
                  m.HOST_BUSCA: busca or {}}
        self.urls = []

    def __call__(self, req, timeout=None):
        self.urls.append(req.full_url)
        r = self.r[urllib.parse.urlsplit(req.full_url).hostname]
        if isinstance(r, urllib.error.URLError):
            raise r
        if "http" in r:
            raise urllib.error.HTTPError(req.full_url, r["http"], "erro", {}, io.BytesIO(b"{}"))
        return Resp(json.dumps(r).encode())


def lido(api, agora=AGORA, estado=None):
    estado = {} if estado is None else estado
    msgs = m.consultar(CONF, estado, agora, api)
    return m.valores(estado, agora), msgs, estado


class Leitura(unittest.TestCase):
    def test_normal(self):
        v, msgs, _ = lido(API())
        self.assertEqual((v, msgs), ({"as_uv": "7", "as_ar": "42"}, []))

    def test_arredonda_como_a_oms(self):
        for bruto, esperado in ((0, "0"), (0.49, "0"), (2.5, "3"), (7.5, "8"), (10.49, "10")):
            self.assertEqual(lido(API(uv=bruto))[0]["as_uv"], esperado, bruto)

    def test_falha_nunca_vira_zero_e_uma_nao_derruba_a_outra(self):
        for ruim in ({"http": 500}, {"http": 429}, {}, {"current": None}, {"current": {"uv_index": None}},
                     {"current": {"uv_index": "7"}}, {"current": {"uv_index": True}}, {"current": {"uv_index": -1}},
                     {"current": {"uv_index": 99}}, urllib.error.URLError(OSError("sem rede"))):
            v, msgs, _ = lido(API(uv=ruim))
            self.assertEqual(v, {"as_uv": "--", "as_ar": "42"}, ruim)
            self.assertEqual(len(msgs), 1, ruim)

    def test_leitura_boa_vale_90_min(self):
        _, _, estado = lido(API())
        fora = API(uv={"http": 500}, ar={"http": 500})
        self.assertEqual(lido(fora, AGORA + m.IDADE_MAX, estado)[0], {"as_uv": "7", "as_ar": "42"})
        self.assertEqual(lido(fora, AGORA + m.IDADE_MAX + 1, estado)[0], {"as_uv": "--", "as_ar": "--"})

    def test_ritmo_das_consultas(self):
        api, estado = API(), {}
        for t in range(0, 3600, 60):
            m.consultar(CONF, estado, AGORA + t, api)
        self.assertEqual(len(api.urls), 8)  # 4 por hora em cada endereço
        api, estado = API(uv={"http": 429}), {}
        for t in range(0, 3600, 60):
            m.consultar(CONF, estado, AGORA + t, api)
        self.assertEqual(sum(m.HOST_UV in u for u in api.urls if "air-quality" not in u), 1)

    def test_mesma_falha_avisa_uma_vez(self):
        estado, api = {}, API(uv={"http": 500})
        self.assertEqual(len(m.consultar(CONF, estado, AGORA, api)), 1)
        self.assertEqual(m.consultar(CONF, estado, AGORA + m.ESPERA_ERRO, api), [])


class Configuracao(unittest.TestCase):
    BUSCA = {"results": [{"name": "Campinas", "admin1": "São Paulo", "country": "Brasil", "latitude": -22.90556, "longitude": -47.06083},
                         {"name": "Campinas", "country": "Peru", "latitude": -5.5, "longitude": -76.2}, {"name": "sem posição"}]}

    def args(self, **k):
        return types.SimpleNamespace(**dict(dict(cidade=None, opcao=1, lat=None, lon=None), **k))

    def rodar(self, api=None, **k):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
            m.cmd_configurar(self.args(**k), api, d)
            return m.ler_config(d)

    def test_cidade_e_opcao(self):
        self.assertEqual(self.rodar(API(busca=self.BUSCA), cidade="Campinas"),
                         {"nome": "Campinas, São Paulo, Brasil", "lat": -22.9, "lon": -47.1})
        self.assertEqual(self.rodar(API(busca=self.BUSCA), cidade="Campinas", opcao=2)["lat"], -5.5)

    def test_posicao_exata_nao_sai_do_pc(self):
        conf = self.rodar(lat="-22.905561", lon="-47.060831")
        self.assertEqual((conf["lat"], conf["lon"]), (-22.9, -47.1))
        api = API()
        m.consultar(conf, {}, AGORA, api)
        for u in api.urls:
            q = urllib.parse.parse_qs(urllib.parse.urlsplit(u).query)
            self.assertEqual((q["latitude"], q["longitude"]), (["-22.9"], ["-47.1"]))

    def test_recusas(self):
        for k in ({}, {"lat": "1"}, {"lat": "91", "lon": "0"}, {"lat": "nan", "lon": "0"}, {"lat": "x", "lon": "0"}):
            with self.assertRaises(ValueError):
                self.rodar(**k)
        with self.assertRaises(ValueError):
            self.rodar(API(busca={}), cidade="Nada")
        with self.assertRaises(ValueError):
            self.rodar(API(busca=self.BUSCA), cidade="Campinas", opcao=3)
        with tempfile.TemporaryDirectory() as d, self.assertRaises(ValueError):
            m.ler_config(d)


class Relogio(unittest.TestCase):
    def setUp(self):
        caso = self
        self.pedidos, self.resposta, self.extra = [], (200, b"ok"), {}

        class H(http.server.BaseHTTPRequestHandler):
            def do_POST(self):
                corpo = self.rfile.read(int(self.headers["Content-Length"]))
                caso.pedidos.append((self.path, dict(self.headers), json.loads(corpo)))
                self.send_response(caso.resposta[0])
                for k, v in caso.extra.items():
                    self.send_header(k, v)
                self.send_header("Content-Length", str(len(caso.resposta[1])))
                self.end_headers()
                self.wfile.write(caso.resposta[1])

            def log_message(self, *a):
                pass

        self.srv = http.server.HTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.host = "127.0.0.1:%d" % self.srv.server_port
        self.addCleanup(self.srv.server_close)
        self.addCleanup(self.srv.shutdown)

    def test_envio(self):
        self.assertIsNone(m.enviar(self.host, m.montar({"as_uv": "7", "as_ar": "42"}), CHAVE))
        caminho, cab, corpo = self.pedidos[0]
        self.assertEqual((caminho, cab["X-Smalltv" if "X-Smalltv" in cab else "X-SmallTV"], cab["Authorization"]),
                         ("/api/apps/data", "1", "Bearer " + CHAVE))
        self.assertEqual(corpo, {"ttl": m.TTL_PADRAO, "values": {"as_uv": "7", "as_ar": "42"}})

    def test_recusas_explicam_e_nao_mostram_a_chave(self):
        for codigo, corpo, trecho, definitiva in ((401, b"", "SMALLTV_CHAVE", True), (403, b"", "painel", True), (404, b"", "firmware", True),
                                                  (429, b"", "espera", True), (400, b"armazem cheio " + CHAVE.encode(), "30 campos", False)):
            self.resposta = (codigo, corpo)
            r = m.enviar(self.host, "{}", CHAVE)
            self.assertIn(trecho, r)
            self.assertNotIn(CHAVE, r)
            self.assertEqual(r.definitiva, definitiva, codigo)

    def test_nao_segue_redirecionamento(self):
        self.resposta, self.extra = (307, b""), {"Location": "http://%s/outro" % self.host}
        self.assertTrue(m.enviar(self.host, "{}", CHAVE).definitiva)
        self.assertEqual(len(self.pedidos), 1)

    def test_so_rede_local(self):
        for ok in ("192.168.0.50", "10.0.0.2", "smalltv.local"):
            self.assertEqual(m.destino_seguro(ok), ok)
        for ruim in ("8.8.8.8", "exemplo.com", "192.168.0.50/x", "", None):
            with self.assertRaises(ValueError):
                m.destino_seguro(ruim)

    def test_ciclo_uma_vez_e_ultimo_sem_segredo(self):
        ambiente = dict(os.environ)
        self.addCleanup(lambda: (os.environ.clear(), os.environ.update(ambiente)))
        os.environ["SMALLTV_CHAVE"] = CHAVE
        enviados = []

        def relogio(req, timeout=None):
            enviados.append(json.loads(req.data))
            return Resp(b"ok")

        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()) as saida:
            m.gravar_atomico(m.caminho_config(d), json.dumps(CONF))
            args = types.SimpleNamespace(relogio="192.168.0.50", ttl=m.TTL_PADRAO, uma_vez=True)
            self.assertEqual(m.cmd_enviar(args, lambda: AGORA, None, API(), relogio, d), 0)
            self.assertEqual(m.cmd_enviar(args, lambda: AGORA, None, API(ar={"http": 500}), relogio, d), 1)
            with open(os.path.join(d, "ultimo.txt"), encoding="utf-8") as f:
                ultimo = f.read()
        self.assertEqual([e["values"] for e in enviados], [{"as_uv": "7", "as_ar": "42"}, {"as_uv": "7", "as_ar": "--"}])
        self.assertNotIn(CHAVE, saida.getvalue() + ultimo)
        self.assertNotIn(CONF["nome"], ultimo)


class Pacote(unittest.TestCase):
    def test_so_os_dois_campos(self):
        with open(os.path.join(AQUI, "ar-sol.json"), encoding="utf-8") as f:
            texto = f.read()
        import re
        self.assertEqual(set(re.findall(r"x\.([a-z0-9_]+)", texto)), {m.CAMPO_UV, m.CAMPO_AR})


if __name__ == "__main__":
    unittest.main()
