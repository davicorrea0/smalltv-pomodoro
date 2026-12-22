"""Testes do social (só biblioteca padrão; nenhuma rede de verdade, nenhuma conta real).

As respostas das APIs vêm de miniapps/social/respostas/*.json (gravadas no formato das respostas oficiais, com contas de
exemplo). O relógio é um servidor HTTP local, em 127.0.0.1.

Rodar da raiz do repositório:  python -I miniapps/social/test_social.py
"""
import contextlib
import http.server
import importlib.util
import io
import json
import os
import stat
import tempfile
import threading
import types
import unittest
import urllib.error
import urllib.parse

AQUI = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("social", os.path.join(AQUI, "social.py"))
so = importlib.util.module_from_spec(spec)
spec.loader.exec_module(so)

CHAVE_YT = "FALSA-chave-do-youtube-para-teste_0123"  # chave do YouTube falsa: nunca pode sair do social.json
CHAVE_RELOGIO = "0123456789abcdef0123456789abcdef"     # chave de escrita do relógio, falsa
AGORA = 1_794_700_000


def resposta(nome):
    with open(os.path.join(AQUI, "respostas", nome + ".json"), encoding="utf-8") as f:
        return json.load(f)


class _Resp:
    def __init__(self, status, headers, corpo):
        self.status, self.headers, self._corpo = status, headers, io.BytesIO(corpo)

    def read(self, n=-1):
        return self._corpo.read(n)

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False


class _Cabecalhos(dict):
    """Como o HTTPMessage do urllib: get sem diferenciar maiúsculas."""

    def get(self, k, padrao=None):
        for chave, valor in self.items():
            if chave.lower() == k.lower():
                return valor
        return padrao


class FalsaAPI:
    """Abre pedidos sem rede: devolve a resposta gravada de cada host e guarda o que foi pedido."""

    def __init__(self, youtube="youtube-ok", github="github-ok", falhar=None):
        self.por_host = {so.HOST_YOUTUBE: youtube, so.HOST_GITHUB: github}
        self.falhar = falhar or set()
        self.pedidos = []

    def __call__(self, req, timeout=None):
        host = urllib.parse.urlsplit(req.full_url).hostname
        self.pedidos.append({"url": req.full_url, "host": host, "cabecalhos": dict(req.header_items())})
        if host in self.falhar:
            raise urllib.error.URLError(OSError("sem rede"))
        r = resposta(self.por_host[host])
        corpo = json.dumps(r["body"]).encode("utf-8")
        hdr = _Cabecalhos(r["headers"])
        if r["status"] != 200:
            raise urllib.error.HTTPError(req.full_url, r["status"], "erro", hdr, io.BytesIO(corpo))
        return _Resp(200, hdr, corpo)


def conf_completa(**extra):
    c = {"decimal": ",", "youtube": {"canal": "@exemplo", "chave": CHAVE_YT}, "github": {"usuario": "octo-exemplo"}}
    c.update(extra)
    return c


class Formato(unittest.TestCase):
    def test_curto(self):
        casos = {0: "0", 7: "7", 987: "987", 9999: "9999", 10000: "10,0K", 12400: "12,4K", 12499: "12,4K",
                 99999: "99,9K", 100000: "100K", 999999: "999K", 1000000: "1,00M", 1234567: "1,23M", 12345678: "12,3M",
                 123456789: "123M", 999999999: "999M", 1230000000: "1,23B"}
        for n, esperado in casos.items():
            self.assertEqual(so.curto(n), esperado, n)
        self.assertEqual(so.curto(12400, "."), "12.4K")

    def test_nunca_arredonda_para_cima(self):
        for n in (19999, 199999, 1999999, 9999999):
            texto = so.curto(n)
            self.assertFalse(texto.startswith("2") or texto.startswith("10"), (n, texto))

    def test_cabe_na_tela(self):
        """Todo número possível tem até 5 caracteres (pixel 6 = 36 px por letra: 180 px, dentro dos 216 úteis)."""
        n = 1
        while n < 10 ** 12:
            for k in (n - 1, n, n * 5 - 1, n * 9 + n - 1):
                if k >= 0:
                    self.assertLessEqual(len(so.curto(k)), 5, k)
            n *= 10

    def test_valores_sem_leitura_nunca_e_zero(self):
        estado = {"youtube": {"valor": None, "quando": 0}}
        self.assertEqual(so.valores("youtube", estado, AGORA), {"so_n": "--", "so_r": "yt"})
        estado = {"github": {"valor": 0, "quando": AGORA}}
        self.assertEqual(so.valores("github", estado, AGORA), {"so_n": "0", "so_r": "gh"})  # zero de verdade é zero

    def test_leitura_velha_vira_traco(self):
        estado = {"github": {"valor": 987, "quando": AGORA - so.IDADE_MAX}}
        self.assertEqual(so.valores("github", estado, AGORA)["so_n"], "987")
        self.assertEqual(so.valores("github", estado, AGORA + 1)["so_n"], "--")

    def test_dois_campos_apenas(self):
        """O armazém de 30 campos é dividido: casa 12 + música 5 + Uso de IA 11 = 28. O Social cabe com 2."""
        corpo = json.loads(so.montar(so.valores("youtube", {"youtube": {"valor": 1, "quando": AGORA}}, AGORA)))
        self.assertEqual(sorted(corpo["values"]), ["so_n", "so_r"])
        self.assertEqual(corpo["ttl"], so.TTL_PADRAO)


