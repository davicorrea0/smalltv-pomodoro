"""Maquina de estados pura e higienizacao de textos do companheiro tomatepc.

Nao importa win32 nem faz chamadas de rede: toda logica de prioridade, histerese,
auto-pausa por inatividade e limites de bytes fica testavel em qualquer ambiente.
"""
from dataclasses import dataclass, field
import os
import re
import unicodedata


def texto_tela(bruto, limite=16):
    """Converte texto arbitrario para ASCII seguro de tela (maximo `limite` chars)."""
    if not bruto:
        return ""
    norm = unicodedata.normalize("NFKD", str(bruto))
    sem_acento = "".join(ch for ch in norm if not unicodedata.combining(ch))
    limpo = []
    for ch in sem_acento.upper():
        if "A" <= ch <= "Z" or "0" <= ch <= "9" or ch in " :%!/+-._":
            limpo.append(ch)
        else:
            limpo.append(" ")
    compacto = re.sub(r"\s+", " ", "".join(limpo)).strip()
    return compacto[:limite].rstrip()


@dataclass
class AmostraPc:
    agora: float
    exe: str = ""
    titulo: str = ""
    idle_s: float = 0.0
    bloqueado: bool = False
    mic_ativo: bool = False
    cam_ativo: bool = False
    call_app: str = ""
    cpu_pct: float = 0.0
    ram_pct: float = 0.0
    gpu_pct: float = 0.0
    midia_tocando: bool = False
    midia_titulo: str = ""
    midia_artista: str = ""
    midia_app: str = ""


@dataclass
class EstadoPomodoro:
    phase: str = "idle"
    running: bool = False
    remaining_ms: int = 0
    total_ms: int = 0


@dataclass
class EventoManual:
    estado: str  # "IA" ou "FESTA"
    titulo: str
    subtitulo: str
    ate: float
    pct: int = 0


@dataclass
class ResultadoEstado:
    valores: dict
    acao_pomo: str = ""  # "", "pause", "start"
    pedir_show: bool = False
    motivo: str = ""


