#!/usr/bin/env python3
"""Gera assets/tomate_anim_*.txt: os quadros do Tomatinho animado no mostrador Tomate (face_tomate.cpp).

Regra canonica (docs/TOMATINHO-ANIMADO.md, PR #234): o quadro 0 de cada estado e o sprite parado de
assets/tomate_*.txt, pixel a pixel; os outros quadros so mudam o corpo pelas formas elasticas aprovadas
(TOMATE_BASE 16x15, SQUISH_18x14, STRETCH_16x16, SQUASH_20x12, STRETCH_14x17), com as mesmas cores
de assets/paletas/tomate.txt. O rosto e os acessorios saem do proprio sprite canonico.

Cada estado vira um sprite de varios quadros do mesmo tamanho (a "caixa"). A ordem e o tempo dos
quadros ficam em face_tomate.cpp (ANIM): aqui so se desenha.

Uso: python sim/gerar_tomate_anim.py   (depois: node assets/gerar.js, que o sim/build.sh ja roda)
"""
import os

AQUI = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(AQUI, "..", "assets")


def canonico(nome):
    """Linhas de pixels de assets/<nome>.txt (um quadro so) e as linhas "cor" proprias dele."""
    linhas, cores = [], []
    with open(os.path.join(ASSETS, nome + ".txt"), encoding="utf-8") as f:
        for raw in f:
            l = raw.split("   #")[0].strip()
            if not l or l.startswith("#") or l.startswith("paleta"):
                continue
            if l.startswith("cor "):
                cores.append(raw.rstrip("\n"))
                continue
            linhas.append(l)
    return linhas, cores


class Grade:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.g = [["."] * w for _ in range(h)]

    def p(self, x, y, c):
        assert 0 <= x < self.w and 0 <= y < self.h, (x, y, c)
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


# ====================================================================== formas aprovadas (PR #234)
# Copia das formas de sim/gerar_tomatinho.py (#234). Divida: quando o #234 entrar, importar de la em vez de copiar.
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
STRETCH_16x16 = TOMATE_BASE[:8] + ["rRRRRRRRRRRRRRRr"] + TOMATE_BASE[8:]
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
CORPO = set("RrhGg.")


def rosto(canon):
    """Pixels do rosto (olhos, boca, bochechas, brilho) do sprite canonico: (coluna, linha, cor)."""
    return [(x, y, c) for y, l in enumerate(canon[:15]) for x, c in enumerate(l) if c not in CORPO and y >= 6]


def com_rosto(forma, x0, y0, face, mapa_linha, dx=0):
    """Forma elastica no lugar (x0, y0) da caixa com o rosto canonico; mapa_linha: linha do canonico -> da forma."""
    def f(g):
        g.carimba(x0, y0, forma)
        for x, y, c in face:
            g.p(x0 + x + dx, y0 + mapa_linha(y), c)
    return f


# O rosto acompanha o topo da forma: sobe 1 linha no stretch (a cabeca cresce) e desce 1 no squish.
MESMA_LINHA = lambda y: y


def quadros(w, h, fns):
    out = []
    for fn in fns:
        g = Grade(w, h)
        fn(g)
        out.append(g.linhas())
    return out


def carimbo(linhas, x0, y0):
    return lambda g: g.carimba(x0, y0, linhas)


def depois(*fns):
    def f(g):
        for fn in fns:
            fn(g)
    return f


# ====================================================================== estados
def dia():
    """18x16; canonico em (1,1). 0 parado, 1 inspira (stretch), 2 amassa (squish), 3 pisca."""
    c, _ = canonico("tomate_feliz")
    face = rosto(c)
    pisca = [(x, y, k) for x, y, k in face if not (k == "k" and y in (8, 9))] + [(4, 9, "k"), (5, 9, "k"), (10, 9, "k"), (11, 9, "k")]
    return quadros(18, 16, [
        carimbo(c, 1, 1),
        com_rosto(STRETCH_16x16, 1, 0, face, MESMA_LINHA),
        com_rosto(SQUISH_18x14, 0, 2, face, MESMA_LINHA, dx=1),
        com_rosto(TOMATE_BASE, 1, 1, pisca, lambda y: y),
    ]), []


