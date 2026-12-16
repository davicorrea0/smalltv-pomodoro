#!/usr/bin/env python3
"""Gera faces/tomatinho.json (formato 2): mostrador animado com o Tomatinho canonico do projeto.

Usa exatamente o desenho e a paleta originais de assets/tomate_*.txt em size 4 (64 x 60 px na tela)
no palco fosco com chao, barra de progresso e hora grande no estilo Clawd/Codex da issue #178.
Firmware nao muda.

Orcamento: 9 sprites (<= 12), 6035 B crus (<= 8192 B), 10 com motion (<= 12), 23 camadas (<= 48).
Uso: python sim/gerar_tomatinho.py
"""
import json
import os

S = 4                 # 1 celula = 4 x 4 px (tomate 16x15 -> 64 x 60 px, mesma escala do tomato-scene)
CHAO = 148            # y da linha do chao


class Grade:
    def __init__(self, w, h, fundo="."):
        self.w, self.h = w, h
        self.g = [[fundo] * w for _ in range(h)]

    def p(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.g[y][x] = c

    def r(self, x, y, w, h, c):
        for j in range(h):
            for i in range(w):
                self.p(x + i, y + j, c)

    def carimba(self, x0, y0, linhas):
        for j, l in enumerate(linhas):
            for i, c in enumerate(l):
                if c != ".":
                    self.p(x0 + i, y0 + j, c)

    def linhas(self):
        return ["".join(l) for l in self.g]


# ====================================================================== Formas canonicas do Tomatinho
# Corpo base exato de assets/tomate_feliz.txt sem o rosto (16 x 15)
TOMATE_BASE = [
    "......gGGg......",
    "....gGGGGGGg....",
    "...rRRgGGgRRr...",
    "..rRRRRggRRRRr..",
    ".rRhhRRRRRRRRRr.",
    ".rRhRRRRRRRRRRr.",
    "rRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRr",
    ".rRRRRRRRRRRRRr.",
    ".rRRRRRRRRRRRRr.",
    "..rrRRRRRRRRrr..",
    "....rrrrrrrr....",
]

# Squish suave (18 x 14): +1 celula de largura de cada lado, -1 de altura na barriga
SQUISH_18x14 = [
    ".......gGGg.......",
    ".....gGGGGGGg.....",
    "....rRRgGGgRRr....",
    "..rrRRRRggRRRRrr..",
    ".rRRhhRRRRRRRRRRr.",
    "rRRhRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRr",
    ".rRRRRRRRRRRRRRRr.",
    ".rRRRRRRRRRRRRRRr.",
    "..rrrRRRRRRRRrrr..",
    "....rrrrrrrrrr....",
]

# Stretch suave (16 x 16): +1 linha no meio da barriga
STRETCH_16x16 = TOMATE_BASE[:8] + ["rRRRRRRRRRRRRRRr"] + TOMATE_BASE[8:]

# Squash forte de comemoracao (20 x 12): bem amassado no chao antes/depois do pulo
SQUASH_20x12 = [
    "........gGGg........",
    "......gGGGGGGg......",
    "....rrRRgGGgRRrr....",
    "..rrRRRRRggRRRRRrr..",
    ".rRRhhRRRRRRRRRRRRr.",
    "rRRhRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRRRRRRRr",
    ".rrRRRRRRRRRRRRRRrr.",
    "..rrrRRRRRRRRRRrrr..",
    ".....rrrrrrrrrr.....",
]

# Stretch forte de comemoracao (14 x 17): esticado no ar mantendo o calice e o contorno
STRETCH_14x17 = [
    ".....gGGg.....",
    "...gGGGGGGg...",
    "..rRRgGGgRRr..",
    ".rRRRRggRRRRr.",
    ".rRhhRRRRRRRr.",
    "rRRhRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    "rRRRRRRRRRRRRr",
    ".rRRRRRRRRRRr.",
    ".rRRRRRRRRRRr.",
    "..rrRRRRRRrr..",
    "....rrrrrr....",
]


def _abanar_folhas(g, x0, y0, tipo):
    """Pequena variacao de 1 px nas pontas do calice sem alterar o corpo."""
    if tipo == "ergue":
        g.p(x0 + 3, y0 + 1, "g"); g.p(x0 + 12, y0 + 1, "g")
    elif tipo == "topo":
        g.p(x0 + 6, y0, "."); g.p(x0 + 10, y0, "g")


# ====================================================================== 1. Dia (trab + rosto)
def tomate_trab(q):
    """18 x 16, 8 quadros a 8 fps: pulinho elastico mantendo a silhueta canonica."""
    g = Grade(18, 16)
    if q == 0:
        g.carimba(1, 1, TOMATE_BASE)
    elif q == 1:
        g.carimba(0, 2, SQUISH_18x14)
    elif q == 2:
        g.carimba(1, 1, TOMATE_BASE)
        _abanar_folhas(g, 1, 1, "ergue")
    elif q == 3:
        g.carimba(1, 0, STRETCH_16x16)
        _abanar_folhas(g, 1, 0, "ergue")
    elif q == 4:
        g.carimba(1, 1, TOMATE_BASE)
    elif q == 5:
        g.carimba(0, 2, SQUISH_18x14)
    elif q == 6:
        g.carimba(1, 1, TOMATE_BASE)
    else:
        g.carimba(1, 1, TOMATE_BASE)
        _abanar_folhas(g, 1, 1, "topo")
    return g.linhas()


def tomate_rosto(q):
    """12 x 7, 16 quadros a 4 fps (4 s): expressoes exatas de assets/tomate_*.txt (colunas 2..13, linhas 6..12)."""
    g = Grade(12, 7)
    seq = "cccBcRRcLLfffWrB"
    m = seq[q]

    def bochechas():
        g.p(1, 4, "p"); g.p(10, 4, "p")

    def sorriso():
        g.p(4, 5, "k"); g.p(7, 5, "k")
        g.r(5, 6, 2, 1, "k")

    if m == "B":
        g.r(2, 3, 2, 1, "k"); g.r(8, 3, 2, 1, "k")
        bochechas()
        sorriso()
    elif m == "f":
        # Exato tomate_focado.txt
        g.p(2, 0, "k"); g.p(9, 0, "k")
        g.p(3, 1, "k"); g.p(8, 1, "k")
        g.p(3, 3, "k"); g.p(8, 3, "k")
        g.r(4, 6, 4, 1, "k")
    elif m == "W":
        # Piscadinha alegre: olho esquerdo em ^, direito aberto
        g.p(3, 2, "k"); g.p(2, 3, "k"); g.p(4, 3, "k")
        g.r(8, 2, 1, 2, "k")
        bochechas()
        sorriso()
    elif m == "r":
        # Exato tomate_relax.txt
        g.p(3, 2, "k"); g.p(8, 2, "k")
        g.p(2, 3, "k"); g.p(4, 3, "k"); g.p(7, 3, "k"); g.p(9, 3, "k")
        bochechas()
        g.r(5, 5, 2, 1, "k")
        g.r(5, 6, 2, 1, "p")
    else:
        dx = {"c": 0, "R": 1, "L": -1}[m]
        g.r(3 + dx, 2, 1, 2, "k")
        g.r(8 + dx, 2, 1, 2, "k")
        bochechas()
        sorriso()
    return g.linhas()


# ====================================================================== 2. Meta batida (festa + confete)
def _rosto_festa(g, x0, ey, aberta=False):
    """Rosto feliz ^ ^ de assets/tomate_comemorando.txt centrado em x0 (largura 12)."""
    for ex in (x0 + 3, x0 + 8):
        g.p(ex, ey, "k")
        g.p(ex - 1, ey + 1, "k"); g.p(ex + 1, ey + 1, "k")
    g.p(x0 + 1, ey + 2, "p"); g.p(x0 + 10, ey + 2, "p")
    if aberta:
        g.r(x0 + 4, ey + 3, 4, 1, "k")
        g.p(x0 + 4, ey + 4, "k"); g.r(x0 + 5, ey + 4, 2, 1, "m"); g.p(x0 + 7, ey + 4, "k")
        g.r(x0 + 5, ey + 5, 2, 1, "k")
    else:
        g.p(x0 + 4, ey + 3, "k"); g.p(x0 + 7, ey + 3, "k")
        g.r(x0 + 5, ey + 4, 2, 1, "k")


def _bracinhos_festa(g, lx, rx, y, dy_l=0, dy_r=0):
    """Bracinhos minusculos canonicos (assets/tomate_comemorando.txt) ligados aos ombros."""
    g.p(lx - 1, y + dy_l, "r"); g.r(lx, y + 1 + dy_l, 2, 1, "r"); g.p(lx + 1, y + 1 + dy_l, "R")
    g.p(rx + 1, y + dy_r, "r"); g.r(rx - 1, y + 1 + dy_r, 2, 1, "r"); g.p(rx - 1, y + 1 + dy_r, "R")


def tomate_festa(q):
    """22 x 19, 8 quadros a 8 fps: squash-and-stretch sobre o tomate canonico com base na linha 18."""
    g = Grade(22, 19)
    if q == 0:
        g.carimba(3, 4, TOMATE_BASE)
        _rosto_festa(g, 5, 12, aberta=False)
    elif q == 1:
        g.carimba(1, 7, SQUASH_20x12)
        _rosto_festa(g, 5, 12, aberta=False)
    elif q == 2:
        g.carimba(4, 2, STRETCH_14x17)
        _bracinhos_festa(g, 4, 17, 4, 0, 0)
        _rosto_festa(g, 5, 10, aberta=True)
    elif q == 3:
        g.carimba(4, 2, STRETCH_14x17)
        _abanar_folhas(g, 3, 2, "topo")
        _bracinhos_festa(g, 4, 17, 4, 0, 1)
        _rosto_festa(g, 5, 10, aberta=True)
    elif q == 4:
        g.carimba(3, 3, STRETCH_16x16)
        _bracinhos_festa(g, 3, 18, 5, 1, 0)
        _rosto_festa(g, 5, 11, aberta=True)
    elif q == 5:
        g.carimba(3, 4, TOMATE_BASE)
        _bracinhos_festa(g, 3, 18, 6, 0, 0)
        _rosto_festa(g, 5, 12, aberta=False)
    elif q == 6:
        g.carimba(1, 7, SQUASH_20x12)
        _rosto_festa(g, 5, 12, aberta=False)
    else:
        g.carimba(3, 3, STRETCH_16x16)
        _bracinhos_festa(g, 3, 18, 6, 1, 1)
        _rosto_festa(g, 5, 11, aberta=False)
    return g.linhas()


CONF = [(1, "Y"), (5, "B"), (9, "w"), (13, "G"), (17, "p"), (21, "t"), (23, "Y"), (3, "t"), (11, "p"), (19, "B")]


def confete(q):
    """24 x 8, 4 quadros a 6 fps: confete canonico caindo."""
    g = Grade(24, 8)
    for i, (x, c) in enumerate(CONF):
        y = (i * 3 + q * 2) % 8
        g.p(x, y, c)
    return g.linhas()


# ====================================================================== 3. Chuva (chuva_tom + gc + gotas)
def tomate_chuva(q):
    """20 x 16, 4 quadros a 4 fps: TOMATE_BASE + cabo do guarda-chuva com gancho J na coluna 17."""
    g = Grade(20, 16)
    g.carimba(1, 1, TOMATE_BASE)
    if q == 2:
        _abanar_folhas(g, 1, 1, "topo")
    # Olhos olhando para a chuva (pisca no q=3), bochechas e sorriso canonicos
    if q == 3:
        g.r(5, 10, 2, 1, "k"); g.r(11, 10, 2, 1, "k")
    else:
        g.r(6, 9, 1, 2, "k"); g.r(11, 9, 1, 2, "k")
    g.p(4, 11, "p"); g.p(13, 11, "p")
    g.p(7, 12, "k"); g.p(10, 12, "k"); g.r(8, 13, 2, 1, "k")
    # Haste de madeira na coluna 17 (x_tela = 80 + 17*4 = 148) + gancho J + maozinha segurando
    for yy in range(0, 14):
        g.p(17, yy, "c")
    g.p(18, 14, "c"); g.p(17, 14, "c"); g.p(18, 13, "c")
    g.p(16, 10, "r"); g.p(17, 10, "R"); g.p(17, 11, "r")
    return g.linhas()


def guarda_chuva(q):
    """22 x 9, 2 quadros a 4 fps: cupula amarela canonica, haste na coluna 18 e respingos no topo."""
    g = Grade(22, 9)
    # Ponteira no topo da cupula
    g.r(11, 1, 2, 1, "y")
    # Cupula amarela (linhas 2..6), com brilho branco na esquerda (como assets/tomate_guarda_chuva.txt)
    g.r(7, 2, 10, 1, "y")
    g.r(4, 3, 16, 1, "Y"); g.r(4, 3, 2, 1, "y"); g.r(18, 3, 2, 1, "y"); g.p(7, 3, "w")
    g.r(2, 4, 19, 1, "Y"); g.p(2, 4, "y"); g.p(20, 4, "y"); g.p(5, 4, "w")
    g.r(1, 5, 20, 1, "Y"); g.p(1, 5, "y"); g.p(20, 5, "y"); g.p(4, 5, "w")
    g.r(1, 6, 20, 1, "y")
    # Haste alinhada em x_gc = 18 (76 + 18*4 = 148 = x_chuva_tom 17!)
    g.p(18, 7, "c"); g.p(18, 8, "c")
    # Respingos animados quicando na cupula
    if q == 0:
        g.p(5, 1, "C"); g.p(16, 1, "C"); g.p(2, 3, "C")
    else:
        g.p(3, 2, "C"); g.p(18, 2, "C"); g.p(21, 3, "C")
    return g.linhas()


GOTAS_MEIO = [(5, 0), (9, 2), (14, 1), (19, 3)]
GOTAS_LADO = [(0, 1), (2, 6), (1, 10), (23, 0), (25, 5), (24, 9)]


def gotas_chuva(q):
    """26 x 14, 4 quadros a 8 fps: gotas no meio param na cupula; nas laterais caem ate embaixo."""
    g = Grade(26, 14)
    for idx, (x0, y0) in enumerate(GOTAS_MEIO):
        y = (y0 + q * 2) % 7
        c = "C" if idx % 2 == 0 else "b"
        g.p(x0, y, c)
        if y + 1 < 8:
            g.p(x0, y + 1, c)
    for idx, (x0, y0) in enumerate(GOTAS_LADO):
        y = (y0 + q * 3) % 14
        c = "C" if idx % 3 == 0 else "b"
        g.p(x0, y, c)
        if y + 1 < 14:
            g.p(x0, y + 1, c)
    return g.linhas()


# ====================================================================== 4. Noite (dorme + zz)
def tomate_dorme(q):
    """18 x 15, 2 quadros a 1 fps: tomate dormindo de assets/tomate_dormindo.txt + respiracao suave."""
    g = Grade(18, 15)
    if q == 0:
        g.carimba(1, 0, TOMATE_BASE)
        g.r(5, 9, 2, 1, "k"); g.r(11, 9, 2, 1, "k")
        g.r(8, 12, 2, 1, "k")
    else:
        g.carimba(0, 1, SQUISH_18x14)
        g.r(5, 9, 2, 1, "k"); g.r(11, 9, 2, 1, "k")
        g.r(8, 12, 2, 1, "k")
    return g.linhas()


def zz(q):
    """5 x 5, 1 quadro: Z azul claro (reaproveitado em dois tamanhos como no tomate noturno)."""
    g = Grade(5, 5)
    g.r(0, 0, 5, 1, "Z"); g.p(3, 1, "Z"); g.p(2, 2, "Z"); g.p(1, 3, "Z"); g.r(0, 4, 5, 1, "Z")
    return g.linhas()


# ====================================================================== Paleta e helpers
CORES = {
    "R": "#E8402F", "r": "#A8261E", "h": "#FF9178",
    "G": "#60C454", "g": "#2E8034",
    "k": "#280E0C", "p": "#FFA0A0", "m": "#7A1010", "w": "#FFFFFF",
    "Y": "#FFC428", "y": "#C8780C", "c": "#5A3A2A",
    "B": "#4F8DFF", "b": "#66C2FF", "C": "#C4ECFF",
    "Z": "#9BB4D8", "t": "#4FD6E8",
}


def sprite(fn, n, fps=None):
    frames = [fn(q) for q in range(n)]
    usados = sorted({c for q in frames for l in q for c in l if c != "."})
    assert len(usados) <= 15, (fn.__name__, usados)
    pal = {c: CORES[c] for c in usados}
    if n == 1:
        return {"pal": pal, "px": frames[0]}
    return {"fps": fps, "pal": pal, "frames": frames}


def cru(sprites):
    t = 0
    for s in sprites.values():
        fr = s.get("frames") or [s["px"]]
        t += 4 + 30 + len(fr) * ((len(fr[0][0]) * len(fr[0]) + 1) // 2)
    return t


def mov(period, *keys):
    return {"period": period, "keys": [{"t": t, "x": x, "y": y} for t, x, y in keys]}


def balanco(x, y, d=2, period=1200):
    return mov(period, (0, x, y), (period // 2, x, y - d), (period, x, y))


def respira(x, y):
    return mov(2400, (0, x, y), (1200, x, y - 2), (2400, x, y))


def pulo(x, y, alto=22):
    return mov(1000, (0, x, y), (250, x, y), (450, x, y - alto), (700, x, y), (1000, x, y))


def pacote_tomatinho():
    parede = "#24201f"
    COV = {"type": "rect", "x": 46, "y": 28, "w": 148, "h": 120, "color": parede}

    L = [
        # Chao e sombra (mesmo palco da issue #178)
        {"type": "rect", "x": 0, "y": CHAO, "w": 240, "h": 2, "color": "#3a3936"},
        {"type": "rect", "x": 88, "y": CHAO + 2, "w": 64, "h": 3, "r": 1, "color": "#151514"},

        # 1. Dia (day): Tomatinho canonico (size 4) com pulinho elastico + rosto de 16 quadros
        {"type": "sprite", "sprite": "trab", "size": S, "when": "day",
         "motion": mov(1000, (0, 84, 84), (250, 84, 84), (450, 84, 78), (625, 84, 84), (1000, 84, 84))},
        {"type": "sprite", "sprite": "rosto", "size": S, "when": "day",
         "motion": mov(1000, (0, 96, 112), (175, 96, 114), (450, 96, 106), (675, 96, 114), (750, 96, 112), (1000, 96, 112))},

        # 2. Meta batida (goal): squash-and-stretch canonico + confete
        dict(COV, when="goal"),
        {"type": "sprite", "sprite": "confete", "size": S, "when": "goal",
         "motion": mov(1000, (0, 72, 30), (1000, 72, 36))},
        {"type": "sprite", "sprite": "festa", "size": S, "when": "goal", "motion": pulo(76, 72, 22)},

        # 3. Chuva (rain): gotas atras da cupula, tomate segurando guarda-chuva amarelo com respingos
        dict(COV, when="rain"),
        {"type": "sprite", "sprite": "gotas", "size": S, "when": "rain",
         "motion": mov(500, (0, 68, 30), (500, 68, 38))},
        {"type": "sprite", "sprite": "chuva_tom", "size": S, "when": "rain", "motion": balanco(80, 84, 2, 1200)},
        {"type": "sprite", "sprite": "gc", "size": S, "when": "rain", "motion": balanco(76, 48, 2, 1200)},

        # 4. Noite (night): tomate dormindo respirando + dois Z em tamanhos diferentes
        dict(COV, when="night"),
        {"type": "sprite", "sprite": "dorme", "size": S, "when": "night", "motion": respira(84, 88)},
        {"type": "sprite", "sprite": "zz", "size": 3, "when": "night",
         "motion": mov(2400, (0, 152, 86), (2400, 168, 42))},
        {"type": "sprite", "sprite": "zz", "size": 2, "when": "night",
         "motion": mov(2400, (0, 162, 68), (2400, 174, 32))},

        # Topo: data e sequencia
        {"type": "text", "x": 12, "y": 12, "font": "pixel", "size": 2, "color": "#8A8A82", "text": "{WD} {DD} {MON}"},
        {"type": "text", "x": 228, "y": 12, "font": "pixel", "size": 2, "align": "right", "color": "#E8964A",
         "text": "{STREAK}d", "when": "streak"},

        # Rodape: barra de focos, hora em Bebas e meta
        {"type": "bar", "x": 12, "y": 160, "w": 216, "h": 6, "r": 3, "value": "focos",
         "color": "#E8402F", "track": "#3a3936"},
        {"type": "bar", "x": 12, "y": 160, "w": 216, "h": 6, "r": 3, "value": "focos",
         "color": "#60C454", "track": "#3a3936", "when": "goal"},
        {"type": "text", "x": 12, "y": 174, "font": "bebas", "size": 50, "color": "#F2EFE6",
         "text": "{HH}:{MM}", "bg": parede},
        {"type": "text", "x": 228, "y": 178, "font": "pixel", "size": 2, "align": "right", "color": "#8A8A82",
         "text": {"pt": "FOCOS", "en": "FOCUS", "es": "FOCOS"}, "when": "nogoal"},
        {"type": "text", "x": 228, "y": 178, "font": "pixel", "size": 2, "align": "right", "color": "#60C454",
         "text": {"pt": "META!", "en": "GOAL!", "es": "META!"}, "when": "goal"},
        {"type": "text", "x": 228, "y": 198, "font": "pixel", "size": 3, "align": "right", "color": "#F2EFE6",
         "text": "{FOCOS}/{META}"},
    ]

    sprites = {
        "trab": sprite(tomate_trab, 8, 8),
        "rosto": sprite(tomate_rosto, 16, 4),
        "festa": sprite(tomate_festa, 8, 8),
        "confete": sprite(confete, 4, 6),
        "chuva_tom": sprite(tomate_chuva, 4, 4),
        "gc": sprite(guarda_chuva, 2, 4),
        "gotas": sprite(gotas_chuva, 4, 8),
        "dorme": sprite(tomate_dorme, 2, 1),
        "zz": sprite(zz, 1),
    }

    for layer in L:
        if layer.get("type") == "sprite":
            sp = sprites[layer["sprite"]]
            fr0 = sp["frames"][0] if "frames" in sp else sp["px"]
            sw, sh = len(fr0[0]) * layer["size"], len(fr0) * layer["size"]
            pts = layer["motion"]["keys"] if "motion" in layer else [{"x": layer["x"], "y": layer["y"]}]
            for pt in pts:
                assert 46 <= pt["x"] and pt["x"] + sw <= 46 + 148, (layer["sprite"], pt, sw)
                assert 28 <= pt["y"] and pt["y"] + sh <= 28 + 120, (layer["sprite"], pt, sh)

    desc = "Tomatinho animado: dia, chuva, meta de focos e sono à noite"
    assert len(desc.encode("utf8")) <= 63, len(desc.encode("utf8"))

    meta = {
        "format": 2,
        "author": "davicorrea0",
        "id": "tomatinho",
        "name": "Tomatinho",
        "name_en": "Little Tomato",
        "name_es": "Tomatito",
        "desc": desc,
        "desc_en": "Animated tomato reacting to day, rain, focus goal and night",
        "desc_es": "Tomatito animado: dia, lluvia, meta de focos y sueno de noche",
        "bg": parede,
    }
    return meta, sprites, L


def escrever(nome, meta, sprites, layers, pasta="faces"):
    assert len(layers) <= 48, len(layers)
    nm = sum(1 for l in layers if "motion" in l)
    assert nm <= 12, nm
    assert len(sprites) <= 12, len(sprites)
    c = cru(sprites)
    assert c <= 8192, c
    raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    destino = os.path.join(raiz, pasta, nome)

    def compacto(o):
        return json.dumps(o, ensure_ascii=False, separators=(",", ":"))

    out = ["{"]
    for k, v in meta.items():
        out.append("  %s: %s," % (json.dumps(k), compacto(v)))
    out.append('  "sprites": {')
    nomes = list(sprites)
    for i, n in enumerate(nomes):
        sp, fim = sprites[n], ("," if i < len(nomes) - 1 else "")
        if "px" in sp:
            out.append("    %s: %s%s" % (json.dumps(n), compacto(sp), fim))
            continue
        out.append('    %s: {"fps":%d,"pal":%s,"frames":[' % (json.dumps(n), sp["fps"], compacto(sp["pal"])))
        for j, q in enumerate(sp["frames"]):
            out.append("      " + compacto(q) + ("," if j < len(sp["frames"]) - 1 else ""))
        out.append("    ]}" + fim)
    out.append("  },")
    out.append('  "layers": [')
    for i, l in enumerate(layers):
        out.append("    " + compacto(l) + ("," if i < len(layers) - 1 else ""))
    out.append("  ]")
    out.append("}")
    txt = "\n".join(out) + "\n"
    with open(destino, "w", encoding="utf8", newline="\n") as f:
        f.write(txt)
    tam = len(txt.encode("utf8"))
    assert tam <= 24576, tam
    print("%s: %d camadas, %d sprites, %d B de sprites (crus), %d com motion, %d B" % (
        nome, len(layers), len(sprites), c, nm, tam))


if __name__ == "__main__":
    escrever("tomatinho.json", *pacote_tomatinho())
