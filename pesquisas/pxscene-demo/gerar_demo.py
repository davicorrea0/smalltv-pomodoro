#!/usr/bin/env python3
"""
Protótipo executável do motor pxscene (formato binário PXS1 / .pxs)
Cena demo: "Santuário do Penhasco" (120x120 lógico em escala 2x -> 240x240)

Gera:
  - santuario.pxs         (cartucho binário PXS1 real com paletas Dia/Noite + RLE + scroll + sprites)
  - santuario-dia.gif     (GIF animado 240x240 decodificado direto do .pxs, paleta Dia)
  - santuario-noite.gif   (GIF animado 240x240 decodificado direto do .pxs, paleta Noite)
  - santuario-relogio.png (prévia 240x240 com HUD de relógio/clima do SmallTV por cima)
  - camadas.png           (prancha com todas as camadas separadas, tamanhos em bytes e Dia vs Noite)
  - preview.html          (visualizador interativo standalone com decodificador PXS1 em JS)
"""

from __future__ import annotations

import base64
import math
import os
import struct
from pathlib import Path
from typing import List, Tuple

from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent
W, H, SCALE, FPS = 120, 120, 2, 10
TOTAL_FRAMES = 60  # 60 quadros @ 100 ms = 6,0 s (loop exato do scroll 180x60 e dos sprites de 10 quadros)
FRAME_MS = 100


def rgb565_quantize(r: int, g: int, b: int) -> Tuple[int, int, int, int]:
    """Quantiza RGB888 para o RGB565 real do painel ST7789 e devolve (r8, g8, b8, rgb565_be)."""
    r5 = (r >> 3) & 0x1F
    g6 = (g >> 2) & 0x3F
    b5 = (b >> 3) & 0x1F
    val = (r5 << 11) | (g6 << 5) | b5
    be = ((val & 0xFF) << 8) | (val >> 8)
    rq = (r5 << 3) | (r5 >> 2)
    gq = (g6 << 2) | (g6 >> 4)
    bq = (b5 << 3) | (b5 >> 2)
    return rq, gq, bq, val


def build_palettes():
    """Paleta de 64 cores (0 = transparente) com variantes Dia e Noite em RGB565."""
    day_raw = {
        0: (0, 0, 0),
        # 1..14: Vale distante (perspectiva atmosférica pastel)
        1: (168, 224, 184),   # névoa/horizonte claro
        2: (146, 212, 166),   # prado claro distante
        3: (126, 198, 152),   # prado médio distante
        4: (106, 182, 138),   # prado sombreado
        5: (204, 212, 178),   # topo de encosta calcária
        6: (176, 184, 150),   # face iluminada de encosta
        7: (146, 156, 128),   # face sombreada de encosta
        8: (118, 132, 112),   # sombra funda da encosta
        9: (96, 168, 132),    # copa de árvore clara
        10: (76, 148, 116),   # copa de árvore média
        11: (58, 122, 98),    # copa de árvore escura / sombra
        12: (126, 212, 214),  # rio turquesa claro
        13: (98, 188, 196),   # rio turquesa médio
        14: (176, 236, 232),  # brilho da água / margem
        # 15..20: Nuvens em parallax
        15: (252, 252, 255),  # topo branco puro
        16: (232, 240, 255),  # nuvem clara
        17: (202, 214, 244),  # meio-tom azulado
        18: (168, 184, 224),  # sombra suave
        19: (140, 156, 202),  # base sombreada
        20: (184, 220, 236),  # borda translúcida/névoa
        # 21..32: Platô de grama e penhasco em primeiro plano
        21: (162, 222, 88),   # grama iluminada
        22: (132, 200, 72),   # grama principal
        23: (102, 174, 58),   # grama média
        24: (76, 142, 48),    # grama sombreada
        25: (54, 108, 42),    # sombra funda da borda
        26: (146, 122, 104),  # terra/caminho claro
        27: (118, 94, 82),    # terra/pedrinha média
        28: (92, 68, 68),     # paredão do penhasco (luz)
        29: (68, 48, 56),     # paredão do penhasco (sombra)
        30: (48, 34, 44),     # fenda escura do penhasco
        31: (252, 244, 196),  # florzinha creme/pétala
        32: (244, 192, 76),   # miolo da flor
        # 33..41: Santuário e pilares de pedra isométricos
        33: (188, 174, 168),  # chanfro de luz máxima na pedra
        34: (158, 144, 146),  # topo da pedra (iluminado)
        35: (134, 120, 128),  # topo médio / desgaste
        36: (106, 94, 108),   # face esquerda da pedra
        37: (82, 72, 88),     # face esquerda sombreada
        38: (64, 54, 72),     # face direita da pedra (sombra)
        39: (44, 36, 54),     # contorno / fenda profunda
        40: (88, 154, 102),   # musgo na pedra
        41: (54, 92, 102),    # fundo da bacia / poço
        # 42..49: Personagem
        42: (126, 28, 22),    # cabelo ruivo sombra
        43: (178, 44, 28),    # cabelo ruivo médio
        44: (224, 88, 44),    # cabelo ruivo brilho
        45: (248, 208, 92),   # tiara / detalhes dourados
        46: (244, 192, 164),  # pele
        47: (38, 76, 176),    # manto/túnica azul médio
        48: (64, 118, 224),   # manto/túnica azul claro
        49: (28, 34, 68),     # botas / sombra túnica
        # 50..55: PAL_CYCLE — energia fluindo nos circuitos ciano
        50: (32, 134, 144),
        51: (44, 176, 184),
        52: (68, 220, 218),
        53: (148, 252, 242),
        54: (226, 255, 252),
        55: (96, 232, 228),
        # 56..59: PAL_PULSE 1 — orbes nos pilares
        56: (34, 136, 118),
        57: (62, 194, 164),
        58: (128, 240, 206),
        59: (224, 255, 244),
        # 60..63: PAL_PULSE 2 — base do save-point e cortina de luz
        60: (56, 192, 214),
        61: (116, 238, 246),
        62: (192, 252, 255),
        63: (248, 255, 255),
    }

    night_raw = {
        0: (0, 0, 0),
        1: (28, 36, 68),
        2: (24, 42, 66),
        3: (20, 36, 58),
        4: (16, 28, 48),
        5: (48, 56, 92),
        6: (38, 46, 78),
        7: (30, 36, 64),
        8: (22, 26, 48),
        9: (20, 48, 60),
        10: (16, 38, 50),
        11: (12, 26, 38),
        12: (36, 86, 124),
        13: (28, 66, 102),
        14: (68, 132, 168),
        15: (108, 124, 172),
        16: (88, 104, 152),
        17: (68, 82, 128),
        18: (52, 62, 104),
        19: (38, 44, 80),
        20: (56, 72, 118),
        21: (36, 86, 72),
        22: (28, 70, 62),
        23: (22, 54, 52),
        24: (16, 40, 42),
        25: (12, 28, 34),
        26: (58, 54, 72),
        27: (44, 40, 58),
        28: (42, 34, 56),
        29: (30, 24, 44),
        30: (18, 14, 28),
        31: (180, 196, 224),
        32: (132, 156, 192),
        33: (92, 98, 132),
        34: (74, 80, 114),
        35: (60, 64, 96),
        36: (48, 50, 80),
        37: (36, 38, 64),
        38: (28, 28, 50),
        39: (16, 16, 32),
        40: (28, 68, 72),
        41: (20, 48, 68),
        42: (76, 20, 30),
        43: (116, 32, 36),
        44: (158, 62, 52),
        45: (228, 184, 88),
        46: (186, 142, 136),
        47: (28, 56, 144),
        48: (48, 92, 194),
        49: (16, 20, 44),
        # Noite: energia ciano ainda mais vívida e contrastada
        50: (24, 142, 164),
        51: (44, 192, 212),
        52: (78, 236, 238),
        53: (158, 255, 250),
        54: (236, 255, 255),
        55: (108, 242, 240),
        56: (32, 148, 136),
        57: (64, 212, 184),
        58: (144, 252, 224),
        59: (236, 255, 250),
        60: (56, 204, 234),
        61: (124, 246, 255),
        62: (204, 255, 255),
        63: (255, 255, 255),
    }

    def quant(m):
        rgb = []
        u565 = []
        for i in range(64):
            r, g, b = m[i]
            rq, gq, bq, v = rgb565_quantize(r, g, b)
            rgb.append((rq, gq, bq))
            u565.append(v)
        return rgb, u565

    return quant(day_raw), quant(night_raw)


