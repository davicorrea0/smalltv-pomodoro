"""Testes do tomatepc (biblioteca padrao apenas; nenhum segredo real sai da maquina).

Rodar da raiz do repositorio:
  python -I miniapps/tomatepc/test_tomatepc.py
"""
import base64
import http.server
import json
import os
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request

AQUI = os.path.dirname(os.path.abspath(__file__))
if AQUI not in sys.path:
    sys.path.insert(0, AQUI)

import cliente_relogio as cli
import motor_estado as me
import sensores_win as sw
import tomatepc as tp
import tray_win as tw

CHAVE_FALSA = "0123456789abcdef0123456789abcdef"
SENHA_FALSA = "segredo-painel-teste"
SEGREDO_JANELA = "CONFIDENCIAL-CLIENTE-XYZ"


def cfg_base():
    return tp.carregar_config(tempfile.gettempdir())


class TestPrivacidadeESeguranca(unittest.TestCase):
    def test_sem_referencias_a_arquivos_de_login(self):
        proibidos = ("auth.json", ".credentials.json", "api.anthropic.com", "chatgpt.com", "keychain")
        for nome in ("cliente_relogio.py", "motor_estado.py", "sensores_win.py", "tray_win.py", "tomatepc.py"):
            with open(os.path.join(AQUI, nome), "r", encoding="utf-8") as f:
                txt = f.read().lower()
            for p in proibidos:
                self.assertNotIn(p, txt, (nome, p))

    def test_destino_seguro(self):
        for bom in ("192.168.1.50", "10.0.0.5", "172.16.0.10", "127.0.0.1", "smalltv.local", "smalltv-2.local"):
            self.assertEqual(cli.destino_seguro(bom), bom)
        for ruim in ("", "8.8.8.8", "1.1.1.1", "example.com", "smalltv.local.evil.com", "http://192.168.1.50"):
            with self.assertRaises(ValueError, msg=ruim):
                cli.destino_seguro(ruim)

    def test_texto_tela_limpa_acentos_e_corta_em_16(self):
        self.assertEqual(me.texto_tela("Atenção: Build OK!"), "ATENCAO: BUILD O")
        self.assertEqual(me.texto_tela("  YouTube — Vídeo secreto?token=abc  "), "YOUTUBE VIDEO SE")
        s = me.texto_tela("ação é ótima 1234567890")
        self.assertLessEqual(len(s.encode("ascii")), 16)

    def test_sem_proxy_e_sem_redirect(self):
        chamadas = []

        class TrapHandler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_POST(self):
                chamadas.append((self.path, self.headers.get("Authorization")))
                self.send_response(200)
                self.end_headers()

            def do_GET(self):
                chamadas.append(("GET", self.path, self.headers.get("Authorization")))
                self.send_response(200)
                self.end_headers()

        class RedirHandler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_POST(self):
                self.send_response(302)
                self.send_header("Location", "http://127.0.0.1:%d/vazou" % srv_trap.server_port)
                self.end_headers()

        srv_trap = http.server.ThreadingHTTPServer(("127.0.0.1", 0), TrapHandler)
        srv_redir = http.server.ThreadingHTTPServer(("127.0.0.1", 0), RedirHandler)
        threading.Thread(target=srv_trap.serve_forever, daemon=True).start()
        threading.Thread(target=srv_redir.serve_forever, daemon=True).start()

        ant_http = os.environ.get("HTTP_PROXY")
        ant_https = os.environ.get("HTTPS_PROXY")
        try:
            os.environ["HTTP_PROXY"] = "http://127.0.0.1:%d" % srv_trap.server_port
            os.environ["HTTPS_PROXY"] = "http://127.0.0.1:%d" % srv_trap.server_port
            c = cli.ClienteRelogio("127.0.0.1:%d" % srv_redir.server_port if False else "127.0.0.1", CHAVE_FALSA)
            # Testamos apontando direto para srv_redir trocando o host na URL via opener
            req = urllib.request.Request("http://127.0.0.1:%d/api/apps/data" % srv_redir.server_port, data=b"{}", method="POST")
            req.add_header("Authorization", "Bearer " + CHAVE_FALSA)
            with self.assertRaises(urllib.error.HTTPError) as ctx:
                cli._ABRIR.open(req, timeout=2)
            self.assertEqual(ctx.exception.code, 302)
            self.assertEqual(chamadas, [])
        finally:
            if ant_http is None:
                os.environ.pop("HTTP_PROXY", None)
            else:
                os.environ["HTTP_PROXY"] = ant_http
            if ant_https is None:
                os.environ.pop("HTTPS_PROXY", None)
            else:
                os.environ["HTTPS_PROXY"] = ant_https
            srv_trap.shutdown()
            srv_trap.server_close()
            srv_redir.shutdown()
            srv_redir.server_close()

    def test_backoff_chave_separado_do_painel(self):
        t = [1000.0]
        c = cli.ClienteRelogio("127.0.0.1", CHAVE_FALSA, SENHA_FALSA, agora=lambda: t[0])
        err_chave = cli._tratar_http(urllib.error.HTTPError("http://127.0.0.1", 401, "No", {}, None), CHAVE_FALSA, "apps")
        self.assertTrue(err_chave.definitiva)
        c._proxima_chave = t[0] + cli.ESPERA_RECUSA
        self.assertTrue(c.em_espera_chave())
        self.assertFalse(c.em_espera_painel())
        rec = c.enviar_dados({"pc_st": "OK", "pc_tit": "PC", "pc_sub": "OK", "pc_pct": 10})
        self.assertIn("backoff", rec)
        t[0] += cli.ESPERA_RECUSA + 1
        self.assertFalse(c.em_espera_chave())