class YouTube(unittest.TestCase):
    def ler(self, gravada, canal="@exemplo"):
        api = FalsaAPI(youtube=gravada)
        return so.ler_youtube({"canal": canal, "chave": CHAVE_YT}, abrir=api), api

    def test_ok(self):
        lido, api = self.ler("youtube-ok")
        self.assertEqual(lido.valor, 12400)
        self.assertIsNone(lido.erro)
        q = urllib.parse.parse_qs(urllib.parse.urlsplit(api.pedidos[0]["url"]).query)
        self.assertEqual(q, {"part": ["statistics"], "forHandle": ["@exemplo"]})

    def test_handle_sem_arroba_e_id(self):
        _, api = self.ler("youtube-ok", canal="exemplo")
        self.assertIn("forHandle=%40exemplo", api.pedidos[0]["url"])
        _, api = self.ler("youtube-ok", canal="UCexemploexemploexemplo0")
        self.assertIn("id=UCexemploexemploexemplo0", api.pedidos[0]["url"])
        self.assertNotIn("forHandle", api.pedidos[0]["url"])

    def test_chave_so_no_cabecalho_e_so_para_o_google(self):
        _, api = self.ler("youtube-ok")
        p = api.pedidos[0]
        self.assertEqual(p["host"], "www.googleapis.com")
        self.assertTrue(p["url"].startswith("https://"))
        self.assertNotIn(CHAVE_YT, p["url"])
        self.assertNotIn("key=", p["url"])
        self.assertEqual({k.lower(): v for k, v in p["cabecalhos"].items()}["x-goog-api-key"], CHAVE_YT)

    def test_inscritos_escondidos_nao_viram_zero(self):
        lido, _ = self.ler("youtube-oculto")
        self.assertIsNone(lido.valor)
        self.assertIn("esconde", lido.erro)

    def test_canal_inexistente(self):
        lido, _ = self.ler("youtube-vazio")
        self.assertIsNone(lido.valor)
        self.assertIn("não encontrado", lido.erro)
        self.assertEqual(lido.espera, so.ESPERA_DEFINITIVA)

    def test_cota_esgotada(self):
        lido, _ = self.ler("youtube-cota")
        self.assertIsNone(lido.valor)
        self.assertIn("cota", lido.erro)
        self.assertEqual(lido.espera, so.ESPERA_DEFINITIVA)

    def test_chave_invalida_sem_repetir_a_chave(self):
        lido, _ = self.ler("youtube-chave-invalida")
        self.assertIsNone(lido.valor)
        self.assertIn("chave", lido.erro)
        self.assertNotIn(CHAVE_YT, lido.erro)

    def test_sem_rede(self):
        api = FalsaAPI(falhar={so.HOST_YOUTUBE})
        lido = so.ler_youtube({"canal": "@exemplo", "chave": CHAVE_YT}, abrir=api)
        self.assertIsNone(lido.valor)
        self.assertIn("sem resposta", lido.erro)
        self.assertNotIn(CHAVE_YT, lido.erro)

    def test_host_errado_nao_recebe_a_chave(self):
        api = FalsaAPI()
        with self.assertRaises(ValueError):
            so._get_json("https://exemplo.invalid/youtube/v3/channels", {"x-goog-api-key": CHAVE_YT}, so.HOST_YOUTUBE, api)
        with self.assertRaises(ValueError):
            so._get_json("http://www.googleapis.com/youtube/v3/channels", {"x-goog-api-key": CHAVE_YT}, so.HOST_YOUTUBE, api)
        self.assertEqual(api.pedidos, [])

    def test_redirecionamento_nao_e_seguido(self):
        h = so._SemRedirecionar()
        self.assertIsNone(h.redirect_request(None, None, 302, "Found", {}, "https://outro.invalid/"))