def noite():
    """18x16; canonico em (1,1). 0 dormindo, 1 solta o ar (squish): respiracao lenta."""
    c, _ = canonico("tomate_dormindo")
    face = rosto(c)
    return quadros(18, 16, [
        carimbo(c, 1, 1),
        com_rosto(SQUISH_18x14, 0, 2, face, MESMA_LINHA, dx=1),
    ]), []


def _rosto_festa(g, x0, ey, aberta):
    """Rosto ^ ^ de assets/tomate_comemorando.txt (largura 12) com a boca aberta ou fechada."""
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


def _bracinhos(g, lx, rx, y):
    """Bracinhos curtos canonicos (tomate_comemorando.txt) presos aos ombros, para cima."""
    g.p(lx - 1, y, "r"); g.r(lx, y + 1, 2, 1, "r"); g.p(lx + 1, y + 1, "R")
    g.p(rx + 1, y, "r"); g.r(rx - 1, y + 1, 2, 1, "r"); g.p(rx - 1, y + 1, "R")


def meta():
    """20x17; canonico em (2,1) (pes na linha 15, igual aos outros). 0 parado, 1 agacha (squash), 2 no ar (stretch + bracinhos).
    O pulo (subir e descer) e feito no codigo, mudando o y do quadro 2."""
    c, cores = canonico("tomate_comemorando")

    def agacha(g):
        g.carimba(0, 4, SQUASH_20x12)
        _rosto_festa(g, 4, 9, False)

    def no_ar(g):
        g.carimba(3, 0, STRETCH_14x17)
        _bracinhos(g, 3, 16, 2)
        _rosto_festa(g, 4, 8, True)
        g.p(0, 1, "Y"); g.p(19, 3, "B"); g.p(1, 8, "B"); g.p(18, 9, "Y")  # confete do canonico em volta
    return quadros(20, 17, [carimbo(c, 2, 1), agacha, no_ar]), cores


def chuva():
    """22x25: o tomate do TAMANHO NORMAL (TOMATE_BASE 16x15) segurando o guarda-chuva pelo cabo ao lado, com a cupula
    por cima. E a composicao do Tomatinho aprovado no #234 (guarda_chuva + tomate_chuva), juntada num sprite so.
    O sprite parado tomate_guarda_chuva.txt tem um tomate menor: aqui ele nao encolhe ao abrir o guarda-chuva.
    0 parado, 1 e 2 a cupula balanca 1 celula (cabo e tomate parados), 3 pisca. Respingos alternam na cupula."""
    cores = ["cor Y #ffc428   # guarda-chuva", "cor y #c8780c   # contorno do guarda-chuva",
             "cor c #5a3a2a   # cabo", "cor C #c4ecff   # respingos"]

    def cupula(g, dx, resp):
        g.r(11 + dx, 1, 2, 1, "y")  # ponteira
        g.r(7 + dx, 2, 10, 1, "y")
        g.r(4 + dx, 3, 16, 1, "Y"); g.r(4 + dx, 3, 2, 1, "y"); g.r(18 + dx, 3, 2, 1, "y"); g.p(7 + dx, 3, "w")
        g.r(2 + dx, 4, 19, 1, "Y"); g.p(2 + dx, 4, "y"); g.p(20 + dx, 4, "y"); g.p(5 + dx, 4, "w")
        g.r(1 + dx, 5, 20, 1, "Y"); g.p(1 + dx, 5, "y"); g.p(20 + dx, 5, "y"); g.p(4 + dx, 5, "w")
        g.r(1 + dx, 6, 20, 1, "y")
        if resp == 0:
            g.p(5 + dx, 0, "C"); g.p(16 + dx, 0, "C"); g.p(2 + dx, 2, "C")
        else:
            g.p(3 + dx, 1, "C"); g.p(18 + dx, 1, "C"); g.p(20 + dx, 2, "C")

    def tomate(g, pisca):
        x0, y0 = 1, 9  # tomate_chuva do #234 (20x16) logo abaixo da cupula
        g.carimba(x0 + 1, y0 + 1, TOMATE_BASE)
        if pisca:
            g.r(x0 + 5, y0 + 10, 2, 1, "k"); g.r(x0 + 11, y0 + 10, 2, 1, "k")
        else:  # olhando para a chuva
            g.r(x0 + 6, y0 + 9, 1, 2, "k"); g.r(x0 + 11, y0 + 9, 1, 2, "k")
        g.p(x0 + 4, y0 + 11, "p"); g.p(x0 + 13, y0 + 11, "p")
        g.p(x0 + 7, y0 + 12, "k"); g.p(x0 + 10, y0 + 12, "k"); g.r(x0 + 8, y0 + 13, 2, 1, "k")
        for yy in range(-2, 14):  # cabo (coluna 18 da caixa) do fim da cupula ate o gancho J
            g.p(x0 + 17, y0 + yy, "c")
        g.p(x0 + 18, y0 + 14, "c"); g.p(x0 + 17, y0 + 14, "c"); g.p(x0 + 18, y0 + 13, "c")
        g.p(x0 + 16, y0 + 10, "r"); g.p(x0 + 17, y0 + 10, "R"); g.p(x0 + 17, y0 + 11, "r")  # maozinha

    def q(dx, resp, pisca):
        def f(g):
            tomate(g, pisca)
            cupula(g, dx, resp)
        return f
    return quadros(22, 25, [q(0, 0, False), q(-1, 1, False), q(1, 0, False), q(0, 1, True)]), cores