def h2d(x: int, y: int) -> int:
    """Hash determinístico 2D para ruído/textura de pixel art."""
    n = (x * 374761393 + y * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return (n ^ (n >> 16)) & 0xFF


def make_canvas(w: int, h: int, fill: int = 0) -> List[List[int]]:
    return [[fill] * w for _ in range(h)]


def pset(buf: List[List[int]], x: int, y: int, c: int):
    if 0 <= y < len(buf) and 0 <= x < len(buf[0]):
        buf[y][x] = c


def draw_tree(buf: List[List[int]], cx: int, cy: int, rad: int, pal_base=(9, 10, 11)):
    """Árvore pixel art em 3 tons com sombra na base."""
    c_hi, c_mid, c_sh = pal_base
    for dy in range(-rad, rad + 1):
        for dx in range(-rad, rad + 1):
            d2 = dx * dx + dy * dy * 1.25
            if d2 <= rad * rad:
                if dx + dy < -rad * 0.35:
                    c = c_hi
                elif dx + dy > rad * 0.45 or dy > rad * 0.45:
                    c = c_sh
                else:
                    c = c_mid
                pset(buf, cx + dx, cy + dy, c)
    pset(buf, cx, cy + rad + 1, c_sh)


def build_valley_layer() -> List[List[int]]:
    """Camada 0 (120x120): vale distante com terraços calcários, rio sinuoso e árvores."""
    g = make_canvas(W, H, 2)

    # Fundo com gradiente atmosférico em bandas suaves e dithering Bayer 2x2
    bayer = ((0, 2), (3, 1))
    for y in range(H):
        for x in range(W):
            t = y / 88.0
            if t < 0.25:
                v = 1 if (t * 4 < 0.65 or (bayer[y & 1][x & 1] < 2 and t * 4 < 0.9)) else 2
            elif t < 0.58:
                v = 2 if (t < 0.42 or bayer[y & 1][x & 1] == 0) else 3
            else:
                v = 3 if (t < 0.78 or bayer[y & 1][x & 1] == 0) else 4
            g[y][x] = v

    # Terraços de encosta no alto à esquerda e direita
    def draw_terrace(y_fn, x0, x1, height=7):
        for x in range(x0, x1):
            yt = int(round(y_fn(x)))
            pset(g, x, yt, 5)
            pset(g, x, yt + 1, 5)
            for dy in range(2, height):
                # Alternância de sombra/luz conforme inclinação local
                slope = y_fn(x + 1) - y_fn(x - 1)
                c = 6 if slope > -0.15 else 7
                if dy == height - 1:
                    c = 8
                elif (x + dy) % 7 == 0:
                    c = 7
                pset(g, x, yt + dy, c)

    draw_terrace(lambda x: 10 + 3 * math.sin(x * 0.08) + x * 0.16, 0, 56, height=6)
    draw_terrace(lambda x: 24 + 2.5 * math.cos(x * 0.09) - (x - 12) * 0.12, 0, 44, height=6)
    draw_terrace(lambda x: 8 + 3.5 * math.sin(x * 0.07) + (x - 74) * 0.28, 74, 120, height=7)
    draw_terrace(lambda x: 22 + 2.5 * math.cos(x * 0.08) + (x - 86) * 0.22, 84, 120, height=6)

    # Rio sinuoso turquesa serpenteando do alto central até a esquerda
    # Centro aproximado x_river(y)
    river_pts = []
    for y in range(0, 80):
        # Curva em S orgânica
        t = y / 79.0
        cx = 64 - 44 * (t ** 1.15) + 14 * math.sin(t * math.pi * 2.55)
        hw = 2.6 + 2.6 * t + 0.6 * math.sin(t * 7.0)
        river_pts.append((cx, hw))

    for y, (cx, hw) in enumerate(river_pts):
        for x in range(max(0, int(cx - hw - 3)), min(W, int(cx + hw + 4))):
            dx = abs(x - cx)
            if dx <= hw:
                if dx > hw - 1.1 and x > cx:
                    c = 14
                elif (x + y * 2) % 9 == 0 and dx < hw - 0.8:
                    c = 14
                elif dx < hw * 0.55:
                    c = 12
                else:
                    c = 13
                pset(g, x, y, c)
            elif dx <= hw + 1.3:
                pset(g, x, y, 4 if x < cx else 1)

    # Bosques de árvores espalhadas pelo vale
    tree_spots = [
        (12, 18, 2), (18, 17, 2), (25, 20, 2), (34, 15, 2), (48, 10, 2), (53, 14, 2),
        (82, 16, 2), (90, 22, 2), (98, 28, 2), (108, 30, 2), (112, 24, 2),
        (10, 38, 2), (18, 41, 2), (28, 36, 2), (35, 44, 2), (46, 34, 2), (53, 40, 2),
        (68, 28, 2), (74, 33, 2), (82, 36, 2), (62, 16, 2), (71, 14, 2),
        (8, 52, 2), (16, 55, 2), (24, 50, 2), (38, 54, 2), (48, 48, 2),
    ]
    for tx, ty, tr in tree_spots:
        # Evita desenhar árvore em cima da água do rio
        rcx, rhw = river_pts[min(ty, len(river_pts) - 1)]
        if abs(tx - rcx) > rhw + 3:
            draw_tree(g, tx, ty, tr)

    return g


def build_clouds_layer() -> List[List[int]]:
    """
    Camada 1 (180x60) — Banco de nuvens em parallax diagonal contínuo (inclinação 3:1).
    No compositor, o deslocamento por quadro é (+3, -1), então o padrão ao longo da diagonal
    d = (y + x // 3) % 60 permanece perfeitamente alinhado à borda do penhasco, sem cortes
    planos nas bordas superior/inferior e sem emendas ao longo dos 60 quadros!
    """
    tw, th = 180, 60

    # Puffs esculpidos em volta de s=0 (s em [-11..+11]), bem dentro da janela [0..59]
    puffs = [
        (8, -1, 10, 6),
        (24, 1, 12, 7),
        (40, -2, 11, 6),
        (56, 0, 13, 7),
        (73, -1, 11, 6),
        (89, 1, 12, 7),
        (106, -2, 11, 6),
        (122, 0, 13, 7),
        (139, -1, 11, 6),
        (156, 1, 12, 7),
        (171, -1, 10, 6),
        (16, -5, 7, 4),
        (48, -5, 8, 4),
        (81, -5, 7, 4),
        (114, -5, 8, 4),
        (147, -5, 8, 4),
        (32, 5, 8, 4),
        (65, 5, 9, 4),
        (98, 5, 8, 4),
        (131, 5, 9, 4),
        (164, 5, 8, 4),
    ]

    # Centro da faixa em s0 = 49 no espaço modular 0..59:
    # Em x=0: y_centro = 49 (cobre ~40..58); em x=119: y_centro = 49 - 39 = 10 (cobre ~2..19) -> ZERO corte!
    s0 = 49
    cloud = make_canvas(tw, th, 0)
    for ty in range(th):
        for tx in range(tw):
            d = (ty + tx // 3) % th
            s = ((d - s0 + 30) % th) - 30
            best = 999.0
            best_dy = 0.0
            for pu, ps, rx, ry in puffs:
                du = ((tx - pu + tw // 2) % tw) - tw // 2
                ds = s - ps
                nd = math.sqrt((du / rx) ** 2 + (ds / ry) ** 2)
                if nd < best:
                    best = nd
                    best_dy = ds / ry
            if best <= 1.0:
                if best_dy < -0.35 or best < 0.42:
                    c = 15
                elif best_dy < -0.02:
                    c = 16
                elif best_dy < 0.32:
                    c = 17
                elif best_dy < 0.65:
                    c = 18
                else:
                    c = 19
                if best > 0.86 and best_dy < 0.15:
                    c = 16
                cloud[ty][tx] = c
    return cloud


def cliff_edge_y(x: int) -> int:
    """Contorno orgânico da borda do penhasco (de x=0..119)."""
    # Sobe suavemente da esquerda (y=68) até um promontório atrás do pilar direito (y=36) e desce à direita (y=50)
    base = 67 - 0.25 * x
    promontory_l = -7.0 * math.exp(-((x - 42) / 14.0) ** 2)
    promontory_c = -12.0 * math.exp(-((x - 71) / 15.0) ** 2)
    promontory_r = -6.0 * math.exp(-((x - 98) / 13.0) ** 2)
    wiggle = 1.4 * math.sin(x * 0.28) + 0.8 * math.cos(x * 0.63)
    return int(round(base + promontory_l + promontory_c + promontory_r + wiggle))


def iso_fill_diamond(buf, cx: int, cy: int, rx: int, ry: int, c: int):
    """Preenche um losango 2:1 centrado em (cx, cy) com semi-eixos (rx, ry)."""
    for dy in range(-ry, ry + 1):
        span = int(round(rx * (1.0 - abs(dy) / float(ry)))) if ry > 0 else rx
        for dx in range(-span, span + 1):
            pset(buf, cx + dx, cy + dy, c)


def iso_prism(buf, cx: int, cy_top: int, rx: int, ry: int, height: int,
              c_top: int, c_left: int, c_right: int, c_bevel: int, c_outline: int):
    """Desenha um prisma isométrico 2:1 com chanfro de luz e faces esquerda/direita."""
    # Faces laterais (de baixo para cima para manter sobreposição limpa)
    for dy in range(0, ry + 1):
        span = int(round(rx * (1.0 - dy / float(ry)))) if ry > 0 else rx
        for h in range(1, height + 1):
            yy = cy_top + dy + h
            for dx in range(-span, span + 1):
                if dx < 0:
                    c = c_outline if (dx == -span or h == height) else c_left
                elif dx > 0:
                    c = c_outline if (dx == span or h == height) else c_right
                else:
                    c = c_bevel if h < height else c_outline
                pset(buf, cx + dx, yy, c)

    # Tampo isométrico
    for dy in range(-ry, ry + 1):
        span = int(round(rx * (1.0 - abs(dy) / float(ry)))) if ry > 0 else rx
        for dx in range(-span, span + 1):
            if dy == -ry or abs(dx) == span:
                c = c_outline if dy < 0 else c_bevel
            elif dy == ry - 1 or (dy >= 0 and abs(dx) >= span - 1):
                c = c_bevel
            else:
                c = c_top
            pset(buf, cx + dx, cy_top + dy, c)


def draw_line_idx(buf, x0: int, y0: int, x1: int, y1: int, c: int):
    dx = abs(x1 - x0)
    dy = -abs(y1 - y0)
    sx = 1 if x0 < x1 else -1
    sy = 1 if y0 < y1 else -1
    err = dx + dy
    while True:
        pset(buf, x0, y0, c)
        if x0 == x1 and y0 == y1:
            break
        e2 = 2 * err
        if e2 >= dy:
            err += dy
            x0 += sx
        if e2 <= dx:
            err += dx
            y0 += sy


def draw_pillar(buf, cx: int, cy: int):
    """Pilar escalonado com orbe brilhante (PAL_PULSE 1: índices 56..59)."""
    # Base do pilar
    iso_prism(buf, cx, cy, 10, 5, 4, 34, 36, 38, 33, 39)
    # Corpo do pilar
    iso_prism(buf, cx, cy - 10, 7, 4, 9, 34, 36, 38, 33, 39)
    # Aro de pedra que segura o orbe
    iso_prism(buf, cx, cy - 13, 5, 3, 2, 35, 37, 39, 33, 39)
    # Faixas horizontais sutis de alvenaria
    for dx in range(-5, 0):
        pset(buf, cx + dx, cy - 5 + (dx + 6) // 2, 39)
    for dx in range(1, 6):
        pset(buf, cx + dx, cy - 5 + (6 - dx) // 2, 39)
    # Orbe esférico brilhante (indices 56..59 animados por PAL_PULSE)
    ox, oy = cx, cy - 17
    r = 4
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            d2 = dx * dx + dy * dy
            if d2 <= r * r + 1:
                if dx <= -1 and dy <= -1:
                    c = 59
                elif d2 <= 4:
                    c = 58
                elif dx + dy <= 2:
                    c = 57
                else:
                    c = 56
                pset(buf, ox + dx, oy + dy, c)
    pset(buf, ox - 2, oy - 2, 59)


def build_foreground_layer() -> List[List[int]]:
    """Camada 2 (120x120): platô gramado do penhasco, santuário isométrico, pilares e canais de energia."""
    fg = make_canvas(W, H, 0)

    # 1. Gramado e parede do penhasco com transparência (0) acima da borda
    for x in range(W):
        ey = cliff_edge_y(x)
        # Borda de parede do penhasco onde desce em direção à esquerda/direita
        wall_h = 4 if (x < 34 or (52 < x < 62) or x > 106) else 2
        for y in range(ey, H):
            dy = y - ey
            n = h2d(x, y)
            if dy < 2:
                c = 25 if n % 3 == 0 else 24
            elif dy < wall_h + 2 and (x < 28 or (53 < x < 60) or x > 108):
                c = 28 if dy < wall_h else 29
            else:
                # Grama orgânica com manchas mais claras/escuras e textura de tufos
                wave = math.sin(x * 0.14 + y * 0.09) + 0.5 * math.cos(x * 0.25 - y * 0.18)
                if wave > 0.55:
                    c = 21 if n % 5 != 0 else 22
                elif wave > -0.25:
                    c = 22 if n % 4 != 0 else 23
                else:
                    c = 23 if n % 6 != 0 else 24
                if n % 31 == 0 and dy > 4:
                    c = 24  # tufinho sombreado
            fg[y][x] = c

    # 2. Trecho de terra e pedrinhas no canto inferior esquerdo (como caminho até o santuário)
    for y in range(86, H):
        for x in range(0, 48):
            dist = ((x - 8) / 36.0) ** 2 + ((y - 114) / 24.0) ** 2
            n = h2d(x, y)
            if dist < 0.72 + (n % 17) * 0.015:
                c = 26 if (dist < 0.45 and n % 3 != 0) else 27
                if n % 23 == 0:
                    c = 29
                fg[y][x] = c

    # Pedrinhas arredondadas e florzinhas silvestres na grama
    pebbles = [(14, 96, 2), (22, 102, 2), (18, 108, 2), (29, 109, 1), (8, 104, 2), (34, 98, 1)]
    for px, py, pr in pebbles:
        for dy in range(-pr, pr + 1):
            for dx in range(-pr, pr + 1):
                if dx * dx + dy * dy <= pr * pr:
                    pset(fg, px + dx, py + dy, 35 if dy < 0 else 29)
    flowers = [(11, 79), (26, 73), (9, 86), (105, 68), (112, 92), (96, 111), (56, 114)]
    for fx, fy in flowers:
        pset(fg, fx, fy, 32)
        pset(fg, fx - 1, fy, 31)
        pset(fg, fx + 1, fy, 31)
        pset(fg, fx, fy - 1, 31)
        pset(fg, fx, fy + 1, 31)

    # 3. Pilares traseiros com orbes pulsantes
    draw_pillar(fg, 44, 53)
    draw_pillar(fg, 96, 51)

    # 4. Santuário isométrico central
    sx, sy = 70, 81

    # Base externa do pátio em losango 2:1
    iso_prism(fg, sx, sy, 36, 18, 5, 34, 36, 38, 33, 39)

    # Bacias quadradas (losangos rebaixados à esquerda e à frente)
    iso_fill_diamond(fg, sx - 16, sy + 2, 10, 5, 41)
    iso_fill_diamond(fg, sx + 14, sy + 8, 10, 5, 41)
    # Borda clara interna das bacias
    for k in range(-9, 10):
        pset(fg, sx - 16 + k, sy + 2 + abs(k) // 2, 33)
        pset(fg, sx + 14 + k, sy + 8 + abs(k) // 2, 33)

    # Terminais em losango avançando para a frente-esquerda e frente-baixo
    iso_prism(fg, sx - 32, sy + 1, 6, 3, 4, 34, 36, 38, 33, 39)
    iso_prism(fg, sx - 1, sy + 18, 6, 3, 4, 34, 36, 38, 33, 39)

    # Degraus / bloco intermediário do altar
    iso_prism(fg, sx, sy - 6, 20, 10, 8, 35, 36, 38, 33, 39)
    # Contrafuertes laterais escalonados
    iso_prism(fg, sx - 14, sy + 1, 7, 4, 6, 34, 36, 38, 33, 39)
    iso_prism(fg, sx + 14, sy - 1, 7, 4, 6, 34, 36, 38, 33, 39)

    # Pedestal superior central onde a personagem fica
    px, py = sx, sy - 14
    iso_prism(fg, px, py, 14, 7, 9, 34, 36, 38, 33, 39)

    # Detalhes de desgaste e musgo na cantaria
    moss_pts = [(sx - 18, sy + 10), (sx - 8, sy + 14), (sx + 22, sy + 3), (sx - 10, sy - 2), (sx + 6, sy - 6)]
    for mx, my in moss_pts:
        pset(fg, mx, my, 40)
        pset(fg, mx + 1, my, 40)

    # 5. Circuitos de energia ciano (PAL_CYCLE: índices 50..55 conforme distância do centro!)
    def paint_conduit(pts: List[Tuple[int, int]], phase0: int = 0):
        for i in range(len(pts) - 1):
            x0, y0 = pts[i]
            x1, y1 = pts[i + 1]
            steps = max(abs(x1 - x0), abs(y1 - y0), 1)
            for s in range(steps + 1):
                xx = int(round(x0 + (x1 - x0) * s / steps))
                yy = int(round(y0 + (y1 - y0) * s / steps))
                idx = 50 + ((phase0 + i * 2 + s // 2) % 6)
                pset(fg, xx, yy, idx)

    # Canal central descendo pela frente do pedestal e indo até o terminal frontal
    paint_conduit([(px, py + 5), (px, py + 16), (px, sy + 12), (sx - 1, sy + 18)], 0)
    # Canal descendo à esquerda e indo ao terminal esquerdo
    paint_conduit([(px - 10, py + 1), (px - 14, py + 4), (px - 14, sy + 1), (sx - 32, sy + 1)], 1)
    # Canal contornando a bacia frontal direita
    paint_conduit([(px + 10, py + 1), (px + 14, py + 4), (sx + 24, sy + 8), (sx + 14, sy + 13), (sx + 4, sy + 8)], 2)
    # Pontos terminais brilhando
    pset(fg, sx - 32, sy + 1, 54)
    pset(fg, sx - 1, sy + 18, 54)

    return fg


def build_hero_frames() -> List[List[List[int]]]:
    """
    Sprite da personagem + save-point pad pulsante + cortina de luz (28x32, 10 quadros).
    Posicionado sobre o pedestal central.
    """
    sw, sh = 28, 32
    frames = []
    for f in range(10):
        fr = make_canvas(sw, sh, 0)
        ang = 2 * math.pi * f / 10.0

        # 1. Pad circular pulsante sob os pés (centro local x=11, y=27)
        cx, cy = 11, 27
        for dy in range(-3, 4):
            for dx in range(-6, 7):
                d = (dx / 6.0) ** 2 + (dy / 3.0) ** 2
                if d <= 1.0:
                    c = 63 if d < 0.38 else (62 if d < 0.7 else 61)
                    pset(fr, cx + dx, cy + dy, c)

        # 2. Cortina vertical de luz ao redor das pernas + partículas subindo
        for dx in (-5, -4, -2, 0, 2, 4, 5):
            h_curtain = 6 + ((f + abs(dx)) % 3)
            for h in range(1, h_curtain):
                if (h + f + dx) % 2 == 0:
                    c = 61 if h < 3 else 60
                    pset(fr, cx + dx, cy - h, c)
        # Motes subindo ao redor do save-point
        motes = [
            (cx - 5, cy - 3 - (f * 2) % 12),
            (cx + 5, cy - 5 - ((f + 4) * 2) % 13),
            (cx - 2, cy - 8 - ((f + 7) * 2) % 14),
        ]
        for mx, my in motes:
            pset(fr, mx, my, 63)

        # 3. Corpo e animação ao vento (cabelo e capa ondulam para a direita-cima)
        bob = 1 if f in (3, 4, 5, 6) else 0
        hx, hy = 11, 10 + bob  # centro da cabeça

        # Botas e pernas
        pset(fr, cx - 2, cy - 1, 49)
        pset(fr, cx - 2, cy - 2, 49)
        pset(fr, cx - 2, cy - 3, 46)
        pset(fr, cx + 1, cy - 1, 49)
        pset(fr, cx + 1, cy - 2, 49)
        pset(fr, cx + 1, cy - 3, 46)

        # Túnica e capa azul esvoaçando para a direita
        for dy in range(0, 10):
            w_l = 2 if dy < 4 else 3
            wind = int(round(math.sin(ang - dy * 0.45) * 1.4))
            w_r = 2 + (dy // 2) + max(0, wind)
            for dx in range(-w_l, w_r + 1):
                if dy == 4 and abs(dx) <= 2:
                    c = 45  # cinto dourado
                elif dx > 1:
                    c = 48 if (dx + dy + f) % 3 != 0 else 47
                elif dx < -1:
                    c = 49
                else:
                    c = 47
                pset(fr, hx + dx, hy + 5 + dy, c)
        # Friso dourado na barra da túnica
        pset(fr, hx - 2, hy + 14, 45)
        pset(fr, hx, hy + 14, 45)
        pset(fr, hx + 2, hy + 14, 45)

        # Braços e detalhe nos ombros
        pset(fr, hx - 3, hy + 6, 45)
        pset(fr, hx + 3, hy + 6, 45)
        pset(fr, hx - 3, hy + 7, 46)
        pset(fr, hx + 3, hy + 7, 46)

        # Rosto, olhos e cabelo frontal emoldurando
        for dy in range(0, 4):
            for dx in range(-2, 2):
                pset(fr, hx + dx, hy + 1 + dy, 46)
        pset(fr, hx - 1, hy + 2, 49)  # olhinho esquerdo
        pset(fr, hx + 1, hy + 2, 49)  # olhinho direito
        # Cabelo base + tiara dourada
        for dx in range(-2, 3):
            pset(fr, hx + dx, hy - 1, 44)
            pset(fr, hx + dx, hy, 45)  # tiara
        pset(fr, hx - 3, hy + 1, 43)
        pset(fr, hx - 3, hy + 2, 42)
        pset(fr, hx + 2, hy + 1, 43)
        pset(fr, hx + 2, hy + 2, 42)

        # Longo cabelo ruivo ondulando em duas mechas ao vento para a direita/cima
        for s in range(1, 13):
            wave_y = int(round(math.sin(ang - s * 0.55) * 1.4 - s * 0.12))
            yy = hy + wave_y
            thick = 3 if s < 5 else (2 if s < 9 else 1)
            for t in range(thick):
                c = 44 if t == 0 else (43 if t == 1 else 42)
                pset(fr, hx + 2 + s, yy + t, c)
            if 3 <= s <= 9:
                pset(fr, hx + 2 + s, yy + thick, 42)

        frames.append(fr)
    return frames


def build_sparkle_frames(phase_shift: int = 0) -> List[List[List[int]]]:
    """Faíscas subindo acima dos orbes dos pilares (10x14, 10 quadros)."""
    sw, sh = 10, 14
    frames = []
    for f in range(10):
        fr = make_canvas(sw, sh, 0)
        ff = (f + phase_shift) % 10
        y1 = 11 - (ff * 12 // 10)
        y2 = 12 - (((ff + 5) % 10) * 12 // 10)
        pset(fr, 3, y1, 63 if y1 > 3 else 59)
        pset(fr, 7, y2, 62 if y2 > 3 else 58)
        if ff % 2 == 0:
            pset(fr, 5, 10 - (ff % 6), 59)
        frames.append(fr)
    return frames


# =============================================================================
# Codificador / Decodificador binário PXS1 (.pxs)
# =============================================================================

def rle_encode_row(row: List[int]) -> bytes:
    """PackBits simples: b<128 -> b+1 literais; b>=128 -> repete próximo byte (b-128)+2 vezes."""
    out = bytearray()
    n = len(row)
    i = 0
    while i < n:
        # Conta repetição
        run = 1
        while i + run < n and run < 129 and row[i + run] == row[i]:
            run += 1
        if run >= 3:
            out.append(128 + (run - 2))
            out.append(row[i] & 0xFF)
            i += run
        else:
            lit_start = i
            lit_len = 0
            while i < n and lit_len < 128:
                r2 = 1
                while i + r2 < n and r2 < 3 and row[i + r2] == row[i]:
                    r2 += 1
                if r2 >= 3:
                    break
                i += 1
                lit_len += 1
            out.append(lit_len - 1)
            out.extend(row[lit_start:lit_start + lit_len])
    return bytes(out)


def rle_decode_row(data: bytes, offset: int, width: int) -> List[int]:
    out = [0] * width
    p = offset
    x = 0
    while x < width and p < len(data):
        ctrl = data[p]
        p += 1
        if ctrl < 128:
            cnt = ctrl + 1
            for _ in range(cnt):
                if x < width and p < len(data):
                    out[x] = data[p]
                    x += 1
                    p += 1
        else:
            cnt = (ctrl - 128) + 2
            val = data[p] if p < len(data) else 0
            p += 1
            for _ in range(cnt):
                if x < width:
                    out[x] = val
                    x += 1
    return out


def encode_grid_rle(grid: List[List[int]]) -> Tuple[bytes, bytes]:
    """Retorna (row_offsets_u16, rle_blob) para streaming por linha."""
    blob = bytearray()
    offs = bytearray()
    for row in grid:
        offs += struct.pack("<H", len(blob))
        blob += rle_encode_row(row)
    return bytes(offs), bytes(blob)


def encode_sprite_rle(frames: List[List[List[int]]]) -> bytes:
    """Codifica sprite multi-quadro com recorte automático por quadro + RLE."""
    nf = len(frames)
    sh = len(frames[0])
    sw = len(frames[0][0])
    out = bytearray(struct.pack("<BBB", sw, sh, nf))
    frame_blobs = []
    for fr in frames:
        # Bounding box dos pixels não-transparentes
        x0, y0, x1, y1 = sw, sh, -1, -1
        for y in range(sh):
            for x in range(sw):
                if fr[y][x] != 0:
                    if x < x0: x0 = x
                    if x > x1: x1 = x
                    if y < y0: y0 = y
                    if y > y1: y1 = y
        if x1 < 0:
            frame_blobs.append(struct.pack("<BBBB", 0, 0, 0, 0))
        else:
            cw, ch = x1 - x0 + 1, y1 - y0 + 1
            fb = bytearray(struct.pack("<BBBB", x0, y0, cw, ch))
            for y in range(y0, y1 + 1):
                fb += rle_encode_row(fr[y][x0:x1 + 1])
            frame_blobs.append(bytes(fb))
    # Tabela de offsets relativos ao início do sprite
    hdr_end = 3 + nf * 2
    cur = hdr_end
    for fb in frame_blobs:
        out += struct.pack("<H", cur)
        cur += len(fb)
    for fb in frame_blobs:
        out += fb
    return bytes(out)


def write_pxs(path: Path):
    (day_rgb, day_565), (night_rgb, night_565) = build_palettes()
    valley = build_valley_layer()
    clouds = build_clouds_layer()
    fg = build_foreground_layer()
    hero_frames = build_hero_frames()
    spark_l = build_sparkle_frames(0)
    spark_r = build_sparkle_frames(5)

    # Codifica blocos binários
    pal_count = 2
    pal_colors = 64
    pal_bytes = bytearray()
    for arr in (day_565, night_565):
        for v in arr:
            pal_bytes += struct.pack("<H", v)

    # 3 canais de animação de paleta:
    # (op: 1=CYCLE, 2=PULSE), start, count, period_ms, param
    pal_ops = [
        (1, 50, 6, 480, 1),    # circuitos ciano girando continuamente
        (2, 56, 4, 1600, 1),   # orbes dos pilares pulsando
        (2, 60, 4, 1200, 2),   # pad e cortina de luz do save-point pulsando
    ]
    pal_ops_bytes = bytearray()
    for op, st, cnt, per, param in pal_ops:
        pal_ops_bytes += struct.pack("<BBBHB", op, st, cnt, per, param)

    v_offs, v_blob = encode_grid_rle(valley)
    f_offs, f_blob = encode_grid_rle(fg)
    c_raw = bytes(px for row in clouds for px in row)  # tile 120x60 (ou RLE por linha)
    c_offs, c_blob = encode_grid_rle(clouds)

    spr_hero = encode_sprite_rle(hero_frames)
    spr_sl = encode_sprite_rle(spark_l)
    spr_sr = encode_sprite_rle(spark_r)

    # Empacota payload de dados das camadas em bloco contíguo
    # Tipos: 0=STATIC_STREAM, 1=SCROLL_PARALLAX, 2=SPRITE
    layers_meta = [
        # (type, x, y, w, h, vx_q8, vy_q8, fps, data_bytes)
        (0, 0, 0, W, H, 0, 0, 0, v_offs + v_blob),
        (1, 0, 12, 180, 60, 30 * 256, -10 * 256, 0, c_offs + c_blob),  # +30 px/s, -10 px/s -> 3:1 exato
        (0, 0, 0, W, H, 0, 0, 0, f_offs + f_blob),
        (2, 59, 41, 28, 32, 0, 0, 10, spr_hero),
        (2, 39, 24, 10, 14, 0, 0, 10, spr_sl),
        (2, 91, 22, 10, 14, 0, 0, 10, spr_sr),
    ]

    # Header PXS1 (80 bytes):
    # 4s magic | H ver | H flags | H w | H h | B scale | B fps | B palCount | B palColors |
    # B nPalOps | B nLayers | 24s id | 32s name
    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)  # 74 bytes
    layer_desc_fmt = "<BhhHHhhBII"       # 19 bytes: type, x, y, w, h, vx, vy, fps, data_off, data_len
    layer_desc_size = struct.calcsize(layer_desc_fmt)

    data_start = hdr_size + len(pal_bytes) + len(pal_ops_bytes) + len(layers_meta) * layer_desc_size
    layer_descs = bytearray()
    data_blob = bytearray()
    layer_sizes = []
    for ltype, lx, ly, lw, lh, vx, vy, lfps, ldata in layers_meta:
        off = data_start + len(data_blob)
        layer_descs += struct.pack(layer_desc_fmt, ltype, lx, ly, lw, lh, vx, vy, lfps, off, len(ldata))
        data_blob += ldata
        layer_sizes.append(len(ldata))

    header = struct.pack(
        hdr_fmt,
        b"PXS1", 1, 0, W, H, SCALE, FPS, pal_count, pal_colors,
        len(pal_ops), len(layers_meta),
        b"santuario-penhasco", b"Santuario do Penhasco",
    )

    pxs_bytes = header + pal_bytes + pal_ops_bytes + layer_descs + data_blob
    path.write_bytes(pxs_bytes)

    report = {
        "total_bytes": len(pxs_bytes),
        "header_bytes": hdr_size,
        "palettes_bytes": len(pal_bytes) + len(pal_ops_bytes),
        "valley_bytes": layer_sizes[0],
        "clouds_bytes": layer_sizes[1],
        "fg_bytes": layer_sizes[2],
        "hero_bytes": layer_sizes[3],
        "sparks_bytes": layer_sizes[4] + layer_sizes[5],
        "clouds_raw_bytes": len(c_raw),
    }
    return report


def decode_pxs_and_render(pxs_path: Path, pal_idx: int, frame_idx: int, layer_mask: int = 0x3F,
                          enable_pal_anim: bool = True) -> Image.Image:
    """
    Decodificador PPU por scanline fiel ao formato PXS1:
    lê diretamente o arquivo .pxs, anima a paleta, compõe linha a linha em índice 0..63
    e expande 2x para 240x240 RGB888 (quantizado via RGB565 real).
    """
    raw = pxs_path.read_bytes()
    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    magic, ver, flags, w, h, scale, fps, pal_count, pal_colors, n_ops, n_layers, pid, pname = struct.unpack(
        hdr_fmt, raw[:hdr_size]
    )
    assert magic == b"PXS1"

    pos = hdr_size
    pal_size = pal_colors * 2
    pal_565 = list(struct.unpack(f"<{pal_colors}H", raw[pos + pal_idx * pal_size:pos + (pal_idx + 1) * pal_size]))
    pos += pal_count * pal_size

    ops = []
    for _ in range(n_ops):
        ops.append(struct.unpack("<BBBHB", raw[pos:pos + 6]))
        pos += 6

    layer_desc_fmt = "<BhhHHhhBII"
    ld_size = struct.calcsize(layer_desc_fmt)
    layers = []
    for _ in range(n_layers):
        layers.append(struct.unpack(layer_desc_fmt, raw[pos:pos + ld_size]))
        pos += ld_size

    # Aplica animações de paleta para o instante t_ms
    t_ms = frame_idx * FRAME_MS
    active_565 = list(pal_565)
    if enable_pal_anim:
        for op, st, cnt, per, param in ops:
            if op == 1:  # PAL_CYCLE
                shift = (t_ms * cnt // per) % cnt
                orig = pal_565[st:st + cnt]
                for i in range(cnt):
                    active_565[st + i] = orig[(i - shift) % cnt]
            elif op == 2:  # PAL_PULSE
                phase = (t_ms % per) / float(per)
                wave = 0.5 - 0.5 * math.cos(2 * math.pi * phase)
                # Modula brilho suavemente entre a cor base e um passo mais luminoso
                for i in range(cnt):
                    c0 = pal_565[st + i]
                    c_hi = pal_565[st + min(cnt - 1, i + 1)]
                    r0, g0, b0 = (c0 >> 11) & 31, (c0 >> 5) & 63, c0 & 31
                    r1, g1, b1 = (c_hi >> 11) & 31, (c_hi >> 5) & 63, c_hi & 31
                    k = wave * (0.85 if param == 2 else 0.72)
                    rr = int(round(r0 + (r1 - r0) * k))
                    gg = int(round(g0 + (g1 - g0) * k))
                    bb = int(round(b0 + (b1 - b0) * k))
                    active_565[st + i] = (rr << 11) | (gg << 5) | bb

    # Converte LUT RGB565 -> RGB888 para o framebuffer final
    lut_rgb = []
    for v in active_565:
        r5, g6, b5 = (v >> 11) & 31, (v >> 5) & 63, v & 31
        lut_rgb.append(((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)))

    # Pré-lê tabela de offsets das camadas stream/scroll e cabeçalhos de sprites
    decoded_static = {}
    decoded_scroll = {}
    decoded_sprites = {}
    for li, (ltype, lx, ly, lw, lh, vx, vy, lfps, doff, dlen) in enumerate(layers):
        if not (layer_mask & (1 << li)):
            continue
        blob = raw[doff:doff + dlen]
        if ltype == 0:  # STATIC_STREAM
            offs = struct.unpack(f"<{lh}H", blob[:lh * 2])
            rle_data = blob[lh * 2:]
            decoded_static[li] = (offs, rle_data, lw, lh, lx, ly)
        elif ltype == 1:  # SCROLL_PARALLAX
            offs = struct.unpack(f"<{lh}H", blob[:lh * 2])
            rle_data = blob[lh * 2:]
            rows = [rle_decode_row(rle_data, offs[r], lw) for r in range(lh)]
            decoded_scroll[li] = (rows, lw, lh, lx, ly)
        elif ltype == 2:  # SPRITE
            sw, sh, nf = struct.unpack("<BBB", blob[:3])
            foffs = struct.unpack(f"<{nf}H", blob[3:3 + nf * 2])
            fidx = frame_idx % nf
            fo = foffs[fidx]
            x0, y0, cw, ch = struct.unpack("<BBBB", blob[fo:fo + 4])
            # Decodifica só as linhas do recorte do quadro
            srows = []
            p = fo + 4
            for _ in range(ch):
                row_px = rle_decode_row(blob, p, cw)
                # Avança ponteiro até completar cw pixels
                x = 0
                while x < cw and p < len(blob):
                    ctrl = blob[p]; p += 1
                    if ctrl < 128:
                        cnt = ctrl + 1
                        p += cnt
                        x += cnt
                    else:
                        cnt = (ctrl - 128) + 2
                        p += 1
                        x += cnt
                srows.append(row_px)
            decoded_sprites[li] = (lx + x0, ly + y0, cw, ch, srows)

    # PPU Scanline: compõe linha a linha em `line_idx[120]`
    img = Image.new("RGB", (w * scale, h * scale))
    px_out = img.load()

    for y in range(h):
        line_idx = [1] * w  # fallback fundo
        for li, (ltype, lx, ly, lw, lh, vx, vy, lfps, doff, dlen) in enumerate(layers):
            if not (layer_mask & (1 << li)):
                continue
            if ltype == 0:
                offs, rle_data, slw, slh, slx, sly = decoded_static[li]
                if sly <= y < sly + slh:
                    row_px = rle_decode_row(rle_data, offs[y - sly], slw)
                    if li == 0 and slx == 0 and slw == w:
                        line_idx = row_px
                    else:
                        for x in range(slw):
                            c = row_px[x]
                            if c:
                                line_idx[slx + x] = c
            elif ltype == 1:
                rows, tw, th, slx, sly = decoded_scroll[li]
                # Deslocamento diagonal 3:1 exato (+3, -1) por quadro
                ox = (3 * frame_idx) % tw
                oy = (-1 * frame_idx) % th
                if sly <= y < sly + th:
                    ty = (y - sly - oy) % th
                    srow = rows[ty]
                    for x in range(w):
                        c = srow[(x - ox) % tw]
                        if c:
                            line_idx[x] = c
            elif ltype == 2:
                sx0, sy0, cw, ch, srows = decoded_sprites[li]
                if sy0 <= y < sy0 + ch:
                    srow = srows[y - sy0]
                    for x in range(cw):
                        c = srow[x]
                        if c and 0 <= sx0 + x < w:
                            line_idx[sx0 + x] = c

        # Traduz via LUT e escreve escala inteira 2x
        row_rgb = [lut_rgb[c] for c in line_idx]
        for sy in range(scale):
            yy = y * scale + sy
            for x in range(w):
                rgb = row_rgb[x]
                xx0 = x * scale
                for sx in range(scale):
                    px_out[xx0 + sx, yy] = rgb

    return img


def make_gif(frames: List[Image.Image], out_path: Path):
    """Salva GIF animado mantendo pixel art nítida sem dithering artificial."""
    q_frames = [f.quantize(colors=64, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE) for f in frames]
    q_frames[0].save(
        out_path,
        save_all=True,
        append_images=q_frames[1:],
        duration=FRAME_MS,
        loop=0,
        optimize=False,
        disposal=2,
    )


def overlay_clock_hud(img: Image.Image) -> Image.Image:
    """Simula a camada HUD de hora/clima do SmallTV Pomodoro sobre a cena 240x240."""
    out = img.copy()
    d = ImageDraw.Draw(out)
    # Tenta fonte geométrica limpa do sistema ou fallback padrão
    font_big = None
    font_small = None
    for candidate in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(candidate):
            font_big = ImageFont.truetype(candidate, 38)
            font_small = ImageFont.truetype(candidate, 13)
            break
    if font_big is None:
        font_big = ImageFont.load_default()
        font_small = ImageFont.load_default()

    # Posição no canto superior esquerdo (área segura >= 12 px, sobre o vale claro sem cobrir a personagem)
    tx, ty = 14, 10
    time_str = "14:25"
    sub_str = "TER 02 DEZ  |  23°"
    # Sombra suave/contorno para contraste >= 4.5:1 sobre o vale
    for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1), (0, 2), (1, 2)):
        d.text((tx + ox, ty + oy), time_str, font=font_big, fill=(14, 24, 38))
        d.text((tx + ox, ty + 41 + oy), sub_str, font=font_small, fill=(14, 24, 38))
    d.text((tx, ty), time_str, font=font_big, fill=(252, 254, 255))
    d.text((tx, ty + 41), sub_str, font=font_small, fill=(224, 246, 255))
    return out


def build_layers_sheet(pxs_path: Path, report: dict, out_path: Path):
    """Gera prancha comparativa mostrando as camadas separadas + Dia + Noite."""
    l0 = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b000001)
    l1 = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b000010)
    l2_raw = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b000100)
    day_full = decode_pxs_and_render(pxs_path, 0, 18, layer_mask=0b111111)
    night_full = decode_pxs_and_render(pxs_path, 1, 18, layer_mask=0b111111)

    pad = 24
    tile = 240
    cols, rows = 3, 2
    cw = pad + cols * (tile + pad)
    ch = 74 + rows * (tile + 48) + pad
    sheet = Image.new("RGB", (cw, ch), (14, 17, 24))
    d = ImageDraw.Draw(sheet)

    font_title = ImageFont.load_default()
    font_sub = ImageFont.load_default()
    for cand in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(cand):
            font_title = ImageFont.truetype(cand, 20)
            font_sub = ImageFont.truetype(cand, 12)
            break

    d.text((pad, 14), "pxscene (PXS1) — Decomposição da cena 'Santuário do Penhasco'", font=font_title, fill=(240, 246, 255))
    d.text(
        (pad, 42),
        f"Arquivo único: {report['total_bytes']} B ({report['total_bytes']/1024:.1f} KB)  |  120×120 @ 2× → 240×240  |  64 cores RGB565  |  Dia + Noite",
        font=font_sub,
        fill=(146, 210, 224),
    )

    cards = [
        (l0, "L0: Vale Distante (STATIC_STREAM)", f"{report['valley_bytes']} B RLE (streaming LittleFS)"),
        (l1, "L1: Nuvens (SCROLL_PARALLAX 3:1)", f"{report['clouds_bytes']} B RLE (tile 180×60, 0 quadros extras)"),
        (l2_raw, "L2: Penhasco + Santuário", f"{report['fg_bytes']} B RLE + PAL_CYCLE nos circuitos"),
        (day_full, "Composição Final — Dia", f"Sprites ({report['hero_bytes'] + report['sparks_bytes']} B) + PAL_PULSE"),
        (night_full, "Composição Final — Noite", "Mesmos pixels, só troca a paleta (+128 B)"),
        (overlay_clock_hud(day_full), "Com HUD Relógio SmallTV", "14:25 + data + clima em overlay"),
    ]

    for idx, (im, title, sub) in enumerate(cards):
        col = idx % cols
        row = idx // cols
        x0 = pad + col * (tile + pad)
        y0 = 74 + row * (tile + 48)
        sheet.paste(im, (x0, y0))
        d.rectangle((x0 - 1, y0 - 1, x0 + tile, y0 + tile), outline=(48, 58, 76))
        d.text((x0, y0 + tile + 7), title, font=font_sub, fill=(235, 240, 250))
        d.text((x0, y0 + tile + 24), sub, font=font_sub, fill=(138, 160, 186))

    sheet.save(out_path)


def write_preview_html(pxs_path: Path, report: dict, out_path: Path):
    """Visualizador interativo standalone com decodificador real de PXS1 em JavaScript."""
    b64 = base64.b64encode(pxs_path.read_bytes()).decode("ascii")
    html = f"""<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8">
<title>pxscene (PXS1) — Preview Interativo</title>
<style>
  :root {{ color-scheme: dark; }}
  body {{ margin:0; font-family: system-ui, -apple-system, sans-serif; background:#0d1117; color:#e6edf3; display:flex; min-height:100vh; align-items:center; justify-content:center; padding:24px; box-sizing:border-box; }}
  .wrap {{ display:flex; gap:24px; flex-wrap:wrap; max-width:920px; align-items:flex-start; }}
  .bezel {{ background:#161b22; border:2px solid #30363d; border-radius:20px; padding:18px; box-shadow:0 20px 50px rgba(0,0,0,.55); }}
  canvas {{ display:block; image-rendering: pixelated; border-radius:6px; background:#000; }}
  .panel {{ flex:1; min-width:290px; background:#161b22; border:1px solid #30363d; border-radius:14px; padding:18px; }}
  h1 {{ font-size:18px; margin:0 0 6px; }}
  .meta {{ font-size:13px; color:#8b949e; margin-bottom:14px; }}
  .group {{ margin:12px 0; padding-top:12px; border-top:1px solid #262c36; }}
  .row {{ display:flex; gap:8px; flex-wrap:wrap; align-items:center; margin:6px 0; }}
  button, label {{ font-size:13px; }}
  button {{ background:#21262d; color:#e6edf3; border:1px solid #30363d; border-radius:8px; padding:6px 12px; cursor:pointer; }}
  button.on {{ background:#1f6feb; border-color:#388bfd; color:#fff; }}
  .stats {{ font-family: ui-monospace, monospace; font-size:12px; background:#0d1117; padding:10px; border-radius:8px; border:1px solid #262c36; line-height:1.55; }}
</style>
</head>
<body>
<div class="wrap">
  <div class="bezel">
    <canvas id="tv" width="240" height="240" style="width:480px;height:480px;"></canvas>
  </div>
  <div class="panel">
    <h1>Santuário do Penhasco (<code>PXS1</code>)</h1>
    <div class="meta">Decodificado ao vivo no navegador a partir do arquivo binário <code>santuario.pxs</code> embutido ({report['total_bytes']} bytes / {report['total_bytes']/1024:.1f} KB).</div>
    <div class="group">
      <div class="row">
        <button id="btnDay" class="on" onclick="setPal(0)">Dia</button>
        <button id="btnNight" onclick="setPal(1)">Noite</button>
        <button id="btnHud" class="on" onclick="toggleHud()">HUD Relógio</button>
        <button id="btnZoom" class="on" onclick="toggleZoom()">Zoom 2x (480px)</button>
      </div>
      <div class="row">
        <label><input type="checkbox" id="chkPalAnim" checked> Palette Cycling &amp; Pulse</label>
      </div>
    </div>
    <div class="group">
      <div style="font-size:12px;color:#8b949e;margin-bottom:6px;">Camadas ativas (compositor scanline):</div>
      <div class="row"><label><input type="checkbox" class="lay" data-i="0" checked> L0 Vale distante ({report['valley_bytes']} B)</label></div>
      <div class="row"><label><input type="checkbox" class="lay" data-i="1" checked> L1 Nuvens parallax ({report['clouds_bytes']} B)</label></div>
      <div class="row"><label><input type="checkbox" class="lay" data-i="2" checked> L2 Penhasco + Santuário ({report['fg_bytes']} B)</label></div>
      <div class="row"><label><input type="checkbox" class="lay" data-i="3" checked> L3 Personagem + Aura ({report['hero_bytes']} B)</label></div>
      <div class="row"><label><input type="checkbox" class="lay" data-i="4" checked> L4+L5 Faíscas dos orbes ({report['sparks_bytes']} B)</label></div>
    </div>
    <div class="group stats">
      Resolução lógica: 120×120 (escala 2× → 240×240)<br>
      Paletas: 64 cores RGB565 (Dia + Noite)<br>
      Arquivo total .pxs: {report['total_bytes']} B ({report['total_bytes']/1024:.2f} KB)<br>
      RAM estimada ESP8266: ~4,2 KB dinâmicos / ~32 B fixos<br>
      SPI 40 MHz + scanline: ~28 ms/quadro (~15–20 FPS)
    </div>
  </div>
</div>
<script>
const B64 = "{b64}";
const bin = Uint8Array.from(atob(B64), c => c.charCodeAt(0));
const dv = new DataView(bin.buffer);

function u8(o) {{ return bin[o]; }}
function u16(o) {{ return dv.getUint16(o, true); }}
function i16(o) {{ return dv.getInt16(o, true); }}
function u32(o) {{ return dv.getUint32(o, true); }}

const W = u16(8), H = u16(10), SCALE = u8(12), FPS = u8(13), PAL_CNT = u8(14), PAL_COLS = u8(15), N_OPS = u8(16), N_LAY = u8(17);
let p = 74;
const palettes = [];
for (let k = 0; k < PAL_CNT; k++) {{
  const arr = new Uint16Array(PAL_COLS);
  for (let i = 0; i < PAL_COLS; i++) arr[i] = u16(p + i * 2);
  palettes.push(arr);
  p += PAL_COLS * 2;
}}
const palOps = [];
for (let i = 0; i < N_OPS; i++) {{
  palOps.push({{ op: u8(p), st: u8(p+1), cnt: u8(p+2), per: u16(p+3), param: u8(p+5) }});
  p += 6;
}}
const layers = [];
for (let i = 0; i < N_LAY; i++) {{
  layers.push({{ type: u8(p), x: i16(p+1), y: i16(p+3), w: u16(p+5), h: u16(p+7), vx: i16(p+9), vy: i16(p+11), fps: u8(p+13), off: u32(p+14), len: u32(p+18) }});
  p += 22;
}}

function rleDecodeRow(start, width, out) {{
  let q = start, x = 0;
  while (x < width) {{
    const ctrl = bin[q++];
    if (ctrl < 128) {{
      const c = ctrl + 1;
      for (let k = 0; k < c && x < width; k++) out[x++] = bin[q++];
    }} else {{
      const c = (ctrl - 128) + 2;
      const v = bin[q++];
      for (let k = 0; k < c && x < width; k++) out[x++] = v;
    }}
  }}
  return q;
}}

// Pré-decodifica índice de linhas dos streams e sprites
const decoded = layers.map(L => {{
  if (L.type === 0 || L.type === 1) {{
    const offs = [];
    for (let y = 0; y < L.h; y++) offs.push(L.off + L.h * 2 + u16(L.off + y * 2));
    if (L.type === 1) {{
      const rows = offs.map(o => {{ const r = new Uint8Array(L.w); rleDecodeRow(o, L.w, r); return r; }});
      return {{ rows }};
    }}
    return {{ offs }};
  }} else {{
    const sw = u8(L.off), sh = u8(L.off+1), nf = u8(L.off+2);
    const frames = [];
    for (let f = 0; f < nf; f++) {{
      const fo = L.off + u16(L.off + 3 + f * 2);
      const x0 = u8(fo), y0 = u8(fo+1), cw = u8(fo+2), ch = u8(fo+3);
      let q = fo + 4;
      const rows = [];
      for (let r = 0; r < ch; r++) {{
        const row = new Uint8Array(cw);
        q = rleDecodeRow(q, cw, row);
        rows.push(row);
      }}
      frames.push({{ x0, y0, cw, ch, rows }});
    }}
    return {{ nf, frames }};
  }}
}});

const canvas = document.getElementById('tv');
const ctx = canvas.getContext('2d');
const imgData = ctx.createImageData(W * SCALE, H * SCALE);
const lineIdx = new Uint8Array(W);
const tmpRow = new Uint8Array(W);
const active565 = new Uint16Array(PAL_COLS);

let curPal = 0, showHud = true, zoom2x = true;
function setPal(i) {{
  curPal = i;
  document.getElementById('btnDay').classList.toggle('on', i === 0);
  document.getElementById('btnNight').classList.toggle('on', i === 1);
}}
function toggleHud() {{ showHud = !showHud; document.getElementById('btnHud').classList.toggle('on', showHud); }}
function toggleZoom() {{
  zoom2x = !zoom2x;
  canvas.style.width = zoom2x ? '480px' : '240px';
  canvas.style.height = zoom2x ? '480px' : '240px';
  document.getElementById('btnZoom').classList.toggle('on', zoom2x);
}}

function layerEnabled(i) {{
  if (i === 5) return document.querySelector('.lay[data-i="4"]').checked;
  return document.querySelector(`.lay[data-i="${{i}}"]`).checked;
}}

let startMs = performance.now();
function render() {{
  const now = performance.now() - startMs;
  const f60 = Math.floor(now / 100) % 60;
  const tMs = f60 * 100;
  const basePal = palettes[curPal];
  active565.set(basePal);

  if (document.getElementById('chkPalAnim').checked) {{
    for (const op of palOps) {{
      if (op.op === 1) {{
        const sh = Math.floor(tMs * op.cnt / op.per) % op.cnt;
        for (let i = 0; i < op.cnt; i++) active565[op.st + i] = basePal[op.st + ((i - sh + op.cnt) % op.cnt)];
      }} else if (op.op === 2) {{
        const ph = (tMs % op.per) / op.per;
        const wv = 0.5 - 0.5 * Math.cos(2 * Math.PI * ph);
        for (let i = 0; i < op.cnt; i++) {{
          const c0 = basePal[op.st + i], c1 = basePal[op.st + Math.min(op.cnt - 1, i + 1)];
          const r0 = (c0>>11)&31, g0 = (c0>>5)&63, b0 = c0&31;
          const r1 = (c1>>11)&31, g1 = (c1>>5)&63, b1 = c1&31;
          const k = wv * (op.param === 2 ? 0.85 : 0.72);
          active565[op.st + i] = (Math.round(r0+(r1-r0)*k)<<11)|(Math.round(g0+(g1-g0)*k)<<5)|Math.round(b0+(b1-b0)*k);
        }}
      }}
    }}
  }}

  const lut = new Uint32Array(PAL_COLS);
  for (let i = 0; i < PAL_COLS; i++) {{
    const v = active565[i];
    const r5=(v>>11)&31, g6=(v>>5)&63, b5=v&31;
    const r=(r5<<3)|(r5>>2), g=(g6<<2)|(g6>>4), b=(b5<<3)|(b5>>2);
    lut[i] = (255<<24)|(b<<16)|(g<<8)|r;
  }}

  const pix32 = new Uint32Array(imgData.data.buffer);
  for (let y = 0; y < H; y++) {{
    lineIdx.fill(1);
    for (let li = 0; li < N_LAY; li++) {{
      if (!layerEnabled(li)) continue;
      const L = layers[li], D = decoded[li];
      if (L.type === 0) {{
        if (y >= L.y && y < L.y + L.h) {{
          rleDecodeRow(D.offs[y - L.y], L.w, tmpRow);
          for (let x = 0; x < L.w; x++) if (tmpRow[x]) lineIdx[L.x + x] = tmpRow[x];
        }}
      }} else if (L.type === 1) {{
        if (y >= L.y && y < L.y + L.h) {{
          const ox = (3 * f60) % L.w;
          const oy = ((-f60 % L.h) + L.h) % L.h;
          const ty = (y - L.y - oy + L.h) % L.h;
          const srow = D.rows[ty];
          for (let x = 0; x < W; x++) {{
            const c = srow[(x - ox + L.w) % L.w];
            if (c) lineIdx[x] = c;
          }}
        }}
      }} else {{
        const fr = D.frames[f60 % D.nf];
        const sy0 = L.y + fr.y0;
        if (y >= sy0 && y < sy0 + fr.ch) {{
          const srow = fr.rows[y - sy0];
          const sx0 = L.x + fr.x0;
          for (let x = 0; x < fr.cw; x++) if (srow[x] && sx0 + x >= 0 && sx0 + x < W) lineIdx[sx0 + x] = srow[x];
        }}
      }}
    }}
    for (let sy = 0; sy < SCALE; sy++) {{
      const rowBase = (y * SCALE + sy) * W * SCALE;
      for (let x = 0; x < W; x++) {{
        const col = lut[lineIdx[x]];
        pix32[rowBase + x * 2] = col;
        pix32[rowBase + x * 2 + 1] = col;
      }}
    }}
  }}
  ctx.putImageData(imgData, 0, 0);

  if (showHud) {{
    const d = new Date();
    const hh = String(d.getHours()).padStart(2,'0'), mm = String(d.getMinutes()).padStart(2,'0');
    ctx.font = 'bold 38px system-ui, sans-serif';
    ctx.fillStyle = '#0e1826';
    for (const [ox,oy] of [[-1,0],[1,0],[0,-1],[0,1],[0,2],[1,2]]) ctx.fillText(`${{hh}}:${{mm}}`, 14+ox, 44+oy);
    ctx.fillStyle = '#fcfeff';
    ctx.fillText(`${{hh}}:${{mm}}`, 14, 44);
    ctx.font = 'bold 13px system-ui, sans-serif';
    ctx.fillStyle = '#0e1826';
    for (const [ox,oy] of [[-1,0],[1,0],[0,-1],[0,1]]) ctx.fillText('TER 02 DEZ  •  23°', 14+ox, 62+oy);
    ctx.fillStyle = '#e0f6ff';
    ctx.fillText('TER 02 DEZ  •  23°', 14, 62);
  }}
  requestAnimationFrame(render);
}}
requestAnimationFrame(render);
</script>
</body>
</html>
"""
    out_path.write_text(html, encoding="utf-8")


def main():
    pxs_path = OUT_DIR / "santuario.pxs"
    report = write_pxs(pxs_path)

    print("=== Relatorio binario PXS1 (santuario.pxs) ===")
    for k, v in report.items():
        print(f"  {k:18s}: {v:6d} B")

    day_frames = [decode_pxs_and_render(pxs_path, 0, f) for f in range(TOTAL_FRAMES)]
    night_frames = [decode_pxs_and_render(pxs_path, 1, f) for f in range(TOTAL_FRAMES)]

    make_gif(day_frames, OUT_DIR / "santuario-dia.gif")
    make_gif(night_frames, OUT_DIR / "santuario-noite.gif")
    overlay_clock_hud(day_frames[18]).save(OUT_DIR / "santuario-relogio.png")
    build_layers_sheet(pxs_path, report, OUT_DIR / "camadas.png")
    write_preview_html(pxs_path, report, OUT_DIR / "preview.html")
    print("Gerado com sucesso em:", OUT_DIR)


if __name__ == "__main__":
    main()