class GitHub(unittest.TestCase):
    def test_ok_com_cabecalhos(self):
        api = FalsaAPI()
        lido = so.ler_github({"usuario": "octo-exemplo"}, abrir=api, agora=AGORA)
        self.assertEqual(lido.valor, 987)
        p = api.pedidos[0]
        self.assertEqual(p["url"], "https://api.github.com/users/octo-exemplo")
        cab = {k.lower(): v for k, v in p["cabecalhos"].items()}
        self.assertEqual(cab["user-agent"], so.AGENTE)
        self.assertEqual(cab["accept"], "application/vnd.github+json")
        self.assertNotIn("authorization", cab)

    def test_limite_espera_o_reinicio(self):
        api = FalsaAPI(github="github-limite")
        lido = so.ler_github({"usuario": "octo-exemplo"}, abrir=api, agora=AGORA)
        self.assertIsNone(lido.valor)
        self.assertIn("60 consultas", lido.erro)
        self.assertEqual(lido.espera, 1794701200 - AGORA + 5)

    def test_usuario_inexistente(self):
        lido = so.ler_github({"usuario": "octo-exemplo"}, abrir=FalsaAPI(github="github-404"), agora=AGORA)
        self.assertIsNone(lido.valor)
        self.assertIn("não encontrado", lido.erro)


