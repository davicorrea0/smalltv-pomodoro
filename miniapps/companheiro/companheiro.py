"""SmallTV Companheiro para Windows. Execute com pythonw.exe."""

import json
import logging
from logging.handlers import RotatingFileHandler
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

# python -I e pythonw podem iniciar fora da pasta do repositório.
if not getattr(sys, "frozen", False):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from miniapps.musica import musica
from miniapps.tokensmall import tokensmall


PADRAO = {
    "relogio": "",
    "musica": True,
    "tokensmall": True,
    "intervalo": 5,
    "tokensmall_cli": False,
}
NOME = "SmallTV Companheiro"


def carregar_config(caminho):
    """Cria a configuração inicial e aceita somente os campos documentados."""
    try:
        with caminho.open("x", encoding="utf-8") as arquivo:
            json.dump(PADRAO, arquivo, indent=2)
            arquivo.write("\n")
    except FileExistsError:
        pass

    with caminho.open(encoding="utf-8-sig") as arquivo:
        dados = json.load(arquivo)
    if not isinstance(dados, dict) or dados.keys() - PADRAO.keys():
        raise ValueError("campos desconhecidos na configuração")
    config = dict(PADRAO, **dados)
    for campo in ("musica", "tokensmall", "tokensmall_cli"):
        if type(config[campo]) is not bool:
            raise ValueError("módulos e opção de CLI precisam ser true ou false")
    intervalo = config["intervalo"]
    if type(intervalo) is not int or not 5 <= intervalo <= 60:
        raise ValueError("intervalo precisa ser um inteiro de 5 a 60 segundos")
    destino = config["relogio"]
    if not isinstance(destino, str):
        raise ValueError("endereço do relógio inválido")
    config["relogio"] = tokensmall.destino_seguro(destino) if destino.strip() else ""
    return config


def carregar_chave(ler_cofre):
    """Usa somente a variável do processo ou a entrada específica do relógio."""
    chave = os.environ.pop("SMALLTV_CHAVE", None)
    return tokensmall.validar_chave(chave if chave is not None else ler_cofre())


class Companheiro:
    def __init__(self, config, chave, log):
        self.config = config
        self.chave = chave
        self.log = log
        self.condicao = threading.Condition()
        self.pausado = False
        self.encerrando = False
        self.leitor = None
        self.threads = []

    def iniciar(self):
        host = self.config["relogio"]
        if not host or not self.chave:
            return
        if self.config["musica"]:
            self.leitor = musica.LeitorWindows()
            self._agendar("Música", self._musica)
        if self.config["tokensmall"]:
            self._agendar("TokenSmall", self._tokensmall)

    def _agendar(self, nome, rodar):
        thread = threading.Thread(target=rodar, name=nome, daemon=True)
        thread.start()
        self.threads.append(thread)

    def alternar_pausa(self):
        with self.condicao:
            self.pausado = not self.pausado
            self.condicao.notify_all()
        self.log.info("Envios pausados." if self.pausado else "Envios retomados.")

    def encerrar(self):
        with self.condicao:
            self.encerrando = True
            self.condicao.notify_all()
        if self.leitor is not None:
            self.leitor.interromper()
        limite = time.monotonic() + 6
        for thread in self.threads:
            thread.join(max(0, limite - time.monotonic()))

    def _pode_enviar(self):
        with self.condicao:
            return not (self.encerrando or self.pausado)

    def _repetir(self, nome, passo):
        anterior = None
        while True:
            with self.condicao:
                self.condicao.wait_for(lambda: self.encerrando or not self.pausado)
                if self.encerrando:
                    return
            try:
                resultado = passo(int(time.time()))
            except Exception:
                # Mensagens e corpos de resposta podem conter dados de terceiros.
                resultado = "erro na consulta ou no envio"
            if resultado and (resultado != anterior or resultado == "enviado") and not self.encerrando:
                self.log.info("%s — %s", nome, resultado)
            if resultado:
                anterior = resultado
            with self.condicao:
                self.condicao.wait_for(
                    lambda: self.encerrando or self.pausado, timeout=self.config["intervalo"]
                )

    def _musica(self):
        estado = musica.estado_envio()

        def passo(agora):
            erro, enviou = musica.sincronizar_passo(
                self.leitor, self.config["relogio"], self.chave, estado, agora,
                sem_capa=True, pode_enviar=self._pode_enviar,
            )
            return resultado_envio(erro, enviou)

        with self.leitor:
            self._repetir("Música", passo)

    def _tokensmall(self):
        estado = tokensmall.estado_envio()
        # Os CLIs do Codex e do Antigravity só rodam com a opção ligada (o mesmo --consultar-cli da linha de comando).
        tokensmall.CONSULTAR_CLI = self.config["tokensmall_cli"]

        def passo(agora):
            valores, erro, enviou = tokensmall.sincronizar_passo(
                self.config["relogio"], self.chave, estado, agora,
                pode_enviar=self._pode_enviar,
            )
            return resultado_envio(erro, enviou) if valores else "sem leitura recente de limites"

        self._repetir("TokenSmall", passo)