def _fmt_duracao(seg):
    s = max(0, int(seg))
    if s < 60:
        return "%dS" % s
    m = s // 60
    if m < 60:
        return "%dM" % m
    return "%dH%02d" % (m // 60, m % 60)


class MotorEstado:
    """Decide pc_st, pc_tit, pc_sub e pc_pct a partir das amostras do PC e do Pomodoro."""

    def __init__(self, cfg):
        self.cfg = cfg
        self._apps_foco = set()
        for lista in (cfg.get("apps_foco") or {}).values():
            for exe in lista:
                self._apps_foco.add(exe.lower())
        self._apps_call = {e.lower() for e in (cfg.get("apps_call") or [])}
        self._palavras_call = [p.lower() for p in (cfg.get("palavras_call") or [])]
        self._navegadores = {e.lower() for e in (cfg.get("navegadores") or [])}
        self._palavras_distr = [p.lower() for p in (cfg.get("palavras_distracao") or [])]
        self._apps_distr = {e.lower() for e in (cfg.get("apps_distracao") or [])}
        self._nomes = {k.lower(): texto_tela(v, 16) for k, v in (cfg.get("nomes_amigaveis") or {}).items()}

        self._foco_desde = None
        self._distr_desde = None
        self._quente_desde = None
        self._ultima_faixa = ""
        self._musica_ate = 0.0
        self._evento = None
        self._pausado_por_afk = False
        self._ultimo_st = ""

    def definir_evento(self, estado, titulo="", subtitulo="", duracao_s=None, agora=0.0):
        st = (estado or "").upper()
        if st not in ("IA", "FESTA", "ALERTA"):
            self._evento = None
            return
        if st == "ALERTA":
            st = "IA"
        if duracao_s is None:
            duracao_s = self.cfg.get("duracao_ia_s" if st == "IA" else "duracao_evento_s", 15)
        pct = 100 if st == "FESTA" else 0
        tit = titulo or ("ATENCAO IA" if st == "IA" else "TAREFA CONCLUIDA")
        sub = subtitulo or ("ESPERANDO VOCE" if st == "IA" else "MUITO BEM")
        self._evento = EventoManual(st, tit, sub, float(agora) + max(1, int(duracao_s)), pct)

    def limpar_evento(self):
        self._evento = None

    def _nome_app(self, exe, fallback="PC"):
        e = (exe or "").lower().strip()
        if not e:
            return fallback
        if e in self._nomes and self._nomes[e]:
            return self._nomes[e]
        base = os.path.splitext(os.path.basename(e))[0]
        return texto_tela(base, 16) or fallback

    def _palavra_match(self, texto, palavras):
        tl = (texto or "").lower()
        for p in palavras:
            if p and p in tl:
                return p
        return ""

    def _em_call(self, a: AmostraPc):
        if a.mic_ativo or a.cam_ativo:
            app = self._nome_app(a.call_app, "") or self._nome_app(a.exe, "CALL")
            return True, app, "MIC NO AR" if a.mic_ativo else "CAM NO AR"
        exe = (a.exe or "").lower()
        if exe in self._apps_call and self._palavra_match(a.titulo, self._palavras_call):
            return True, self._nome_app(exe, "CALL"), "EM REUNIAO"
        if exe in self._navegadores:
            p = self._palavra_match(a.titulo, self._palavras_call)
            if p:
                return True, texto_tela(p, 16) or self._nome_app(exe, "CALL"), "REUNIAO"
        return False, "", ""

    def _distracao(self, a: AmostraPc):
        exe = (a.exe or "").lower()
        if exe in self._apps_distr:
            return True, self._nome_app(exe, "JOGO"), "VOLTA PRO FOCO"
        if exe in self._navegadores:
            p = self._palavra_match(a.titulo, self._palavras_distr)
            if p:
                return True, texto_tela(p, 16), "VOLTA PRO FOCO"
        return False, "", ""

    def _foco(self, a: AmostraPc):
        return (a.exe or "").lower() in self._apps_foco

    def _quente(self, a: AmostraPc):
        cpu_lim = float(self.cfg.get("cpu_quente_pct", 85))
        gpu_lim = float(self.cfg.get("gpu_quente_pct", 90))
        return a.cpu_pct >= cpu_lim or (bool(self.cfg.get("monitorar_gpu", True)) and a.gpu_pct >= gpu_lim)

    def _pomo_pct(self, p: EstadoPomodoro):
        if p.phase != "idle" and p.total_ms > 0:
            usado = max(0, p.total_ms - p.remaining_ms)
            return max(0, min(100, int(round(usado * 100 / p.total_ms))))
        return None

    def atualizar(self, a: AmostraPc, p: EstadoPomodoro):
        agora = float(a.agora)
        if self._evento and agora >= self._evento.ate:
            self._evento = None

        # Atualiza temporizadores de histerese
        em_distr_raw, distr_tit, distr_sub = self._distracao(a)
        em_foco_raw = self._foco(a)
        em_quente_raw = self._quente(a)

        self._distr_desde = (self._distr_desde if self._distr_desde is not None else agora) if em_distr_raw else None
        self._foco_desde = (self._foco_desde if self._foco_desde is not None else agora) if em_foco_raw else None
        self._quente_desde = (self._quente_desde if self._quente_desde is not None else agora) if em_quente_raw else None

        # Toast temporario de nova faixa de musica
        if a.midia_tocando and (a.midia_titulo or a.midia_artista):
            faixa = (a.midia_titulo or "") + "|" + (a.midia_artista or "")
            if faixa != self._ultima_faixa:
                self._ultima_faixa = faixa
                self._musica_ate = agora + float(self.cfg.get("musica_destaque_s", 15))
        elif not a.midia_tocando:
            self._ultima_faixa = ""
            self._musica_ate = 0.0

        em_afk = a.bloqueado or a.idle_s >= float(self.cfg.get("afk_s", 180))
        acao_pomo = ""
        if em_afk:
            if p.phase == "work" and p.running and self.cfg.get("auto_pausar_afk", True):
                acao_pomo = "pause"
                self._pausado_por_afk = True
        else:
            if self._pausado_por_afk:
                if p.phase == "work" and not p.running and self.cfg.get("auto_retomar_afk", False):
                    acao_pomo = "start"
                self._pausado_por_afk = False

        # Escolha do estado por prioridade
        em_call, call_tit, call_sub = self._em_call(a)
        vigiar_distr = (p.phase == "work" and p.running) or bool(self.cfg.get("vigiar_distracao_fora_foco", False))
        distr_ok = vigiar_distr and self._distr_desde is not None and (agora - self._distr_desde) >= float(self.cfg.get("distracao_s", 5))
        foco_ok = self._foco_desde is not None and (agora - self._foco_desde) >= float(self.cfg.get("foco_s", 3))
        quente_ok = self._quente_desde is not None and (agora - self._quente_desde) >= float(self.cfg.get("quente_s", 6))

        st = "OK"
        tit = self._nome_app(a.exe, "PC ATIVO")
        sub = "CPU %d%% RAM %d%%" % (int(round(a.cpu_pct)), int(round(a.ram_pct)))
        pct = max(0, min(100, int(round(a.cpu_pct))))
        motivo = "ativo"

        if self._evento is not None:
            st = self._evento.estado
            tit = texto_tela(self._evento.titulo, 16) or st
            sub = texto_tela(self._evento.subtitulo, 16) or "EVENTO PC"
            pct = self._evento.pct
            motivo = "evento"
        elif em_call:
            st = "CALL"
            tit = texto_tela(call_tit, 16) or "EM CALL"
            sub = texto_tela(call_sub, 16) or "MIC NO AR"
            pct = 0
            motivo = "call"
        elif distr_ok and not em_afk:
            st = "DISTR"
            tit = texto_tela(distr_tit, 16) or "DISTRACAO"
            sub = texto_tela(distr_sub, 16) or "VOLTA PRO FOCO"
            pct = 0
            motivo = "distracao"
        elif em_afk:
            st = "AFK"
            tit = "TELA BLOQUEADA" if a.bloqueado else "SEM ATIVIDADE"
            sub = "PAUSADO" if (p.phase == "work" and not p.running) else ("AFK " + _fmt_duracao(a.idle_s))
            pct = 0
            motivo = "afk"
        elif quente_ok:
            st = "QUENTE"
            tit = "CPU %d%%" % int(round(a.cpu_pct))
            sub = ("GPU %d%%" % int(round(a.gpu_pct))) if (self.cfg.get("monitorar_gpu", True) and a.gpu_pct > 0) else ("RAM %d%%" % int(round(a.ram_pct)))
            pct = max(0, min(100, int(round(max(a.cpu_pct, a.gpu_pct if self.cfg.get("monitorar_gpu", True) else 0)))))
            motivo = "quente"
        elif a.midia_tocando and (
            bool(self.cfg.get("priorizar_musica", False))
            or p.phase in ("short", "long")
            or agora < self._musica_ate
            or not foco_ok
        ):
            st = "MUSICA"
            tit = texto_tela(a.midia_titulo, 16) or self._nome_app(a.midia_app, "TOCANDO")
            sub = texto_tela(a.midia_artista, 16) or self._nome_app(a.midia_app, "MUSICA")
            pomo_pct = self._pomo_pct(p)
            pct = pomo_pct if pomo_pct is not None else max(1, min(100, int(round(a.cpu_pct)) or 50))
            motivo = "musica"
        elif foco_ok or (p.phase == "work" and p.running):
            st = "FOCO"
            tit = self._nome_app(a.exe, "EM FOCO")
            if p.phase == "work" and p.running and p.remaining_ms > 0:
                sub = "FOCO " + _fmt_duracao((p.remaining_ms + 999) // 1000)
                pct = self._pomo_pct(p) or 1
            else:
                sub = "CPU %d%%" % int(round(a.cpu_pct))
                pct = max(0, min(100, int(round(a.cpu_pct))))
            motivo = "foco"

        urgente = st in ("DISTR", "IA", "FESTA", "CALL")
        pedir_show = (
            bool(self.cfg.get("auto_mostrar_alerta", True))
            and p.phase == "idle"
            and urgente
            and st != self._ultimo_st
        )
        self._ultimo_st = st

        valores = {
            "pc_st": st,
            "pc_tit": texto_tela(tit, 16) or st,
            "pc_sub": texto_tela(sub, 16) or "PC",
            "pc_pct": max(0, min(100, int(pct))),
        }
        return ResultadoEstado(valores=valores, acao_pomo=acao_pomo, pedir_show=pedir_show, motivo=motivo)
