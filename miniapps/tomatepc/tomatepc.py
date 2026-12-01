#!/usr/bin/env python3
"""tomatepc: companheiro Windows para deixar o SmallTV Pomodoro reativo ao PC.

Observa janela ativa, distracao, ausencia (AFK + auto-pausa), microfone/camera (call),
carga de CPU/RAM/GPU, musica (SMTC) e eventos locais (agentes de IA, builds, tarefas),
enviando os 4 campos pc_st, pc_tit, pc_sub e pc_pct para POST /api/apps/data.
"""
import argparse
import hmac
import http.server
import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
import webbrowser

AQUI = os.path.dirname(os.path.abspath(__file__))
if AQUI not in sys.path:
    sys.path.insert(0, AQUI)

from cliente_relogio import (
    COMANDOS_VALIDOS,
    ClienteRelogio,
    chave_do_ambiente,
    destino_seguro,
    gravar_ultimo,
    pasta_estado,
    senha_do_ambiente,
)
from motor_estado import AmostraPc, EstadoPomodoro, MotorEstado, texto_tela
from sensores_win import LeitorMidiaSMTC, MonitorCarga, ler_inatividade_s, ler_janela_ativa, ler_mic_cam
from tray_win import BandejaWindows


def carregar_config(pasta=None):
    """Carrega config_padrao.json e mescla com config.json do usuario (se existir)."""
    padrao_arq = os.path.join(AQUI, "config_padrao.json")
    with open(padrao_arq, "r", encoding="utf-8") as f:
        cfg = json.load(f)
    pasta = pasta or pasta_estado()
    os.makedirs(pasta, exist_ok=True)
    user_arq = os.path.join(pasta, "config.json")
    if os.path.isfile(user_arq):
        try:
            with open(user_arq, "r", encoding="utf-8") as f:
                extra = json.load(f)
            if isinstance(extra, dict):
                cfg.update(extra)
        except Exception:
            pass
    return cfg


