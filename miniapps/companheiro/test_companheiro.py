"""Testes do Companheiro sem relógio, credenciais ou registros de uso reais."""

import json
import logging
import os
from pathlib import Path
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from miniapps.companheiro import companheiro as cp


CHAVE = "0123456789abcdef0123456789abcdef"
IP = "192.168.1.50"


class Configuracao(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory()
        self.addCleanup(pasta.cleanup)
        self.caminho = Path(pasta.name) / "config.json"

    def test_cria_config_apenas_com_os_campos_documentados(self):
        config = cp.carregar_config(self.caminho)
        self.assertEqual(config, cp.PADRAO)
        self.assertEqual(json.loads(self.caminho.read_text(encoding="utf-8")), config)
        self.assertFalse(config["tokensmall_cli"])

    def test_aceita_config_parcial_e_bom_do_windows(self):
        dados = {"relogio": IP, "musica": False, "intervalo": 15, "tokensmall_cli": True}
        self.caminho.write_text(json.dumps(dados), encoding="utf-8-sig")
        self.assertEqual(cp.carregar_config(self.caminho), dict(dados, tokensmall=True))

    def test_recusa_config_invalida(self):
        casos = [
            {"relogio": "8.8.8.8"}, {"relogio": "192.168.1.50/caminho"},
            {"relogio": 42}, {"musica": "false"}, {"tokensmall_cli": 1},
            {"intervalo": True}, {"intervalo": 4}, {"intervalo": 61},
            {"chave": CHAVE}, [],
        ]
        for dados in casos:
            with self.subTest(campos=list(dados)):
                self.caminho.write_text(json.dumps(dados), encoding="utf-8")
                with self.assertRaises(ValueError) as erro:
                    cp.carregar_config(self.caminho)
                self.assertNotIn(CHAVE, str(erro.exception))


class Modulos(unittest.TestCase):
    def test_agenda_somente_modulos_ligados_com_destino_e_chave(self):
        casos = [
            (True, True, IP, CHAVE, ["Música", "TokenSmall"]),
            (True, False, IP, CHAVE, ["Música"]),
            (False, True, IP, CHAVE, ["TokenSmall"]),
            (False, False, IP, CHAVE, []),
            (True, True, "", CHAVE, []),
            (True, True, IP, None, []),
        ]
        for musica, tokensmall, host, chave, esperados in casos:
            with self.subTest(musica=musica, tokensmall=tokensmall, host=host, tem_chave=bool(chave)):
                config = dict(cp.PADRAO, musica=musica, tokensmall=tokensmall, relogio=host)
                app = cp.Companheiro(config, chave, Mock())
                with patch.object(app, "_agendar") as agendar:
                    app.iniciar()
                self.assertEqual([chamada.args[0] for chamada in agendar.call_args_list], esperados)
                self.assertEqual(app.leitor is not None, "Música" in esperados)
                app.encerrar()

    def test_pausa_retomada_e_encerramento_dos_dois_modulos(self):
        config = dict(cp.PADRAO, relogio=IP)
        app = cp.Companheiro(config, CHAVE, Mock())
        tocou = threading.Event()
        leu = threading.Event()

        def enviar_musica(*args, **kwargs):
            tocou.set()
            return None, True

        def enviar_tokens(*args, **kwargs):
            leu.set()
            return {"tk_c5": "42"}, None, True

        with patch.object(cp.musica, "sincronizar_passo", side_effect=enviar_musica) as som, \
             patch.object(cp.tokensmall, "sincronizar_passo", side_effect=enviar_tokens) as limites:
            app.alternar_pausa()
            app.iniciar()
            try:
                self.assertFalse(tocou.wait(0.05))
                self.assertFalse(leu.is_set())
                app.alternar_pausa()
                self.assertTrue(tocou.wait(2))
                self.assertTrue(leu.wait(2))
                self.assertTrue(som.call_args.kwargs["sem_capa"])
                self.assertFalse(cp.tokensmall.CONSULTAR_CLI)
            finally:
                app.encerrar()
        self.assertFalse(any(thread.is_alive() for thread in app.threads))

    def test_coleta_local_mantem_desktop_e_exige_opt_in_para_clis(self):
        ts = cp.tokensmall
        with tempfile.TemporaryDirectory() as pasta, patch.dict(os.environ, clear=True), \
             patch.object(ts, "pasta_estado", return_value=pasta), \
             patch.object(ts, "pasta_codex", return_value=pasta), \
             patch.object(ts, "ler_claude_desktop", return_value={"5": (42, 150)}) as desktop, \
             patch.object(ts, "_ler_codex_app_server_cached", return_value={}) as codex, \
             patch.object(ts, "_ler_agy_usage_cached", return_value={}) as agy:
            ts.CONSULTAR_CLI = False
            leitura = ts.coletar(100)
            desktop.assert_called_once_with(agora=100)
            self.assertEqual(leitura["claude"]["5"], (42, 150))
            codex.assert_not_called()
            agy.assert_not_called()
            ts.CONSULTAR_CLI = True
            try:
                ts.coletar(100)
            finally:
                ts.CONSULTAR_CLI = False
            codex.assert_called_once_with(100)
            agy.assert_called_once_with(100)

    def test_pausa_durante_leitura_bloqueia_posts(self):
        app = cp.Companheiro(dict(cp.PADRAO, relogio=IP), CHAVE, Mock())

        def ler(**_):
            app.alternar_pausa()
            return {"estado": "PLAY", "titulo": "Música de teste"}

        def coletar(agora):
            app.alternar_pausa()
            return {"claude": {"5": (42, agora + 300)}}

        with patch.object(cp.musica, "enviar_dados") as som, patch.object(cp.tokensmall, "enviar") as tokens:
            cp.musica.sincronizar_passo(
                SimpleNamespace(ler=ler), IP, CHAVE, cp.musica.estado_envio(), 100,
                sem_capa=True, pode_enviar=app._pode_enviar,
            )
            self.assertTrue(app.pausado)
            app.alternar_pausa()
            cp.tokensmall.sincronizar_passo(
                IP, CHAVE, cp.tokensmall.estado_envio(), 100,
                coletor=coletar, pode_enviar=app._pode_enviar,
            )
            self.assertTrue(app.pausado)
        som.assert_not_called()
        tokens.assert_not_called()


class Chave(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "CredReadW é específico do Windows")
    def test_cofre_consulta_apenas_a_entrada_do_relogio(self):
        import ctypes
        from miniapps.companheiro import windows

        bruto = CHAVE.encode("utf-16-le")
        buffer = ctypes.create_string_buffer(bruto)
        credencial = windows.Credencial(tamanho=len(bruto), segredo=ctypes.addressof(buffer))
        ponteiro = ctypes.pointer(credencial)

        def ler(alvo, tipo, flags, saida):
            self.assertEqual((alvo, tipo, flags), ("SmallTV Companheiro", 1, 0))
            ctypes.cast(saida, ctypes.POINTER(type(ponteiro)))[0] = ponteiro
            return True

        liberar = Mock()
        with patch.object(windows, "vincular", side_effect=[ler, liberar]):
            self.assertEqual(windows.ler_chave(), CHAVE)
        liberar.assert_called_once()

    def test_ambiente_tem_preferencia_e_nao_e_herdado_por_leitores(self):
        ler_cofre = Mock(return_value=CHAVE)
        with patch.dict(os.environ, {"SMALLTV_CHAVE": CHAVE}):
            self.assertEqual(cp.carregar_chave(ler_cofre), CHAVE)
            self.assertNotIn("SMALLTV_CHAVE", os.environ)
            ler_cofre.assert_not_called()
            self.assertEqual(cp.carregar_chave(ler_cofre), CHAVE)
            ler_cofre.assert_called_once_with()

    def test_config_e_log_nao_gravam_chave_ou_resposta_do_relogio(self):
        with tempfile.TemporaryDirectory() as pasta, patch.dict(os.environ, {"LOCALAPPDATA": pasta, "SMALLTV_CHAVE": CHAVE}):
            destino = Path(pasta) / "smalltv-companheiro"
            destino.mkdir()
            config = destino / "config.json"
            cp.carregar_config(config)
            config.write_text(json.dumps({"relogio": IP, "tokensmall": False}), encoding="utf-8")
            log_gerado = threading.Event()
            log = logging.getLogger("companheiro")
            info = log.info

            def registrar(*args, **kwargs):
                info(*args, **kwargs)
                log_gerado.set()

            bandeja = Mock()
            bandeja.return_value.executar.side_effect = lambda: self.assertTrue(log_gerado.wait(2))
            windows = SimpleNamespace(Bandeja=bandeja, ler_chave=Mock())
            recusa = cp.musica.Recusa("corpo da resposta " + CHAVE, definitiva=True)
            with patch.object(cp.musica, "sincronizar_passo", return_value=(recusa, False)), \
                 patch.object(log, "info", side_effect=registrar):
                self.assertEqual(cp.executar(windows), 0)
            windows.ler_chave.assert_not_called()
            self.assertIn("envio recusado", (destino / "companheiro.log").read_text(encoding="utf-8"))
            for arquivo in destino.iterdir():
                self.assertNotIn(CHAVE.encode(), arquivo.read_bytes())
                self.assertNotIn(b"corpo da resposta", arquivo.read_bytes())


if __name__ == "__main__":
    unittest.main()
