#!/usr/bin/env python3
"""Gera sim/apps-seeds/pc-tomate.json (formato 2, firmware 1.27+): o Tomatinho canonico reagindo ao PC.

Os estados vem do campo x.pc_st que o miniapps/tomatepc manda (OK, FOCO, DISTR, AFK, MUSICA, CALL, IA, FESTA,
QUENTE; sem dados = PC desligado). Mesmo palco, mesma silhueta 16x15 e mesma paleta de faces/tomatinho.json
(sim/gerar_tomatinho.py): so squash-and-stretch, expressoes fieis e acessorios canonicos (fone, notebook, chama).

  OK      -> dia (pulinho e 16 expressoes)        FOCO   -> concentrado no notebook, respirando
  CALL    -> notebook, parado (quieto)            DISTR  -> suando e tremendo (bronca)
  QUENTE  -> suando, ofegante                     AFK    -> bocejo
  MUSICA  -> fone, balanco no compasso e notas    IA     -> chama ao lado, determinado
  FESTA   -> chama ao lado, pulando               sem dados -> dormindo ("PC OFF")

Os valores de x.pc_st sao exclusivos: cada estado tem as proprias camadas e nao precisa de cobertura.
Uso: python sim/gerar_tomatinho_pc.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gerar_tomatinho as gt  # noqa: E402
from gerar_tomatinho import Grade, TOMATE_BASE, SQUISH_18x14, STRETCH_16x16, S, CHAO, mov, balanco, respira  # noqa: E402

# ====================================================================== Paleta dos estados do PC
CORES = {
    "R": "#E8402F", "r": "#A8261E", "h": "#FF9178",
    "G": "#60C454", "g": "#2E8034",
    "k": "#280E0C", "p": "#FFA0A0", "m": "#7A1010", "w": "#FFFFFF",
    "A": "#3A3D4A", "a": "#6C7388",
    "t": "#4FD6E8", "Y": "#FFC428", "y": "#C8780C",
    "o": "#2A2A34", "K": "#1A2030", "B": "#4F8DFF", "M": "#C8CCD4", "N": "#8A909C",
    "d": "#3A2A20", "l": "#F0ECE4", "L": "#C8C0B4", "c": "#6B3E26", "s": "#C8D0DC",
    "u": "#8FDCFF", "S": "#4F8DFF", "z": "#9CC0FF", "b": "#2A52B0",
    "P": "#FF5A2A", "W": "#FFF4C0", "C": "#C4ECFF",
}


def musica_tom(q):
    """18 x 17, 4 quadros a 6 fps: Tomatinho com fone de ouvido curtindo na batida."""
    g = Grade(18, 17)
    squish = q in (1, 3)
    dy = 1 if squish else 0
    g.carimba(0 if squish else 1, 3 if squish else 2, SQUISH_18x14 if squish else TOMATE_BASE)
    # Arco fino no topo (folhas verdes continuam visiveis embaixo!)
    g.r(5, 0 + dy, 8, 1, "A"); g.r(6, 0 + dy, 6, 1, "a")
    g.p(3, 1 + dy, "A"); g.p(4, 1 + dy, "A"); g.p(13, 1 + dy, "A"); g.p(14, 1 + dy, "A")
    g.p(2, 2 + dy, "A"); g.p(15, 2 + dy, "A")
    for yy in range(3 + dy, 8 + dy):
        g.p(1, yy, "A"); g.p(16, yy, "A")
    # Conchas almofadadas laterais
    g.r(0, 8 + dy, 2, 4, "A"); g.r(1, 9 + dy, 1, 2, "a")
    g.r(16, 8 + dy, 2, 4, "A"); g.r(16, 9 + dy, 1, 2, "a")
    # Rosto curtindo a musica (^ ^ e - - alternando no ritmo, sorriso cantarolando)
    ey = 9 + dy
    if q in (0, 2):
        for ex in (6, 11):
            g.p(ex, ey, "k"); g.p(ex - 1, ey + 1, "k"); g.p(ex + 1, ey + 1, "k")
    else:
        g.r(5, ey + 1, 3, 1, "k"); g.r(10, ey + 1, 3, 1, "k")
    g.p(4, ey + 2, "p"); g.p(13, ey + 2, "p")
    if q == 3:
        g.r(8, ey + 3, 2, 1, "k"); g.r(8, ey + 4, 2, 1, "m")
    else:
        g.p(7, ey + 3, "k"); g.p(10, ey + 3, "k"); g.r(8, ey + 4, 2, 1, "k")
    return g.linhas()


def notas_musicais(q):
    """8 x 8, 2 quadros a 4 fps: colcheia balancando."""
    g = Grade(8, 8)
    dx = 0 if q == 0 else 1
    g.r(4 + dx, 1, 2, 1, "t"); g.p(5 + dx, 2, "t")
    for yy in range(2, 6):
        g.p(4, yy, "t")
    g.r(2, 5, 3, 2, "t")
    g.p(1, 1, "Y") if q == 0 else g.p(6, 6, "Y")
    return g.linhas()


NOTE_BASE = [
    "..oooooooooooo..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..okkkkkkkkkko..",
    "..oooooooooooo..",
    ".ommmmmmmmmmmmo.",
    "ommmmmmmmmmmmmmo",
    "oMMMMMMMMMMMMMMo",
    ".oooooooooooooo.",
    "................",
]


def foco_tom(q):
    """16 x 15, 8 quadros a 4 fps: concentrado com sobrancelhas de tomate_focado olhando o codigo."""
    g = Grade(16, 15)
    g.carimba(0, 0, TOMATE_BASE)
    g.p(4, 6, "k"); g.p(11, 6, "k")
    g.p(5, 7, "k"); g.p(10, 7, "k")
    if q == 7:
        g.r(5, 9, 2, 1, "k"); g.r(10, 9, 2, 1, "k")
    else:
        dx = 1 if q in (0, 1, 2, 5, 6) else 0
        g.p(5 + dx, 9, "k"); g.p(10 + dx, 9, "k")
    g.r(6, 12, 4, 1, "k")
    return g.linhas()


def foco_note(q):
    """16 x 15, 4 quadros a 4 fps: notebook do assets/notebook.txt com codigo rolando."""
    g = Grade(16, 15)
    # Trocar k por K, m por M, M por N para nao colidir com k do tomate caso compartilhasse (aqui e outro sprite)
    mapa = {"k": "K", "m": "M", "M": "N"}
    g.carimba(0, 0, ["".join(mapa.get(c, c) for c in l) for l in NOTE_BASE])
    linhas_cod = [
        (4, "GGG"), (5, "BBBB"), (6, "YYkGGG"), (7, "BBB"), (8, "GGGkYY"), (9, "BBBB"),
    ]
    for row in range(2, 8):
        _, seg = linhas_cod[(row + q) % len(linhas_cod)]
        for i, ch in enumerate(seg):
            if 4 + i < 12:
                g.p(4 + i, row, ch if ch != "k" else "K")
    return g.linhas()


def bocejo_tom(q):
    """18 x 16, 8 quadros a 4 fps: bocejo espreguicando e fechando os olhos."""
    g = Grade(18, 16)
    if q in (0, 1):
        g.carimba(1, 1, TOMATE_BASE)
        g.r(5, 10, 2, 1, "k"); g.r(11, 10, 2, 1, "k")
        g.r(8, 13, 2, 1, "k")
    elif q == 2:
        g.carimba(1, 1, TOMATE_BASE)
        g.r(5, 10, 2, 1, "k"); g.r(11, 10, 2, 1, "k")
        g.p(4, 11, "p"); g.p(13, 11, "p")
        g.r(8, 12, 2, 1, "k"); g.r(8, 13, 2, 1, "m")
    elif q in (3, 4):
        g.carimba(1, 0, STRETCH_16x16)
        # Olhos bem apertadinhos no bocejo e boca redonda grande
        g.p(5, 8, "k"); g.p(6, 9, "k"); g.p(5, 10, "k")
        g.p(12, 8, "k"); g.p(11, 9, "k"); g.p(12, 10, "k")
        g.p(4, 11, "p"); g.p(13, 11, "p")
        g.r(7, 11, 4, 1, "k")
        g.p(7, 12, "k"); g.r(8, 12, 2, 1, "m"); g.p(10, 12, "k")
        g.r(8, 13, 2, 1, "k")
    elif q == 5:
        g.carimba(1, 1, TOMATE_BASE)
        g.r(5, 10, 2, 1, "k"); g.r(11, 10, 2, 1, "k")
        g.r(8, 12, 2, 1, "k"); g.r(8, 13, 2, 1, "m")
    else:
        g.carimba(0, 2, SQUISH_18x14)
        g.r(5, 10, 2, 1, "k"); g.r(11, 10, 2, 1, "k")
        g.r(8, 13, 2, 1, "k")
    return g.linhas()


def suor_tom(q):
    """18 x 15, 4 quadros a 6 fps: ofegante, olhos arregalados e sobrancelhas preocupadas."""
    g = Grade(18, 15)
    g.carimba(0, 1, SQUISH_18x14)
    # Sobrancelhas preocupadas (/ \)
    g.p(5, 6, "k"); g.p(4, 7, "k")
    g.p(12, 6, "k"); g.p(13, 7, "k")
    # Olhos arregalados (2x2)
    g.r(5, 8, 2, 2, "k"); g.r(11, 8, 2, 2, "k")
    g.p(4, 10, "p"); g.p(13, 10, "p")
    if q % 2 == 0:
        g.r(7, 11, 4, 1, "k"); g.r(8, 12, 2, 1, "m")
    else:
        g.p(7, 12, "k"); g.r(8, 11, 2, 1, "k"); g.p(10, 12, "k")
    return g.linhas()


def gota_suor(q):
    """4 x 6, 2 quadros a 6 fps: gotinha de suor caindo."""
    g = Grade(4, 6)
    g.p(1, 0, "u"); g.p(1, 1, "u"); g.p(2, 1, "u")
    g.r(0, 2, 3, 2, "u"); g.p(1, 2, "w") if q == 0 else g.p(1, 3, "w")
    g.r(1, 4, 2, 1, "u")
    return g.linhas()


CHAMA_BASE = [
    "...r....",
    "...rr...",
    "..rPr...",
    "..rPPr.r",
    ".rPPPrrP",
    ".rPYPPPr",
    "rPPYYPPr",
    "rPYYWYPr",
    "rPYWWYPr",
    ".rPYYPr.",
    "..rrrr..",
]


def chama_tom(q):
    """18 x 16, 4 quadros a 8 fps: tomate embalado e focado ao lado da chama."""
    g = Grade(18, 16)
    if q == 1:
        g.carimba(0, 2, SQUISH_18x14)
        oy = 1
    elif q == 2:
        g.carimba(1, 0, STRETCH_16x16)
        oy = 0
    else:
        g.carimba(1, 1, TOMATE_BASE)
        oy = 1
    # Sobrancelhas determinadas + sorrisao confiante
    g.p(5, 6 + oy, "k"); g.p(12, 6 + oy, "k")
    g.p(6, 7 + oy, "k"); g.p(11, 7 + oy, "k")
    g.p(6, 9 + oy, "k"); g.p(11, 9 + oy, "k")
    g.p(4, 10 + oy, "p"); g.p(13, 10 + oy, "p")
    g.p(7, 11 + oy, "k"); g.p(10, 11 + oy, "k"); g.r(8, 12 + oy, 2, 1, "k")
    return g.linhas()


def fogo_chama(q):
    """8 x 11, 4 quadros a 8 fps: chama de assets/chama.txt tremulando."""
    g = Grade(8, 11)
    g.carimba(0, 0, CHAMA_BASE)
    if q in (1, 3):
        g.p(3, 0, "."); g.p(4, 0, "r")
        g.p(3, 1, "r"); g.p(4, 1, "P")
    if q == 2:
        g.p(2, 7, "Y"); g.p(3, 6, "W")
    elif q == 3:
        g.p(4, 6, "W"); g.p(5, 7, "Y")
    return g.linhas()


def sprite(fn, n, fps=None):
    """Como gt.sprite, mas com a paleta dos acessorios (as cores do tomate sao as mesmas de gt.CORES)."""
    frames = [fn(q) for q in range(n)]
    usados = sorted({c for q in frames for l in q for c in l if c != "."})
    assert len(usados) <= 15, (fn.__name__, usados)
    pal = {c: CORES[c] for c in usados}
    if n == 1:
        return {"pal": pal, "px": frames[0]}
    return {"fps": fps, "pal": pal, "frames": frames}


# rotulo do estado (canto direito, acima do contador de focos): texto pt/en/es e cor
ESTADOS = {
    "OK": ({"pt": "PC OK", "en": "PC OK", "es": "PC OK"}, "#60C454"),
    "FOCO": ({"pt": "FOCO", "en": "FOCUS", "es": "FOCO"}, "#7DD3FC"),
    "CALL": ({"pt": "CALL", "en": "CALL", "es": "LLAMADA"}, "#FF8E72"),
    "DISTR": ({"pt": "VOLTA!", "en": "BACK!", "es": "VUELVE!"}, "#FF6A70"),
    "QUENTE": ({"pt": "QUENTE", "en": "HOT", "es": "CALOR"}, "#FFA94D"),
    "AFK": ({"pt": "AUSENTE", "en": "AWAY", "es": "AUSENTE"}, "#9BB4D8"),
    "MUSICA": ({"pt": "MUSICA", "en": "MUSIC", "es": "MUSICA"}, "#4FD6E8"),
    "IA": ({"pt": "IA", "en": "AI", "es": "IA"}, "#FFD23F"),
    "FESTA": ({"pt": "FEITO!", "en": "DONE!", "es": "HECHO!"}, "#7DFFA6"),
}


def pacote_pc():
    parede = "#24201f"

    def st(v):
        return "x.pc_st=" + v

    def tremor(x, y):
        return mov(400, (0, x, y), (100, x + 2, y), (200, x, y), (300, x - 2, y), (400, x, y))

    L = [
        {"type": "rect", "x": 0, "y": CHAO, "w": 240, "h": 2, "color": "#3a3936"},
        {"type": "rect", "x": 88, "y": CHAO + 2, "w": 64, "h": 3, "r": 1, "color": "#151514"},

        # sem dados: PC desligado, tomate dormindo
        {"type": "sprite", "sprite": "dorme", "size": S, "when": "!x.pc_st", "motion": respira(84, 88)},
        # OK: o dia do faces/tomatinho.json
        {"type": "sprite", "sprite": "trab", "size": S, "when": st("OK"),
         "motion": mov(1000, (0, 84, 84), (250, 84, 84), (450, 84, 78), (625, 84, 84), (1000, 84, 84))},
        {"type": "sprite", "sprite": "rosto", "size": S, "when": st("OK"),
         "motion": mov(1000, (0, 96, 112), (175, 96, 114), (450, 96, 106), (675, 96, 114), (750, 96, 112), (1000, 96, 112))},
        # MUSICA: fone, balanco no compasso, notas subindo dos dois lados
        {"type": "sprite", "sprite": "fone", "size": S, "when": st("MUSICA"), "motion": balanco(84, 80, 4, 667)},
        {"type": "sprite", "sprite": "notas", "size": 3, "when": st("MUSICA"), "motion": mov(1200, (0, 56, 84), (1200, 52, 52))},
        {"type": "sprite", "sprite": "notas", "size": 3, "when": st("MUSICA"), "motion": mov(1200, (0, 160, 74), (1200, 164, 48))},
        # FOCO: concentrado no notebook, respirando; CALL: o mesmo, parado (quieto no microfone)
        {"type": "sprite", "sprite": "foco", "size": S, "when": st("FOCO"), "motion": respira(78, 88)},
        {"type": "sprite", "sprite": "note", "size": 3, "when": st("FOCO"), "x": 146, "y": 103},
        {"type": "sprite", "sprite": "foco", "size": S, "when": st("CALL"), "x": 78, "y": 88},
        {"type": "sprite", "sprite": "note", "size": 3, "when": st("CALL"), "x": 146, "y": 103},
        # DISTR: suando e tremendo; QUENTE: suando, ofegante
        {"type": "sprite", "sprite": "suor", "size": S, "when": st("DISTR"), "motion": tremor(84, 88)},
        {"type": "sprite", "sprite": "gota", "size": 3, "when": st("DISTR"), "x": 158, "y": 84},
        {"type": "sprite", "sprite": "suor", "size": S, "when": st("QUENTE"), "motion": respira(84, 88)},
        {"type": "sprite", "sprite": "gota", "size": 3, "when": st("QUENTE"), "x": 158, "y": 84},
        # AFK: bocejo
        {"type": "sprite", "sprite": "bocejo", "size": S, "when": st("AFK"), "motion": respira(84, 84)},
        # IA: determinado ao lado da chama; FESTA: pulando ao lado da chama
        {"type": "sprite", "sprite": "chama", "size": S, "when": st("IA"), "motion": respira(70, 84)},
        {"type": "sprite", "sprite": "fogo", "size": S, "when": st("IA"), "x": 154, "y": 100},
        {"type": "sprite", "sprite": "chama", "size": S, "when": st("FESTA"), "motion": balanco(70, 84, 5, 500)},
        {"type": "sprite", "sprite": "fogo", "size": S, "when": st("FESTA"), "x": 154, "y": 100},

        # topo: o que o PC diz (titulo e subtitulo); sem dados, a data
        {"type": "text", "x": 12, "y": 12, "font": "pixel", "size": 2, "color": "#F2EFE6", "text": "{x.pc_tit}",
         "when": "x.pc_st"},
        {"type": "text", "x": 12, "y": 30, "font": "pixel", "size": 2, "color": "#8A8A82", "text": "{x.pc_sub}",
         "when": "x.pc_st"},
        {"type": "text", "x": 12, "y": 12, "font": "pixel", "size": 2, "color": "#8A8A82", "text": "{WD} {DD} {MON}",
         "when": "!x.pc_st"},

        # rodape: barra do PC (pc_pct), hora sempre no mesmo canto, estado e focos do dia
        {"type": "bar", "x": 12, "y": 160, "w": 216, "h": 6, "r": 3, "value": "x.pc_pct",
         "color": "#E8402F", "track": "#3a3936"},
        {"type": "text", "x": 12, "y": 174, "font": "bebas", "size": 50, "color": "#F2EFE6",
         "text": "{HH}:{MM}", "bg": parede},
        {"type": "text", "x": 228, "y": 178, "font": "pixel", "size": 2, "align": "right", "color": "#FFB020",
         "text": "PC OFF", "when": "!x.pc_st"},
    ]
    for v, (txt, cor) in ESTADOS.items():
        L.append({"type": "text", "x": 228, "y": 178, "font": "pixel", "size": 2, "align": "right", "color": cor,
                  "text": txt, "when": st(v)})
    L.append({"type": "text", "x": 228, "y": 198, "font": "pixel", "size": 3, "align": "right", "color": "#F2EFE6",
              "text": "{FOCOS}/{META}"})

    sprites = {
        "trab": gt.sprite(gt.tomate_trab, 8, 8),
        "rosto": gt.sprite(gt.tomate_rosto, 16, 4),
        "dorme": gt.sprite(gt.tomate_dorme, 2, 1),
        "fone": sprite(musica_tom, 4, 6),
        "notas": sprite(notas_musicais, 2, 4),
        "foco": sprite(foco_tom, 8, 4),
        "note": sprite(foco_note, 4, 4),
        "suor": sprite(suor_tom, 4, 6),
        "gota": sprite(gota_suor, 2, 6),
        "bocejo": sprite(bocejo_tom, 8, 4),
        "chama": sprite(chama_tom, 4, 8),
        "fogo": sprite(fogo_chama, 4, 8),
    }

    # tudo dentro do palco (o retangulo de cobertura do faces/tomatinho.json), abaixo do texto do topo
    for layer in L:
        if layer.get("type") == "sprite":
            sp = sprites[layer["sprite"]]
            fr0 = sp["frames"][0] if "frames" in sp else sp["px"]
            sw, sh = len(fr0[0]) * layer["size"], len(fr0) * layer["size"]
            pts = layer["motion"]["keys"] if "motion" in layer else [{"x": layer["x"], "y": layer["y"]}]
            for pt in pts:
                assert 46 <= pt["x"] and pt["x"] + sw <= 46 + 148, (layer["sprite"], pt, sw)
                assert 46 <= pt["y"] and pt["y"] + sh <= CHAO, (layer["sprite"], pt, sh)

    # referencias x. diferentes (XREF_MAX = 12 no facepack.cpp): os 9 valores de pc_st, pc_st e pc_pct
    refs = {l["when"].lstrip("!") for l in L if l.get("when", "").lstrip("!").startswith("x.")}
    refs |= {l["value"] for l in L if str(l.get("value", "")).startswith("x.")}
    assert len(refs) <= 12, sorted(refs)

    desc = "Tomatinho reagindo ao PC: foco, distração, call, música e IA"
    assert len(desc.encode("utf8")) <= 63, len(desc.encode("utf8"))
    meta = {
        "format": 2,
        "author": "davicorrea0",
        "id": "pc-tomate",
        "name": "Tomate PC",
        "name_en": "PC Tomato",
        "name_es": "Tomate PC",
        "desc": desc,
        "desc_en": "Little tomato reacting to the PC: focus, calls, music and AI",
        "desc_es": "Tomatito reaccionando al PC: foco, llamadas, musica e IA",
        "bg": parede,
    }
    return meta, sprites, L


if __name__ == "__main__":
    gt.escrever("pc-tomate.json", *pacote_pc(), pasta="sim/apps-seeds")