def resultado_envio(erro, enviou):
    if getattr(erro, "definitiva", False):
        return "envio recusado. Confira a chave e o firmware. Nova tentativa em 10 minutos"
    if erro:
        return "falha de envio. Confira a rede e o relógio"
    return "enviado" if enviou else None


def abrir_texto(caminho):
    subprocess.Popen(["notepad.exe", str(caminho)])


def executar(windows):
    pasta = Path(os.environ["LOCALAPPDATA"]) / "smalltv-companheiro"
    pasta.mkdir(parents=True, exist_ok=True)
    caminho = pasta / "config.json"
    caminho_log = pasta / "companheiro.log"
    log = logging.getLogger("companheiro")
    log.setLevel(logging.INFO)
    handler = RotatingFileHandler(caminho_log, maxBytes=256 * 1024, backupCount=1, encoding="utf-8")
    handler.setFormatter(logging.Formatter("%(asctime)s %(message)s", "%Y-%m-%d %H:%M:%S"))
    log.addHandler(handler)
    try:
        try:
            config = carregar_config(caminho)
        except (ValueError, OSError):
            log.error("Configuração inválida. Confira config.json e reabra o Companheiro.")
            windows.aviso("Confira config.json em %LOCALAPPDATA%\\smalltv-companheiro e reabra o Companheiro.")
            return 2
        chave = None
        host = config["relogio"]
        if host and (config["musica"] or config["tokensmall"]):
            try:
                chave = carregar_chave(windows.ler_chave)
            except (OSError, ValueError):
                log.warning("Chave de escrita ausente ou inválida. Confira o Gerenciador de Credenciais ou SMALLTV_CHAVE.")
        else:
            os.environ.pop("SMALLTV_CHAVE", None)
        if not host:
            log.info("Preencha o endereço do relógio em config.json e reabra o Companheiro.")
            abrir_texto(caminho)

        app = Companheiro(config, chave, log)

        def abrir_painel():
            if host:
                os.startfile("http://" + host + "/")
            else:
                abrir_texto(caminho)

        try:
            app.iniciar()
            windows.Bandeja(
                NOME, abrir_painel, app.alternar_pausa, lambda: app.pausado,
                lambda: abrir_texto(caminho_log),
                lambda: log.error("Falha em uma ação da bandeja."),
            ).executar()
        finally:
            app.encerrar()
        return 0
    finally:
        log.removeHandler(handler)
        handler.close()


def principal():
    if os.name != "nt":
        return 2
    from miniapps.companheiro import windows

    try:
        with windows.instancia_unica() as primeira:
            return executar(windows) if primeira else 0
    except Exception:
        windows.aviso("O Companheiro não conseguiu iniciar. Confira os arquivos em %LOCALAPPDATA%\\smalltv-companheiro.")
        return 2


if __name__ == "__main__":
    sys.exit(principal())