def frio():
    """18x16; canonico em (1,0). 0 parado, 1 ponta do cachecol balanca, 2 aperta os olhos. O tremor e no codigo (x +-1 px)."""
    c, cores = canonico("tomate_cachecol")

    def ponta(g):
        g.carimba(1, 0, c)
        # linha 14 "....sLSsrrrr....": a ponta vai 1 celula para a esquerda e o contorno do corpo aparece
        g.r(1 + 3, 14, 4, 1, "."); g.carimba(1 + 3, 14, ["sLSsr"])
        g.r(1 + 3, 15, 4, 1, "."); g.carimba(1 + 3, 15, ["s.s"])

    def aperta(g):
        g.carimba(1, 0, c)
        for x in (5, 10):
            g.p(1 + x, 6, "R")
        g.p(1 + 4, 7, "k"); g.p(1 + 11, 7, "k")  # olhos > <, bem apertados
    return quadros(18, 16, [carimbo(c, 1, 0), ponta, aperta]), cores


def calor():
    """18x16; canonico em (1,1). 0 parado, 1 respira (stretch), 2 e 3 reflexo varrendo as lentes."""
    c, _ = canonico("tomate_oculos")
    face = rosto(c)

    def reflexo(passo):
        def f(g):
            g.carimba(1, 1, c)
            for x in (4, 10):
                g.p(1 + x, 1 + 8, "k")
            if passo == 0:
                g.p(1 + 5, 1 + 8, "w"); g.p(1 + 11, 1 + 8, "w")
            else:
                g.p(1 + 6, 1 + 9, "w"); g.p(1 + 12, 1 + 9, "w")
        return f
    return quadros(18, 16, [carimbo(c, 1, 1), com_rosto(STRETCH_16x16, 1, 0, face, MESMA_LINHA), reflexo(0), reflexo(1)]), []


ESTADOS = [
    ("dia", dia, "Dia: respira (stretch), amassa de leve (squish) e pisca."),
    ("noite", noite, "Noite: dormindo, respiracao lenta (squish)."),
    ("meta", meta, "Meta batida: agacha (squash) e pula com os bracinhos (stretch); a altura do pulo e do codigo."),
    ("chuva", chuva, "Chuva ou chuva chegando: tomate do tamanho normal com o guarda-chuva; a cupula balanca e ele pisca."),
    ("frio", frio, "Frio ou neve: a ponta do cachecol balanca e o tomate aperta os olhos; o tremor e do codigo."),
    ("calor", calor, "Calor: respira e um reflexo varre os oculos escuros."),
]


def escrever():
    for nome, fn, desc in ESTADOS:
        qs, cores = fn()
        txt = [f"# {desc}", "# GERADO por sim/gerar_tomate_anim.py: mude o gerador, nao este arquivo.", "# Ordem e tempo dos quadros em face_tomate.cpp.", "paleta tomate"]
        txt += cores
        txt.append("ms 100")  # so para o gerar.js e a folha de previa; o firmware usa a tabela ANIM
        for q in qs:
            txt.append("")
            txt.append("quadro")
            txt += q
        with open(os.path.join(ASSETS, f"tomate_anim_{nome}.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(txt) + "\n")
        print(f"assets/tomate_anim_{nome}.txt: {len(qs[0][0])}x{len(qs[0])}, {len(qs)} quadros")


if __name__ == "__main__":
    escrever()