class TestMotorEstado(unittest.TestCase):
    def test_histerese_foco_e_distracao_so_no_trabalho(self):
        cfg = cfg_base()
        m = me.MotorEstado(cfg)
        work = me.EstadoPomodoro(phase="work", running=True, remaining_ms=600_000, total_ms=1_500_000)

        # Primeiro segundo no VS Code -> ainda OK ate completar foco_s (3 s)
        r0 = m.atualizar(me.AmostraPc(agora=0, exe="code.exe", titulo=SEGREDO_JANELA, cpu_pct=15, ram_pct=40), work)
        self.assertEqual(r0.valores["pc_st"], "FOCO")  # work+running ja indica foco
        # Em idle, foco precisa de 3 s de histerese
        m2 = me.MotorEstado(cfg)
        idle = me.EstadoPomodoro(phase="idle", running=False)
        r1 = m2.atualizar(me.AmostraPc(agora=10, exe="code.exe", cpu_pct=12), idle)
        self.assertEqual(r1.valores["pc_st"], "OK")
        r2 = m2.atualizar(me.AmostraPc(agora=14, exe="code.exe", cpu_pct=12), idle)
        self.assertEqual(r2.valores["pc_st"], "FOCO")
        self.assertEqual(r2.valores["pc_tit"], "VS CODE")

        # Distracao no YouTube durante work+running espera distracao_s (5 s)
        m3 = me.MotorEstado(cfg)
        self.assertNotEqual(
            m3.atualizar(me.AmostraPc(agora=0, exe="chrome.exe", titulo="YouTube - Tutorial"), work).valores["pc_st"],
            "DISTR",
        )
        r_d = m3.atualizar(me.AmostraPc(agora=6, exe="chrome.exe", titulo="YouTube - Tutorial"), work)
        self.assertEqual(r_d.valores["pc_st"], "DISTR")
        self.assertEqual(r_d.valores["pc_tit"], "YOUTUBE")

        # Na pausa, YouTube NAO da bronca
        pausa = me.EstadoPomodoro(phase="short", running=True, remaining_ms=120_000, total_ms=300_000)
        r_p = m3.atualizar(me.AmostraPc(agora=12, exe="chrome.exe", titulo="YouTube - Musica"), pausa)
        self.assertNotEqual(r_p.valores["pc_st"], "DISTR")

    def test_prioridade_e_call_imediata(self):
        cfg = cfg_base()
        m = me.MotorEstado(cfg)
        work = me.EstadoPomodoro(phase="work", running=True, remaining_ms=500_000, total_ms=1_500_000)

        # Call por mic ativo vence foco, musica e distracao imediatamente
        r = m.atualizar(
            me.AmostraPc(
                agora=10,
                exe="chrome.exe",
                titulo="YouTube",
                mic_ativo=True,
                call_app="teams.exe",
                midia_tocando=True,
                midia_titulo="Musica",
                cpu_pct=95,
            ),
            work,
        )
        self.assertEqual(r.valores["pc_st"], "CALL")
        self.assertEqual(r.valores["pc_tit"], "TEAMS")

        # Evento manual IA vence ate CALL
        m.definir_evento("IA", "CLAUDE CODE", "ESPERANDO VOCE", duracao_s=10, agora=11)
        r_ia = m.atualizar(me.AmostraPc(agora=12, mic_ativo=True, call_app="teams.exe"), work)
        self.assertEqual(r_ia.valores["pc_st"], "IA")
        self.assertEqual(r_ia.valores["pc_tit"], "CLAUDE CODE")
        # Depois de vencer a duracao, volta para CALL
        r_pos = m.atualizar(me.AmostraPc(agora=22, mic_ativo=True, call_app="teams.exe"), work)
        self.assertEqual(r_pos.valores["pc_st"], "CALL")

    def test_afk_autopause_e_retomada(self):
        cfg = cfg_base()
        cfg["auto_pausar_afk"] = True
        cfg["auto_retomar_afk"] = False
        m = me.MotorEstado(cfg)
        work_run = me.EstadoPomodoro(phase="work", running=True, remaining_ms=500_000, total_ms=1_500_000)
        work_pausa = me.EstadoPomodoro(phase="work", running=False, remaining_ms=500_000, total_ms=1_500_000)

        r_afk = m.atualizar(me.AmostraPc(agora=10, idle_s=200), work_run)
        self.assertEqual(r_afk.valores["pc_st"], "AFK")
        self.assertEqual(r_afk.acao_pomo, "pause")

        r_volta = m.atualizar(me.AmostraPc(agora=20, idle_s=1, exe="code.exe"), work_pausa)
        self.assertEqual(r_volta.acao_pomo, "")

        # Com auto_retomar_afk = True, volta envia "start"
        cfg["auto_retomar_afk"] = True
        m2 = me.MotorEstado(cfg)
        self.assertEqual(m2.atualizar(me.AmostraPc(agora=10, idle_s=200), work_run).acao_pomo, "pause")
        self.assertEqual(m2.atualizar(me.AmostraPc(agora=20, idle_s=1, exe="code.exe"), work_pausa).acao_pomo, "start")

    def test_quente_e_musica_toast(self):
        cfg = cfg_base()
        m = me.MotorEstado(cfg)
        work = me.EstadoPomodoro(phase="work", running=True, remaining_ms=500_000, total_ms=1_500_000)

        # Carga alta precisa durar quente_s (6 s)
        m.atualizar(me.AmostraPc(agora=0, exe="code.exe", cpu_pct=92, gpu_pct=95), work)
        r = m.atualizar(me.AmostraPc(agora=7, exe="code.exe", cpu_pct=92, gpu_pct=95), work)
        self.assertEqual(r.valores["pc_st"], "QUENTE")
        self.assertEqual(r.valores["pc_pct"], 95)

        # Troca de faixa durante foco mostra MUSICA por musica_destaque_s (15 s) e volta a FOCO
        m2 = me.MotorEstado(cfg)
        m2.atualizar(me.AmostraPc(agora=0, exe="code.exe"), work)
        m2.atualizar(me.AmostraPc(agora=4, exe="code.exe"), work)
        r_m = m2.atualizar(
            me.AmostraPc(agora=5, exe="code.exe", midia_tocando=True, midia_titulo="Time", midia_artista="Pink Floyd"),
            work,
        )
        self.assertEqual(r_m.valores["pc_st"], "MUSICA")
        self.assertEqual(r_m.valores["pc_tit"], "TIME")
        r_f = m2.atualizar(
            me.AmostraPc(agora=22, exe="code.exe", midia_tocando=True, midia_titulo="Time", midia_artista="Pink Floyd"),
            work,
        )
        self.assertEqual(r_f.valores["pc_st"], "FOCO")

    def test_campos_sempre_cabem_no_contrato_do_relogio(self):
        cfg = cfg_base()
        m = me.MotorEstado(cfg)
        for st_name in ("IA", "FESTA"):
            m.definir_evento(st_name, "Titulo muito longo cheio de acentuação e símbolos", "Subtítulo enorme", 10, agora=0)
            res = m.atualizar(me.AmostraPc(agora=1), me.EstadoPomodoro())
            self.assertEqual(sorted(res.valores), ["pc_pct", "pc_st", "pc_sub", "pc_tit"])
            for k, v in res.valores.items():
                self.assertRegex(k, r"^[a-z0-9_]{1,8}$")
                if isinstance(v, str):
                    self.assertLessEqual(len(v.encode("utf-8")), 24)
            corpo = json.dumps({"ttl": 120, "values": res.valores}, separators=(",", ":"))
            self.assertLessEqual(len(corpo.encode("utf-8")), 768)