class Configuracao(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.pasta = self.tmp.name

    def tearDown(self):
        self.tmp.cleanup()

    def args(self, **kw):
        base = dict(youtube=None, github=None, trocar_chave=False, sem_youtube=False, sem_github=False, decimal=None)
        base.update(kw)
        return types.SimpleNamespace(**base)

    def test_configurar_grava_atomico_e_nao_imprime_a_chave(self):
        saida = io.StringIO()
        with contextlib.redirect_stdout(saida):
            so.cmd_configurar(self.args(youtube="@exemplo", github="octo-exemplo"), perguntar_segredo=lambda _: CHAVE_YT,
                              pasta=self.pasta)
        self.assertNotIn(CHAVE_YT, saida.getvalue())
        conf = so.ler_config(self.pasta)
        self.assertEqual(conf["youtube"], {"canal": "@exemplo", "chave": CHAVE_YT})
        self.assertEqual(conf["github"], {"usuario": "octo-exemplo"})
        self.assertEqual(sorted(os.listdir(self.pasta)), ["social.json"])  # nenhum temporário sobrou
        if os.name != "nt":
            self.assertEqual(stat.S_IMODE(os.stat(so.caminho_config(self.pasta)).st_mode) & 0o077, 0)

    def test_reconfigurar_mantem_a_chave(self):
        with contextlib.redirect_stdout(io.StringIO()):
            so.cmd_configurar(self.args(youtube="@exemplo"), perguntar_segredo=lambda _: CHAVE_YT, pasta=self.pasta)
            so.cmd_configurar(self.args(youtube="@outro"), perguntar_segredo=lambda _: self.fail("pediu de novo"),
                              pasta=self.pasta)
        self.assertEqual(so.ler_config(self.pasta)["youtube"]["chave"], CHAVE_YT)

    def test_chave_ruim_nao_e_gravada_nem_repetida(self):
        with self.assertRaises(ValueError) as ctx, contextlib.redirect_stdout(io.StringIO()):
            so.cmd_configurar(self.args(youtube="@exemplo"), perguntar_segredo=lambda _: "curta demais", pasta=self.pasta)
        self.assertNotIn("curta demais", str(ctx.exception))
        self.assertFalse(os.path.exists(so.caminho_config(self.pasta)))

    def test_falha_no_meio_nao_estraga_o_arquivo(self):
        caminho = so.caminho_config(self.pasta)
        so.gravar_atomico(caminho, "antigo\n")
        original = so.os.replace
        so.os.replace = lambda *a: (_ for _ in ()).throw(OSError("queda"))
        try:
            with self.assertRaises(OSError):
                so.gravar_atomico(caminho, "novo\n")
        finally:
            so.os.replace = original
        with open(caminho, encoding="utf-8") as f:
            self.assertEqual(f.read(), "antigo\n")
        self.assertEqual(os.listdir(self.pasta), ["social.json"])

    def test_social_json_fora_do_repositorio(self):
        os.environ.pop("SOCIAL_DIR", None)
        repo = os.path.dirname(os.path.dirname(AQUI))
        self.assertFalse(os.path.abspath(so.pasta_estado()).startswith(os.path.abspath(repo)))

    def test_gitignore_nao_precisa(self):
        """Nada do miniapp grava dentro da pasta do repositório."""
        self.assertNotIn("social.json", os.listdir(AQUI))


class _Relogio:
    """Servidor HTTP local que faz papel do relógio e guarda cada POST (cabeçalhos e corpo)."""

    def __init__(self, codigo=200, resposta=b"{}"):
        recebidos = self.recebidos = []

        class H(http.server.BaseHTTPRequestHandler):
            def do_POST(self):
                n = int(self.headers.get("Content-Length") or 0)
                recebidos.append({"caminho": self.path, "cabecalhos": dict(self.headers), "corpo": self.rfile.read(n).decode()})
                self.send_response(codigo)
                self.send_header("Content-Length", str(len(resposta)))
                self.end_headers()
                self.wfile.write(resposta)

            def log_message(self, *a):
                pass

        self.srv = http.server.HTTPServer(("127.0.0.1", 0), H)
        self.host = "127.0.0.1:%d" % self.srv.server_port
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()

    def fechar(self):
        self.srv.shutdown()
        self.srv.server_close()


class Envio(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.pasta = self.tmp.name
        so.gravar_atomico(so.caminho_config(self.pasta), json.dumps(conf_completa()))
        os.environ["SMALLTV_CHAVE"] = CHAVE_RELOGIO
        self.relogio = _Relogio()
        # destino_seguro exige IP sem porta; o servidor de teste usa porta alta, então os testes chamam com ela à parte
        self._destino = so.destino_seguro
        so.destino_seguro = lambda t: t

    def tearDown(self):
        so.destino_seguro = self._destino
        self.relogio.fechar()
        os.environ.pop("SMALLTV_CHAVE", None)
        self.tmp.cleanup()

    def args(self, **kw):
        base = dict(relogio=self.relogio.host, rede=None, trocar=30, ttl=so.TTL_PADRAO, uma_vez=True)
        base.update(kw)
        return types.SimpleNamespace(**base)

    def rodar(self, api, **kw):
        saida, erro = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(saida), contextlib.redirect_stderr(erro):
            r = so.cmd_enviar(self.args(**kw), agora=lambda: AGORA, abrir=api, pasta=self.pasta)
        return r, saida.getvalue() + erro.getvalue()

    def ultimo_txt(self):
        with open(os.path.join(self.pasta, "ultimo.txt"), encoding="utf-8") as f:
            return f.read()

    def test_chave_do_youtube_nao_sai_em_lugar_nenhum(self):
        """Regra 1: a chave falsa não aparece no stdout/stderr, no log, nem no que chega ao relógio."""
        for gravada in ("youtube-ok", "youtube-chave-invalida", "youtube-cota", "youtube-oculto"):
            self.relogio.recebidos.clear()
            api = FalsaAPI(youtube=gravada)
            r, impresso = self.rodar(api, rede="youtube")
            self.assertNotIn(CHAVE_YT, impresso, gravada)
            self.assertNotIn(CHAVE_YT, self.ultimo_txt(), gravada)
            self.assertEqual(len(self.relogio.recebidos), 1, gravada)
            post = self.relogio.recebidos[0]
            self.assertNotIn(CHAVE_YT, post["corpo"], gravada)
            self.assertNotIn(CHAVE_YT, json.dumps(post["cabecalhos"]), gravada)
            self.assertNotIn(CHAVE_RELOGIO, impresso + self.ultimo_txt(), gravada)
            # a chave do YouTube só foi a www.googleapis.com
            for p in api.pedidos:
                if CHAVE_YT in json.dumps(p):
                    self.assertEqual(p["host"], "www.googleapis.com")

    def test_corpo_do_post(self):
        r, _ = self.rodar(FalsaAPI(), rede="youtube")
        self.assertEqual(r, 0)
        post = self.relogio.recebidos[0]
        self.assertEqual(post["caminho"], "/api/apps/data")
        self.assertEqual(post["cabecalhos"]["Authorization"], "Bearer " + CHAVE_RELOGIO)
        self.assertEqual(json.loads(post["corpo"]), {"ttl": 900, "values": {"so_n": "12,4K", "so_r": "yt"}})

    def test_github_sem_rede_manda_traco_e_nao_zero(self):
        r, impresso = self.rodar(FalsaAPI(falhar={so.HOST_GITHUB}), rede="github")
        self.assertEqual(r, 1)
        self.assertEqual(json.loads(self.relogio.recebidos[0]["corpo"])["values"], {"so_n": "--", "so_r": "gh"})
        self.assertIn("GitHub sem resposta", impresso)
        self.assertIn("sem leitura", self.ultimo_txt())

    def test_log_sem_numero(self):
        self.rodar(FalsaAPI(), rede="github")
        linha = self.ultimo_txt()
        self.assertIn("enviado so_n,so_r", linha)
        self.assertNotIn("987", linha)

    def test_relogio_recusa_chave(self):
        self.relogio.fechar()
        self.relogio = _Relogio(codigo=401)
        r, impresso = self.rodar(FalsaAPI(), rede="github")
        self.assertEqual(r, 1)
        self.assertIn("401", impresso)
        self.assertNotIn(CHAVE_RELOGIO, impresso)

    def test_armazem_cheio_explica(self):
        self.relogio.fechar()
        self.relogio = _Relogio(codigo=400, resposta=b'{"erro":"armazem cheio: espere campos vencerem"}')
        _, impresso = self.rodar(FalsaAPI(), rede="github")
        self.assertIn("30 campos", impresso)

    def test_laco_alterna_as_redes_e_consulta_a_cada_5_min(self):
        relogio_t = [AGORA]
        api = FalsaAPI()

        def dormir(s):
            relogio_t[0] += s
            if relogio_t[0] >= AGORA + 600:
                raise KeyboardInterrupt

        with contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(KeyboardInterrupt):
                so.cmd_enviar(self.args(uma_vez=False), agora=lambda: relogio_t[0], dormir=dormir, abrir=api, pasta=self.pasta)
        redes = [json.loads(p["corpo"])["values"]["so_r"] for p in self.relogio.recebidos]
        self.assertEqual(redes[:4], ["yt", "gh", "yt", "gh"])
        self.assertEqual(len(redes), 20)  # 600 s / 30 s
        hosts = [p["host"] for p in api.pedidos]
        self.assertEqual(hosts.count(so.HOST_YOUTUBE), 2)  # t=0 e t=300
        self.assertEqual(hosts.count(so.HOST_GITHUB), 2)


class Ver(unittest.TestCase):
    def test_avisa_zero_do_github(self):
        with tempfile.TemporaryDirectory() as pasta:
            so.gravar_atomico(so.caminho_config(pasta), json.dumps({"github": {"usuario": "octo-exemplo"}}))
            api = FalsaAPI()
            original = resposta
            zero = original("github-ok")
            zero["body"]["followers"] = 0
            globals()["resposta"] = lambda nome: zero if nome == "github-ok" else original(nome)
            try:
                saida = io.StringIO()
                with contextlib.redirect_stdout(saida):
                    r = so.cmd_ver(types.SimpleNamespace(ttl=so.TTL_PADRAO), agora=lambda: AGORA, abrir=api, pasta=pasta)
            finally:
                globals()["resposta"] = original
        self.assertEqual(r, 0)
        self.assertIn('"so_n":"0"', saida.getvalue())
        self.assertIn("perfil privado", saida.getvalue())


class Destino(unittest.TestCase):
    def test_so_rede_local(self):
        for ok in ("192.168.0.50", "10.0.0.2", "127.0.0.1", "smalltv.local"):
            self.assertEqual(so.destino_seguro(ok), ok)
        for ruim in ("8.8.8.8", "exemplo.com", "", "192.168.0.50:80", "http://192.168.0.50"):
            with self.assertRaises(ValueError):
                so.destino_seguro(ruim)

    def test_chave_do_relogio_validada_sem_eco(self):
        os.environ["SMALLTV_CHAVE"] = "senha-do-painel"
        try:
            with self.assertRaises(ValueError) as ctx:
                so.chave_do_ambiente()
            self.assertNotIn("senha-do-painel", str(ctx.exception))
        finally:
            os.environ.pop("SMALLTV_CHAVE", None)


class Respostas(unittest.TestCase):
    def test_gravadas_sem_conta_real(self):
        """As respostas gravadas usam só contas de exemplo e endereço de documentação (203.0.113.0/24)."""
        for nome in os.listdir(os.path.join(AQUI, "respostas")):
            with open(os.path.join(AQUI, "respostas", nome), encoding="utf-8") as f:
                texto = f.read()
            json.loads(texto)
            for proibido in ("davicorrea0", "AIza"):
                self.assertNotIn(proibido, texto, nome)


if __name__ == "__main__":
    unittest.main()