def salvar_config_usuario(cfg, pasta=None):
    pasta = pasta or pasta_estado()
    os.makedirs(pasta, exist_ok=True)
    destino = os.path.join(pasta, "config.json")
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".config-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(cfg, f, indent=2, ensure_ascii=False)
        os.replace(tmp, destino)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def _escrever_local_json(porta, token, pasta=None):
    pasta = pasta or pasta_estado()
    os.makedirs(pasta, exist_ok=True)
    destino = os.path.join(pasta, "local.json")
    fd, tmp = tempfile.mkstemp(dir=pasta, prefix=".local-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump({"porta": int(porta), "token": token}, f, separators=(",", ":"))
        os.replace(tmp, destino)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def _ler_local_json(pasta=None):
    arq = os.path.join(pasta or pasta_estado(), "local.json")
    with open(arq, "r", encoding="utf-8") as f:
        return json.load(f)


class _ServidorEventos(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def criar_servidor_eventos(porta, token, ao_evento):
    """Servidor loopback-only (127.0.0.1) autenticado por X-Tomate-Token."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            return

        def do_POST(self):
            if self.path not in ("/evento", "/evento/limpar"):
                self.send_response(404)
                self.end_headers()
                return
            hdr = self.headers.get("X-Tomate-Token", "")
            if not token or not hmac.compare_digest(hdr, token):
                self.send_response(401)
                self.end_headers()
                return
            try:
                tam = int(self.headers.get("Content-Length") or "0")
            except ValueError:
                self.send_response(400)
                self.end_headers()
                return
            if tam < 0 or tam > 1024:
                self.send_response(413)
                self.end_headers()
                return
            dados = {}
            if tam > 0:
                try:
                    dados = json.loads(self.rfile.read(tam).decode("utf-8"))
                    if not isinstance(dados, dict):
                        raise ValueError("esperado objeto")
                except ValueError:
                    self.send_response(400)
                    self.end_headers()
                    return
            if self.path == "/evento/limpar":
                ao_evento("limpar", "", "", 0)
            else:
                st = str(dados.get("estado") or "IA").upper()
                if st not in ("IA", "FESTA", "ALERTA"):
                    self.send_response(400)
                    self.end_headers()
                    return
                ao_evento(st, str(dados.get("tit") or ""), str(dados.get("sub") or ""), dados.get("dur"))
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(b'{"ok":true}')

    return _ServidorEventos(("127.0.0.1", int(porta)), Handler)


class ServicoTomatePc:
    """Coordena sensores, motor de estado, cliente HTTP e eventos locais."""

    def __init__(self, host, chave, senha, cfg, pasta=None, com_smtc=True):
        self.cfg = cfg
        self.pasta = pasta or pasta_estado()
        self.cliente = ClienteRelogio(host, chave, senha)
        self.motor = MotorEstado(cfg)
        self.carga = MonitorCarga(bool(cfg.get("monitorar_gpu", True)))
        self.smtc = LeitorMidiaSMTC() if com_smtc else None

        self._lock = threading.Lock()
        self._pomo = EstadoPomodoro()
        self._pomo_lido_em = 0.0
        self._ultimo_enviado = None
        self._ultimo_envio_em = 0.0
        self._ultimo_show_em = 0.0
        self._pausado = False
        self._ultimo_estado_pc = "OK"
        self._ultima_dica = "Tomate PC"
        self._parar = threading.Event()
        self._forcar_ciclo = threading.Event()
        self._srv = None
        self._srv_thread = None
        self._on_visual = None

    def iniciar_servidor_local(self):
        porta = int(self.cfg.get("porta_local", 47311))
        token = secrets.token_hex(16)
        try:
            self._srv = criar_servidor_eventos(porta, token, self.receber_evento)
        except OSError:
            self._srv = criar_servidor_eventos(0, token, self.receber_evento)
            porta = self._srv.server_address[1]
        _escrever_local_json(porta, token, self.pasta)
        self._srv_thread = threading.Thread(target=self._srv.serve_forever, name="tomatepc-http", daemon=True)
        self._srv_thread.start()
        return porta

    def receber_evento(self, estado, tit="", sub="", dur=None):
        agora = time.monotonic()
        with self._lock:
            if estado == "limpar":
                self.motor.limpar_evento()
            else:
                self.motor.definir_evento(estado, tit, sub, dur, agora=agora)
        self._forcar_ciclo.set()

    def amostrar_pc(self):
        agora = time.monotonic()
        exe, titulo = ler_janela_ativa()
        idle_s, bloqueado = ler_inatividade_s()
        mic, cam, call_app = ler_mic_cam(self.cfg.get("ignorar_mic"))
        cpu, ram, gpu = self.carga.ler(agora)
        tocando, m_tit, m_art, m_app = self.smtc.ler() if self.smtc else (False, "", "", "")
        return AmostraPc(
            agora=agora,
            exe=exe,
            titulo=titulo,
            idle_s=idle_s,
            bloqueado=bloqueado,
            mic_ativo=mic,
            cam_ativo=cam,
            call_app=call_app,
            cpu_pct=cpu,
            ram_pct=ram,
            gpu_pct=gpu,
            midia_tocando=tocando,
            midia_titulo=m_tit,
            midia_artista=m_art,
            midia_app=m_app,
        )

    def _atualizar_pomo_se_devido(self, agora):
        intervalo_pomo = max(5, int(self.cfg.get("poll_pomo_s", 20)))
        if agora - self._pomo_lido_em < intervalo_pomo:
            return
        self._pomo_lido_em = agora
        dados, _ = self.cliente.ler_estado_pomodoro()
        if isinstance(dados, dict):
            self._pomo = EstadoPomodoro(
                phase=str(dados.get("phase") or "idle"),
                running=bool(dados.get("running")),
                remaining_ms=int(dados.get("remaining") or 0),
                total_ms=int(dados.get("total") or 0),
            )

    def passo(self, forcar_envio=False):
        agora = time.monotonic()
        if self._pausado:
            return None
        self._atualizar_pomo_se_devido(agora)
        amostra = self.amostrar_pc()
        with self._lock:
            res = self.motor.atualizar(amostra, self._pomo)

        if res.acao_pomo:
            dados, _ = self.cliente.comando_pomodoro(res.acao_pomo)
            if isinstance(dados, dict):
                self._pomo = EstadoPomodoro(
                    phase=str(dados.get("phase") or self._pomo.phase),
                    running=bool(dados.get("running")),
                    remaining_ms=int(dados.get("remaining") or 0),
                    total_ms=int(dados.get("total") or 0),
                )

        ttl = int(self.cfg.get("ttl_s", 120))
        heartbeat = max(10, ttl // 3)
        mudou = res.valores != self._ultimo_enviado
        pode_enviar = forcar_envio or (mudou and agora - self._ultimo_envio_em >= 2.0) or (agora - self._ultimo_envio_em >= heartbeat)
        if pode_enviar:
            erro = self.cliente.enviar_dados(res.valores, ttl=ttl)
            if erro is None:
                self._ultimo_enviado = dict(res.valores)
                self._ultimo_envio_em = agora
                gravar_ultimo("enviado pc_st=" + res.valores["pc_st"], pasta=self.pasta)
            else:
                gravar_ultimo("erro: " + str(erro), pasta=self.pasta)

        if res.pedir_show and agora - self._ultimo_show_em >= 65.0:
            self._ultimo_show_em = agora
            self.cliente.mostrar_agora("pc-tomate", secs=15)

        st = res.valores["pc_st"]
        dica = "Tomate PC: %s · %s" % (st, res.valores["pc_tit"])
        self._ultimo_estado_pc = st
        self._ultima_dica = dica
        if self._on_visual:
            self._on_visual(st, dica)
        return res

    def executar_acao_bandeja(self, acao):
        if acao in COMANDOS_VALIDOS:
            def _run():
                dados, _ = self.cliente.comando_pomodoro(acao)
                if isinstance(dados, dict):
                    self._pomo = EstadoPomodoro(
                        phase=str(dados.get("phase") or "idle"),
                        running=bool(dados.get("running")),
                        remaining_ms=int(dados.get("remaining") or 0),
                        total_ms=int(dados.get("total") or 0),
                    )
            threading.Thread(target=_run, daemon=True).start()
        elif acao == "festa":
            self.receber_evento("FESTA", "TAREFA CONCLUIDA", "MUITO BEM")
        elif acao == "ia":
            self.receber_evento("IA", "CLAUDE CODE", "ESPERANDO VOCE")
        elif acao == "mostrar":
            threading.Thread(target=lambda: self.cliente.mostrar_agora("pc-tomate", 20), daemon=True).start()
        elif acao == "opt_afk":
            self.cfg["auto_pausar_afk"] = not self.cfg.get("auto_pausar_afk", True)
            salvar_config_usuario(self.cfg, self.pasta)
        elif acao == "opt_distr":
            self.cfg["vigiar_distracao_fora_foco"] = not self.cfg.get("vigiar_distracao_fora_foco", False)
            salvar_config_usuario(self.cfg, self.pasta)
        elif acao == "opt_musica":
            self.cfg["priorizar_musica"] = not self.cfg.get("priorizar_musica", False)
            salvar_config_usuario(self.cfg, self.pasta)
            self._forcar_ciclo.set()
        elif acao == "pausar_comp":
            self._pausado = not self._pausado
            if self._on_visual:
                self._on_visual("PAUSADO" if self._pausado else self._ultimo_estado_pc,
                                "Tomate PC: pausado" if self._pausado else self._ultima_dica)
            if not self._pausado:
                self._forcar_ciclo.set()
        elif acao == "abrir_painel":
            webbrowser.open("http://%s/" % self.cliente.host)
        elif acao == "abrir_pasta":
            os.makedirs(self.pasta, exist_ok=True)
            if os.name == "nt":
                os.startfile(self.pasta)

    def snapshot(self):
        fase_mapa = {"idle": "Parado", "work": "Foco", "short": "Pausa", "long": "Pausa longa"}
        return {
            "pomo_running": self._pomo.running,
            "pomo_resumo": fase_mapa.get(self._pomo.phase, self._pomo.phase),
            "pc_resumo": "Pausado" if self._pausado else self._ultimo_estado_pc,
            "auto_pausar_afk": bool(self.cfg.get("auto_pausar_afk", True)),
            "vigiar_distr": bool(self.cfg.get("vigiar_distracao_fora_foco", False)),
            "priorizar_musica": bool(self.cfg.get("priorizar_musica", False)),
            "pausado": self._pausado,
        }

    def loop(self, uma_vez=False):
        intervalo = max(1, int(self.cfg.get("intervalo_s", 2)))
        try:
            while not self._parar.is_set():
                try:
                    self.passo(forcar_envio=uma_vez)
                except Exception as err:
                    gravar_ultimo("erro inesperado: " + type(err).__name__, pasta=self.pasta)
                if uma_vez:
                    break
                self._forcar_ciclo.wait(intervalo)
                self._forcar_ciclo.clear()
        finally:
            self.fechar()

    def fechar(self):
        self._parar.set()
        self._forcar_ciclo.set()
        if self._srv is not None:
            try:
                self._srv.shutdown()
                self._srv.server_close()
            except Exception:
                pass
            self._srv = None
        if self.smtc is not None:
            self.smtc.fechar()
            self.smtc = None


def _resolver_relogio(args, obrigatorio=True):
    host = args.relogio or os.environ.get("SMALLTV_IP") or ("smalltv.local" if not obrigatorio else "")
    if not host:
        raise ValueError("informe --relogio IP (ou defina SMALLTV_IP)")
    return destino_seguro(host)


def cmd_ver(args):
    cfg = carregar_config()
    serv = ServicoTomatePc("127.0.0.1", None, None, cfg, com_smtc=True)
    try:
        if serv.smtc is not None:
            time.sleep(0.4)
        amostra = serv.amostrar_pc()
        res = serv.motor.atualizar(amostra, EstadoPomodoro())
        corpo = {"ttl": int(cfg.get("ttl_s", 120)), "values": res.valores}
        print(json.dumps(corpo, ensure_ascii=False))
        return 0
    finally:
        serv.fechar()


def cmd_enviar(args):
    host = _resolver_relogio(args)
    chave = chave_do_ambiente(True)
    senha = senha_do_ambiente()
    cfg = carregar_config()
    serv = ServicoTomatePc(host, chave, senha, cfg, com_smtc=True)
    if not args.uma_vez:
        serv.iniciar_servidor_local()
    serv.loop(uma_vez=args.uma_vez)
    return 0


def cmd_tray(args):
    host = _resolver_relogio(args)
    chave = chave_do_ambiente(True)
    senha = senha_do_ambiente()
    cfg = carregar_config()
    serv = ServicoTomatePc(host, chave, senha, cfg, com_smtc=True)
    serv.iniciar_servidor_local()

    bandeja = BandejaWindows("OK", serv.snapshot, serv.executar_acao_bandeja)
    serv._on_visual = bandeja.atualizar_visual
    t = threading.Thread(target=serv.loop, name="tomatepc-loop", daemon=True)
    t.start()
    try:
        bandeja.executar()
    finally:
        serv.fechar()
    return 0


def cmd_evento(args):
    try:
        info = _ler_local_json()
        porta = int(info["porta"])
        token = str(info["token"])
    except Exception:
        if not args.silencioso:
            print("erro: tomatepc nao esta rodando na bandeja", file=sys.stderr)
        return 0 if args.silencioso else 1

    acao = args.tipo.lower()
    if acao == "limpar":
        url = "http://127.0.0.1:%d/evento/limpar" % porta
        corpo = b"{}"
    else:
        url = "http://127.0.0.1:%d/evento" % porta
        payload = {"estado": acao.upper()}
        if args.tit:
            payload["tit"] = texto_tela(args.tit, 16)
        if args.sub:
            payload["sub"] = texto_tela(args.sub, 16)
        if args.dur:
            payload["dur"] = int(args.dur)
        corpo = json.dumps(payload, separators=(",", ":")).encode("utf-8")

    req = urllib.request.Request(url, data=corpo, method="POST")
    req.add_header("Content-Type", "application/json")
    req.add_header("X-Tomate-Token", token)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    try:
        with opener.open(req, timeout=2) as r:
            r.read(64)
        return 0
    except Exception as e:
        if not args.silencioso:
            print("erro ao enviar evento local:", e, file=sys.stderr)
        return 0 if args.silencioso else 1


def cmd_cmd(args):
    host = _resolver_relogio(args)
    senha = senha_do_ambiente()
    cli = ClienteRelogio(host, None, senha)
    dados, erro = cli.comando_pomodoro(args.acao)
    if erro:
        print("erro:", erro, file=sys.stderr)
        return 1
    print(json.dumps({"ok": True, "phase": dados.get("phase"), "running": dados.get("running")}))
    return 0


def principal(argv=None):
    if sys.stdout is None:
        sys.stdout = open(os.devnull, "w")
    if sys.stderr is None:
        sys.stderr = open(os.devnull, "w")

    p = argparse.ArgumentParser(description="Companheiro PC reativo para o SmallTV Pomodoro")
    sub = p.add_subparsers(dest="subcmd")

    for nome, fn, ajuda in (
        ("tray", cmd_tray, "inicia icone na bandeja do Windows e atalhos globais"),
        ("enviar", cmd_enviar, "roda sem bandeja empurrando estados para o relogio"),
    ):
        sp = sub.add_parser(nome, help=ajuda)
        sp.add_argument("--relogio", help="IP do relogio ou nome .local (padrao SMALLTV_IP)")
        if nome == "enviar":
            sp.add_argument("--uma-vez", action="store_true", help="envia uma vez e sai")
        sp.set_defaults(f=fn)

    sv = sub.add_parser("ver", help="mostra o JSON do estado atual do PC sem rede")
    sv.set_defaults(f=cmd_ver)

    se = sub.add_parser("evento", help="dispara evento instantaneo no tomatepc local (IA, festa, alerta, limpar)")
    se.add_argument("tipo", choices=("ia", "festa", "alerta", "limpar"))
    se.add_argument("--tit", help="titulo curto na tela (ate 16 chars)")
    se.add_argument("--sub", help="subtitulo curto na tela (ate 16 chars)")
    se.add_argument("--dur", type=int, help="duracao em segundos")
    se.add_argument("--silencioso", action="store_true", help="nao falha se o tomatepc estiver fechado")
    se.set_defaults(f=cmd_evento)

    sc = sub.add_parser("cmd", help="envia comando Pomodoro ao relogio")
    sc.add_argument("acao", choices=COMANDOS_VALIDOS)
    sc.add_argument("--relogio", help="IP do relogio ou nome .local (padrao SMALLTV_IP)")
    sc.set_defaults(f=cmd_cmd)

    if argv is None and len(sys.argv) == 1:
        argv = ["tray"]
    args = p.parse_args(argv)
    if not getattr(args, "f", None):
        args = p.parse_args(["tray"])
    try:
        return args.f(args)
    except ValueError as err:
        print("erro:", err, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(principal())