class TestIntegracaoRelogioEEventos(unittest.TestCase):
    def test_servico_envia_dados_lida_estado_e_trata_show_409(self):
        recebidos = {"data": [], "show": [], "cmd": []}
        auth_basic = "Basic " + base64.b64encode(("admin:" + SENHA_FALSA).encode()).decode()

        class MockClock(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                if self.path == "/api/state":
                    if self.headers.get("Authorization") != auth_basic:
                        self.send_response(401)
                        self.end_headers()
                        return
                    self.send_response(200)
                    self.send_header("Content-Type", "application/json")
                    self.end_headers()
                    self.wfile.write(b'{"phase":"idle","running":false,"remaining":0,"total":0}')
                else:
                    self.send_response(404)
                    self.end_headers()

            def do_POST(self):
                if self.headers.get("X-SmallTV") != "1":
                    self.send_response(403)
                    self.end_headers()
                    return
                n = int(self.headers.get("Content-Length") or 0)
                body = self.rfile.read(n).decode("utf-8")
                if self.path in ("/api/apps/data", "/api/apps/show"):
                    if self.headers.get("Authorization") != "Bearer " + CHAVE_FALSA:
                        self.send_response(401)
                        self.end_headers()
                        return
                if self.path == "/api/apps/data":
                    recebidos["data"].append(json.loads(body))
                    self.send_response(200)
                    self.end_headers()
                    self.wfile.write(b'{"ok":true}')
                elif self.path == "/api/apps/show":
                    recebidos["show"].append(json.loads(body))
                    self.send_response(409)  # ocupado: deve ser tratado sem erro critico
                    self.end_headers()
                elif self.path == "/api/cmd":
                    if self.headers.get("Authorization") != auth_basic:
                        self.send_response(401)
                        self.end_headers()
                        return
                    recebidos["cmd"].append(body)
                    self.send_response(200)
                    self.end_headers()
                    self.wfile.write(b'{"phase":"work","running":true}')

        srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), MockClock)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        with tempfile.TemporaryDirectory() as d:
            ant_dir = os.environ.get("TOMATEPC_DIR")
            os.environ["TOMATEPC_DIR"] = d
            try:
                cfg = cfg_base()
                serv = tp.ServicoTomatePc("127.0.0.1", CHAVE_FALSA, SENHA_FALSA, cfg, pasta=d, com_smtc=False)
                # Redireciona o opener do teste para a porta do MockClock via monkeypatch local
                orig_abrir = cli._ABRIR

                class RedirPorta:
                    def open(self, req, timeout=5):
                        url = req.full_url.replace("http://127.0.0.1/", "http://127.0.0.1:%d/" % srv.server_port)
                        r2 = urllib.request.Request(url, data=req.data, headers=dict(req.header_items()), method=req.get_method())
                        return orig_abrir.open(r2, timeout=timeout)

                cli._ABRIR = RedirPorta()
                try:
                    serv.amostrar_pc = lambda: me.AmostraPc(agora=time.monotonic(), exe="code.exe", titulo=SEGREDO_JANELA, cpu_pct=25, ram_pct=50)
                    porta = serv.iniciar_servidor_local()
                    res = serv.passo(forcar_envio=True)
                    self.assertEqual(res.valores["pc_st"], "OK")
                    self.assertEqual(len(recebidos["data"]), 1)
                    self.assertEqual(recebidos["data"][0]["values"]["pc_tit"], "VS CODE")

                    # Dispara evento local via cmd_evento (loopback + X-Tomate-Token)
                    rc = tp.principal(["evento", "ia", "--tit", "Claude Code", "--sub", "Confirmar", "--dur", "15"])
                    self.assertEqual(rc, 0)
                    res2 = serv.passo(forcar_envio=True)
                    self.assertEqual(res2.valores["pc_st"], "IA")
                    self.assertEqual(len(recebidos["show"]), 1)  # idle + urgente -> chamou show (e aceitou 409)

                    # Requisicao sem token no servidor local deve retornar 401
                    req_sem = urllib.request.Request("http://127.0.0.1:%d/evento" % porta, data=b'{"estado":"IA"}', method="POST")
                    with self.assertRaises(urllib.error.HTTPError) as ctx:
                        orig_abrir.open(req_sem, timeout=2)
                    self.assertEqual(ctx.exception.code, 401)

                    # ultimo.txt nunca contem chave, senha nem titulo da janela
                    with open(os.path.join(d, "ultimo.txt"), "r", encoding="utf-8") as uf:
                        ult = uf.read()
                    self.assertIn("enviado", ult)
                    for seg in (CHAVE_FALSA, SENHA_FALSA, SEGREDO_JANELA):
                        self.assertNotIn(seg, ult)
                finally:
                    cli._ABRIR = orig_abrir
                    serv.fechar()
            finally:
                if ant_dir is None:
                    os.environ.pop("TOMATEPC_DIR", None)
                else:
                    os.environ["TOMATEPC_DIR"] = ant_dir
                srv.shutdown()
                srv.server_close()


class TestSensoresETrayWindows(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows apenas")
    def test_sensores_e_hicon_em_memoria(self):
        exe, tit = sw.ler_janela_ativa()
        self.assertIsInstance(exe, str)
        self.assertIsInstance(tit, str)
        idle_s, blq = sw.ler_inatividade_s()
        self.assertGreaterEqual(idle_s, 0.0)
        self.assertIsInstance(blq, bool)
        mic, cam, app = sw.ler_mic_cam()
        self.assertIsInstance(mic, bool)
        self.assertIsInstance(cam, bool)
        self.assertIsInstance(app, str)
        carga = sw.MonitorCarga(monitorar_gpu=False)
        cpu, ram, gpu = carga.ler()
        self.assertTrue(0.0 <= cpu <= 100.0)
        self.assertTrue(0.0 <= ram <= 100.0)
        self.assertEqual(gpu, 0.0)

        for st in tw.CORES_ESTADO:
            dib = tw.montar_dib_icone(st)
            self.assertEqual(len(dib), 40 + 16 * 16 * 4 + 64)
            h = tw.criar_hicon(st)
            self.assertTrue(h, "HICON nulo para %s" % st)
            tw.destruir_hicon(h)


if __name__ == "__main__":
    unittest.main(verbosity=2)
