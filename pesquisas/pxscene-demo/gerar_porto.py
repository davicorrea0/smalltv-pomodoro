#!/usr/bin/env python3
"""
Cena 2 do motor pxscene (PXS1 / .pxs): "Porto Estelar"
Canyon espacial sci-fi em 120x120 -> 240x240 (2x), 64 cores RGB565, paletas Dia + Noite.

Gera em pesquisas/pxscene-demo/:
  - porto-estelar.pxs
  - porto-dia.gif
  - porto-noite.gif
  - porto-relogio.png
  - porto-camadas.png
"""

from __future__ import annotations

import math
import os
import struct
from pathlib import Path
from typing import List, Tuple

from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent
W, H, SCALE, FPS = 120, 120, 2, 10
TOTAL_FRAMES = 60  # 60 quadros @ 100 ms = 6,0 s (loop exato)
FRAME_MS = 100


def rgb565_quantize(r: int, g: int, b: int) -> Tuple[int, int, int, int]:
    r5 = (r >> 3) & 0x1F
    g6 = (g >> 2) & 0x3F
    b5 = (b >> 3) & 0x1F
    val = (r5 << 11) | (g6 << 5) | b5
    rq = (r5 << 3) | (r5 >> 2)
    gq = (g6 << 2) | (g6 >> 4)
    bq = (b5 << 3) | (b5 >> 2)
    return rq, gq, bq, val


def build_palettes():
    day_raw = {
        0: (0, 0, 0),
        # 1..14: Ceu por-do-sol no canion, planeta anelado e mesas distantes
        1: (76, 86, 134),     # ceu alto (azul crepusculo)
        2: (118, 108, 152),   # ceu medio-alto
        3: (176, 126, 142),   # ceu medio rosado
        4: (224, 156, 122),   # horizonte pessego
        5: (248, 198, 138),   # brilho dourado do horizonte
        6: (196, 170, 188),   # planeta iluminado
        7: (146, 122, 150),   # planeta medio
        8: (96, 82, 116),     # planeta sombra
        9: (238, 212, 186),   # anel do planeta (luz)
        10: (158, 114, 112),  # mesa distante 1
        11: (126, 86, 92),    # mesa distante 2
        12: (94, 62, 76),     # penumbra de mesa / torres distantes
        13: (64, 44, 62),     # abismo fundo do canion
        14: (80, 90, 136),    # estrelas (invisiveis de dia, acendem de noite!)
        # 15..20: Nuvens e naves distantes em parallax
        15: (252, 224, 196),  # nuvem topo iluminado
        16: (234, 188, 174),  # nuvem meio
        17: (192, 148, 156),  # nuvem sombra
        18: (152, 118, 138),  # neblina fina
        19: (68, 56, 82),     # silhueta nave distante
        20: (252, 176, 92),   # rastro motor distante
        # 21..32: Rochas do canion em primeiro plano + vigas + caixas
        21: (208, 118, 84),   # arenito iluminado
        22: (174, 88, 66),    # arenito medio
        23: (136, 64, 56),    # arenito sombreado
        24: (96, 44, 48),     # arenito fenda escura
        25: (62, 30, 38),     # contorno rocha
        26: (156, 148, 142),  # caixa metal clara
        27: (112, 108, 116),  # caixa metal media
        28: (76, 74, 88),     # viga / sombra metal
        29: (236, 172, 48),   # faixa amarela de seguranca
        30: (184, 116, 36),   # faixa laranja/ambar
        31: (44, 42, 54),     # faixa preta / junta escura
        32: (218, 86, 62),    # detalhe ferrugem/container
        # 33..41: Plataforma isométrica de pouso e torre de controle
        33: (174, 182, 196),  # chanfro claro do deck
        34: (138, 146, 164),  # topo principal do deck
        35: (114, 122, 142),  # placa secundaria do deck
        36: (88, 96, 118),    # face esquerda / sombra suave
        37: (66, 74, 96),     # face esquerda escura
        38: (48, 54, 74),     # face direita (sombra forte)
        39: (30, 34, 50),     # contorno / junta funda
        40: (78, 168, 188),   # vidro/painel azul torre
        41: (244, 206, 116),  # janelinha iluminada
        # 42..49: Nave espacial + droide sinalizador
        42: (238, 242, 248),  # fuselagem branco-prata
        43: (188, 198, 214),  # fuselagem meio-tom
        44: (126, 138, 162),  # fuselagem sombra
        45: (74, 84, 110),    # asa inferior / aco escuro
        46: (42, 136, 214),   # faixa azul cobalto da nave
        47: (224, 72, 64),    # detalhe vermelho da nave / droide
        48: (46, 204, 224),   # reflexo vidro da cabine
        49: (22, 34, 62),     # vidro escuro da cabine
        # 50..55: PAL_CYCLE — luzes sequenciais da pista de pouso
        50: (56, 84, 102),
        51: (72, 128, 144),
        52: (92, 194, 198),
        53: (248, 198, 72),
        54: (255, 246, 188),
        55: (128, 224, 220),
        # 56..59: PAL_PULSE 1 — farol da torre e radar
        56: (120, 56, 36),
        57: (208, 108, 48),
        58: (248, 184, 84),
        59: (255, 244, 196),
        # 60..63: PAL_PULSE 2 — propulsores de plasma e bastoes do droide
        60: (32, 152, 206),
        61: (72, 218, 246),
        62: (176, 248, 255),
        63: (252, 255, 255),
    }

    night_raw = dict(day_raw)
    night_raw.update({
        1: (12, 16, 40),
        2: (18, 24, 58),
        3: (28, 34, 78),
        4: (44, 42, 94),
        5: (68, 56, 112),
        6: (116, 126, 178),
        7: (78, 86, 134),
        8: (44, 48, 88),
        9: (158, 172, 218),
        10: (52, 46, 82),
        11: (38, 34, 64),
        12: (26, 24, 48),
        13: (14, 14, 30),
        14: (236, 244, 255),  # estrelas acendem no ceu noturno!
        15: (82, 88, 138),
        16: (64, 68, 114),
        17: (46, 50, 90),
        18: (34, 38, 72),
        19: (22, 24, 48),
        20: (92, 228, 255),
        21: (76, 48, 64),
        22: (58, 36, 52),
        23: (42, 26, 42),
        24: (28, 18, 32),
        25: (16, 10, 22),
        26: (86, 92, 118),
        27: (62, 66, 90),
        28: (42, 46, 68),
        29: (196, 138, 42),
        30: (142, 86, 30),
        31: (20, 22, 34),
        32: (138, 52, 48),
        33: (110, 122, 152),
        34: (82, 92, 120),
        35: (64, 72, 98),
        36: (48, 56, 80),
        37: (34, 40, 62),
        38: (24, 28, 46),
        39: (12, 14, 26),
        40: (56, 178, 214),
        41: (255, 224, 128),
        42: (178, 192, 218),
        43: (132, 146, 176),
        44: (84, 96, 126),
        45: (46, 54, 78),
        46: (34, 118, 208),
        47: (204, 64, 64),
        48: (76, 228, 252),
        49: (14, 24, 48),
    })

    def quant(m):
        rgb, u565 = [], []
        for i in range(64):
            rq, gq, bq, v = rgb565_quantize(*m[i])
            rgb.append((rq, gq, bq))
            u565.append(v)
        return rgb, u565

    return quant(day_raw), quant(night_raw)


def h2d(x: int, y: int) -> int:
    n = (x * 374761393 + y * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return (n ^ (n >> 16)) & 0xFF


def make_canvas(w: int, h: int, fill: int = 0) -> List[List[int]]:
    return [[fill] * w for _ in range(h)]


def pset(buf: List[List[int]], x: int, y: int, c: int):
    if 0 <= y < len(buf) and 0 <= x < len(buf[0]):
        buf[y][x] = c


def iso_fill_diamond(buf, cx: int, cy: int, rx: int, ry: int, c: int):
    for dy in range(-ry, ry + 1):
        span = int(round(rx * (1.0 - abs(dy) / float(ry)))) if ry > 0 else rx
        for dx in range(-span, span + 1):
            pset(buf, cx + dx, cy + dy, c)


def iso_prism(buf, cx: int, cy_top: int, rx: int, ry: int, height: int,
              c_top: int, c_left: int, c_right: int, c_bevel: int, c_outline: int):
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


def build_sky_canyon_layer() -> List[List[int]]:
    """L0 (120x120): ceu crepuscular/estrelado, planeta anelado, lua e mesas do canion."""
    g = make_canvas(W, H, 1)
    bayer = ((0, 2), (3, 1))
    for y in range(H):
        for x in range(W):
            t = y / 72.0
            if t < 0.28:
                c = 1 if (t < 0.16 or bayer[y & 1][x & 1] == 0) else 2
            elif t < 0.52:
                c = 2 if (t < 0.40 or bayer[y & 1][x & 1] < 2) else 3
            elif t < 0.78:
                c = 3 if (t < 0.65 or bayer[y & 1][x & 1] == 0) else 4
            else:
                c = 4 if (t < 0.90 or bayer[y & 1][x & 1] < 2) else 5
            g[y][x] = c

    # Estrelas (indice 14: invisivel no dia, acende a noite!)
    for y in range(2, 46):
        for x in range(2, 118):
            if h2d(x * 3, y * 5) == 77:
                g[y][x] = 14

    # Lua pequena no alto centro-direita (afastada do relogio no topo esquerdo)
    mx, my, mr = 71, 12, 4
    for dy in range(-mr, mr + 1):
        for dx in range(-mr, mr + 1):
            if dx * dx + dy * dy <= mr * mr:
                pset(g, mx + dx, my + dy, 9 if dx + dy < 0 else 7)

    # Planeta anelado grande no canto superior direito
    px, py, pr = 95, 22, 11
    # Anel atras
    for ang_i in range(180):
        ang = math.pi + ang_i * math.pi / 180.0
        for rr in (16.5, 18.0, 19.5):
            rx = int(round(px + rr * math.cos(ang) * 0.95 - rr * 0.35 * math.sin(ang) * 0.3))
            ry = int(round(py + rr * 0.32 * math.sin(ang) + rr * math.cos(ang) * 0.25))
            pset(g, rx, ry, 7 if rr > 17.5 else 9)

    for dy in range(-pr, pr + 1):
        for dx in range(-pr, pr + 1):
            d2 = dx * dx + dy * dy
            if d2 <= pr * pr:
                lit = (-dx * 0.7 - dy * 0.7) / pr
                if lit > 0.35:
                    c = 6
                elif lit > -0.15:
                    c = 7
                else:
                    c = 8
                if (dy + dx // 3) % 4 == 0 and c == 7:
                    c = 6
                pset(g, px + dx, py + dy, c)

    # Anel na frente
    for ang_i in range(180):
        ang = ang_i * math.pi / 180.0
        for rr in (16.5, 18.0, 19.5):
            rx = int(round(px + rr * math.cos(ang) * 0.95 - rr * 0.35 * math.sin(ang) * 0.3))
            ry = int(round(py + rr * 0.32 * math.sin(ang) + rr * math.cos(ang) * 0.25))
            pset(g, rx, ry, 9 if rr < 18.5 else 6)

    # Mesas distantes e torres do porto espacial ao fundo
    for x in range(W):
        # Horizonte distante 1 (mais claro)
        h1 = 48 + int(6 * math.sin(x * 0.055) + 3 * math.cos(x * 0.14))
        if 18 <= x <= 32:
            h1 -= 6  # mesa plana a esquerda
        if 82 <= x <= 98:
            h1 -= 5  # mesa a direita
        for y in range(h1, H):
            g[y][x] = 10 if y < h1 + 8 else 11

        # Segunda camada de penhascos distantes + torres
        h2 = 60 + int(5 * math.cos(x * 0.065) + 2 * math.sin(x * 0.19))
        for y in range(h2, H):
            g[y][x] = 12 if y < h2 + 12 else 13

    # Silhuetas de torres distantes do espacoporto a direita/centro
    for tx, tw, th in ((54, 4, 15), (61, 3, 19), (86, 5, 14)):
        for dy in range(th):
            for dx in range(tw):
                pset(g, tx + dx, 58 - dy, 12)
        pset(g, tx + tw // 2, 58 - th - 2, 12)
        pset(g, tx + tw // 2, 58 - th - 1, 12)
        pset(g, tx + tw // 2, 58 - th, 20)  # luzinha distante

    return g


def build_sky_scroll_layer() -> List[List[int]]:
    """L1 (120x38 em y=10): nuvens deserticas finas + 2 naves distantes em trafego horizontal."""
    tw, th = 120, 38
    lay = make_canvas(tw, th, 0)

    # Faixas suaves de nuvens deserticas (horizontais, sem corte nas bordas)
    puffs = [
        (16, 14, 13, 3), (30, 13, 10, 3),
        (74, 24, 15, 3), (91, 25, 11, 3),
        (52, 31, 12, 2), (108, 18, 9, 2),
    ]
    for y in range(th):
        for x in range(tw):
            best = 999.0
            bdy = 0.0
            for px, py, rx, ry in puffs:
                du = ((x - px + tw // 2) % tw) - tw // 2
                ds = y - py
                nd = math.sqrt((du / rx) ** 2 + (ds / ry) ** 2)
                if nd < best:
                    best = nd
                    bdy = ds / ry
            if best <= 1.0:
                if bdy < -0.25:
                    lay[y][x] = 15
                elif bdy < 0.2:
                    lay[y][x] = 16
                elif bdy < 0.6:
                    lay[y][x] = 17
                else:
                    lay[y][x] = 18

    # Duas naves distantes de trafego no horizonte
    for sx, sy in ((20, 29), (88, 9)):
        pset(lay, sx, sy, 20)  # rastro motor
        pset(lay, sx + 1, sy, 19)
        pset(lay, sx + 2, sy, 19)
        pset(lay, sx + 3, sy, 19)
        pset(lay, sx + 2, sy - 1, 19)

    return lay


def build_dock_layer() -> List[List[int]]:
    """L2 (120x120): paredoes do canion, deck de pouso isometrico, guias PAL_CYCLE e torre."""
    fg = make_canvas(W, H, 0)

    # 1. Paredoes rochosos do canion na esquerda e direita (deixando abismo no meio-fundo)
    for x in range(W):
        if x < 38:
            ey = 66 + int(0.32 * x + 2 * math.sin(x * 0.25))
        elif x > 80:
            ey = 78 - int(0.28 * (x - 80) + 1.5 * math.cos(x * 0.3))
        else:
            ey = 96 + int(3 * math.sin(x * 0.15))
        for y in range(ey, H):
            dy = y - ey
            n = h2d(x, y)
            if dy < 2:
                c = 21 if n % 3 != 0 else 22
            elif dy < 8:
                c = 22 if (x + dy) % 5 != 0 else 23
            elif dy < 18:
                c = 23 if n % 4 != 0 else 24
            else:
                c = 24 if n % 5 != 0 else 25
            fg[y][x] = c

    # 2. Suporte estrutural metalico sob o deck isometrico
    cx, cy = 62, 82
    for px in (cx - 22, cx, cx + 22):
        for yy in range(cy + 10, H):
            pset(fg, px - 1, yy, 27)
            pset(fg, px, yy, 28)
            pset(fg, px + 1, yy, 25)

    # 3. Plataforma isometrica principal de pouso (losango 2:1)
    iso_prism(fg, cx, cy, 40, 20, 7, 34, 36, 38, 33, 39)

    # Faixas amarelas/pretas de perigo ao longo das bordas frontais da plataforma
    for k in range(1, 38):
        if k % 4 < 2:
            c = 29 if k % 4 == 0 else 30
        else:
            c = 31
        # Borda frontal esquerda
        pset(fg, cx - k, cy + 20 - k // 2 - 1, c)
        # Borda frontal direita
        pset(fg, cx + k, cy + 20 - k // 2 - 1, c)

    # Placas rebaixadas / juntas do deck
    iso_fill_diamond(fg, cx, cy, 28, 14, 35)
    for dy in range(-14, 15):
        span = int(round(28 * (1.0 - abs(dy) / 14.0)))
        pset(fg, cx - span, cy + dy, 36)
        pset(fg, cx + span, cy + dy, 33)
    # Alvo octogonal / H de pouso no centro
    iso_fill_diamond(fg, cx, cy + 1, 14, 7, 36)
    iso_fill_diamond(fg, cx, cy + 1, 10, 5, 34)

    # 4. Luzes sequenciais de aproximacao (PAL_CYCLE: indices 50..55!)
    # Duas fileiras paralelas apontando da borda frontal ate o centro de pouso
    for step in range(6):
        c = 50 + step
        lx_l = cx - 10 + step * 2
        ly_l = cy + 12 - step
        lx_r = cx + 10 - step * 2
        ly_r = cy + 12 - step
        pset(fg, lx_l, ly_l, c)
        pset(fg, lx_l + 1, ly_l, c)
        pset(fg, lx_r, ly_r, c)
        pset(fg, lx_r - 1, ly_r, c)

    # 5. Caixas de carga nos cantos esquerdo e direito do deck (deixando o droide livre)
    iso_prism(fg, 35, 84, 5, 3, 4, 26, 27, 28, 26, 31)
    iso_prism(fg, 41, 88, 5, 3, 3, 32, 23, 24, 29, 31)
    iso_prism(fg, 89, 82, 6, 3, 4, 26, 27, 28, 26, 31)

    # 6. Torre de controle a direita do deck
    tx, ty = 101, 56
    iso_prism(fg, tx, ty, 10, 5, 18, 34, 36, 38, 33, 39)
    iso_prism(fg, tx, ty - 7, 12, 6, 6, 33, 35, 38, 33, 39)
    # Janelas da torre iluminadas
    for dx in (-7, -5, -3, -1):
        pset(fg, tx + dx, ty - 4 + (dx + 8) // 3, 40)
        pset(fg, tx + dx, ty - 3 + (dx + 8) // 3, 41)
    for dx in (2, 4, 6):
        pset(fg, tx + dx, ty - 3 + (8 - dx) // 3, 40)
    # Farol lateral pulsante na torre (indices 56..59)
    pset(fg, tx - 10, ty - 5, 58)
    pset(fg, tx - 10, ty - 4, 59)

    return fg


def build_shuttle_frames() -> List[List[List[int]]]:
    """L3 (48x34, 12 quadros): nave pairando com propulsores de plasma (60..63) e brilho no chao."""
    sw, sh = 48, 34
    frames = []
    for f in range(12):
        fr = make_canvas(sw, sh, 0)
        ang = 2 * math.pi * f / 12.0
        bob = int(round(math.sin(ang) * 1.4))  # -1..+1 px suave

        # 1. Anel de calor / plasma refletido no chao do deck (y local ~ 28..32)
        gx, gy = 24, 29
        pulse_r = 9 + (1 if f % 4 < 2 else 0)
        for dy in range(-3, 4):
            for dx in range(-pulse_r, pulse_r + 1):
                d = (dx / float(pulse_r)) ** 2 + (dy / 3.0) ** 2
                if d <= 1.0:
                    c = 62 if d < 0.35 else (61 if d < 0.72 else 60)
                    if (dx + dy + f) % 3 != 0 or d < 0.5:
                        pset(fr, gx + dx, gy + dy, c)

        # 2. Plumas dos propulsores descendo sob a nave
        cy = 15 + bob
        cx = 24
        for tx_off in (-6, 6):
            plen = 4 + ((f + (0 if tx_off < 0 else 2)) % 3)
            for py in range(1, plen + 1):
                c = 63 if py == 1 else (62 if py == 2 else (61 if py == 3 else 60))
                pset(fr, cx + tx_off, cy + 5 + py, c)
                if py <= 2:
                    pset(fr, cx + tx_off - 1, cy + 5 + py, 61)

        # 3. Asas e estabilizadores (isometricos 2:1)
        # Asa traseira esquerda e direita
        for dx in range(-18, 19):
            w_y = abs(dx) // 3
            if abs(dx) >= 6:
                for wy in range(-1, 3):
                    c = 44 if wy == -1 else (45 if wy < 2 else 39)
                    pset(fr, cx + dx, cy + 1 + wy + w_y // 2, c)
        # Pontas luminosas nas asas (farol de navegacao)
        nav_c = 47 if f % 6 < 3 else 59
        pset(fr, cx - 18, cy + 4, nav_c)
        pset(fr, cx + 18, cy + 4, 62 if f % 6 >= 3 else 46)

        # 4. Fuselagem principal da nave (elipse isometrica apontando para baixo-esquerda)
        for dy in range(-5, 6):
            rx = int(round(13 * math.sqrt(max(0.0, 1.0 - (dy / 5.5) ** 2))))
            for dx in range(-rx, rx + 1):
                if dy <= -2:
                    c = 42  # topo branco-prata
                elif dy <= 1:
                    c = 43  # meio-tom
                elif dy <= 3:
                    c = 44  # sombra lateral
                else:
                    c = 45  # fundo aco
                if dy == 0 and -rx + 2 <= dx <= rx - 2:
                    c = 46  # faixa azul cobalto
                if abs(dx) == rx or dy == 5:
                    c = 39  # contorno nitido
                pset(fr, cx + dx, cy + dy, c)

        # Bico e faixa vermelha dianteira
        pset(fr, cx - 13, cy + 1, 47)
        pset(fr, cx - 12, cy + 1, 47)
        pset(fr, cx - 11, cy, 42)

        # Cabine de vidro escuro com reflexo ciano animado
        for dy in range(-4, -1):
            for dx in range(-7, 1):
                c = 49
                if dy == -4 and -5 <= dx <= -2:
                    c = 48
                if f % 12 in (2, 3) and dx == -4 and dy == -3:
                    c = 63
                pset(fr, cx + dx, cy + dy, c)

        # Naceles traseiras dos motores
        for nx in (cx - 7, cx + 5):
            for dy in range(2, 6):
                for dx in range(0, 4):
                    pset(fr, nx + dx, cy + dy, 45 if dx < 3 else 39)
            pset(fr, nx + 1, cy + 5, 62)

        frames.append(fr)
    return frames


def build_droid_frames() -> List[List[List[int]]]:
    """L4 (14x18, 10 quadros): droide sinalizador acenando com bastoes luminosos."""
    sw, sh = 14, 18
    frames = []
    for f in range(10):
        fr = make_canvas(sw, sh, 0)
        cx, cy = 7, 13
        # Sombra e base com rodinhas
        for dx in range(-2, 3):
            pset(fr, cx + dx, cy + 3, 39)
        pset(fr, cx - 2, cy + 2, 45)
        pset(fr, cx + 2, cy + 2, 45)
        # Corpo do droide
        for dy in range(-3, 2):
            for dx in range(-2, 3):
                c = 42 if dy == -3 else (43 if dx < 1 else 44)
                if dy == -1 and dx == 0:
                    c = 47  # luz no peito
                pset(fr, cx + dx, cy + dy, c)
        # Cabeca com visor ciano
        for dy in range(-6, -3):
            for dx in range(-2, 3):
                pset(fr, cx + dx, cy + dy, 42 if dy == -6 else 43)
        pset(fr, cx - 1, cy - 5, 48)
        pset(fr, cx, cy - 5, 63 if f % 5 == 0 else 48)
        pset(fr, cx + 1, cy - 5, 48)

        # Bracos + bastoes sinalizadores subindo e descendo em alternancia
        up_l = -1 if f < 5 else 2
        up_r = 2 if f < 5 else -1
        # Esquerdo
        pset(fr, cx - 3, cy - 2 + (up_l // 2), 45)
        pset(fr, cx - 4, cy - 3 + up_l, 62)
        pset(fr, cx - 4, cy - 4 + up_l, 63)
        # Direito
        pset(fr, cx + 3, cy - 2 + (up_r // 2), 45)
        pset(fr, cx + 4, cy - 3 + up_r, 62)
        pset(fr, cx + 4, cy - 4 + up_r, 63)
        frames.append(fr)
    return frames


def build_radar_frames() -> List[List[List[int]]]:
    """L5 (14x14, 10 quadros): antena/radar giratorio no topo da torre de controle."""
    sw, sh = 14, 14
    frames = []
    for f in range(10):
        fr = make_canvas(sw, sh, 0)
        cx, cy = 7, 10
        # Mastro fixo
        for dy in range(0, 4):
            pset(fr, cx, cy + dy, 33 if dy == 0 else 38)
        # Prato giratorio (largura varia simulando rotacao)
        phase = f % 10
        widths = (4, 3, 2, 1, 2, 4, 3, 2, 1, 2)
        rw = widths[phase]
        for dx in range(-rw, rw + 1):
            pset(fr, cx + dx, cy - 1, 42 if dx <= 0 else 44)
            if abs(dx) == rw and rw >= 2:
                pset(fr, cx + dx, cy - 2, 43)
        # Ponto emissor no centro e arco de onda subindo
        pset(fr, cx, cy - 2, 59)
        if f % 5 < 3:
            r_arc = 2 + (f % 5)
            pset(fr, cx - 1, cy - 2 - r_arc, 58)
            pset(fr, cx, cy - 3 - r_arc, 59)
            pset(fr, cx + 1, cy - 2 - r_arc, 58)
        frames.append(fr)
    return frames


# =============================================================================
# Codificador / Decodificador PXS1 (identico ao contrato do motor em C++)
# =============================================================================

def rle_encode_row(row: List[int]) -> bytes:
    out = bytearray()
    n = len(row)
    i = 0
    while i < n:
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
    blob = bytearray()
    offs = bytearray()
    for row in grid:
        offs += struct.pack("<H", len(blob))
        blob += rle_encode_row(row)
    return bytes(offs), bytes(blob)


def encode_sprite_rle(frames: List[List[List[int]]]) -> bytes:
    nf = len(frames)
    sh = len(frames[0])
    sw = len(frames[0][0])
    out = bytearray(struct.pack("<BBB", sw, sh, nf))
    frame_blobs = []
    for fr in frames:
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
    cur = 3 + nf * 2
    for fb in frame_blobs:
        out += struct.pack("<H", cur)
        cur += len(fb)
    for fb in frame_blobs:
        out += fb
    return bytes(out)


def write_pxs(path: Path) -> dict:
    (_, day_565), (_, night_565) = build_palettes()
    sky = build_sky_canyon_layer()
    mist = build_sky_scroll_layer()
    dock = build_dock_layer()
    shuttle = build_shuttle_frames()
    droid = build_droid_frames()
    radar = build_radar_frames()

    pal_bytes = bytearray()
    for arr in (day_565, night_565):
        for v in arr:
            pal_bytes += struct.pack("<H", v)

    pal_ops = [
        (1, 50, 6, 600, 1),    # luzes da pista de pouso
        (2, 56, 4, 1500, 1),   # farol da torre e radar
        (2, 60, 4, 1000, 2),   # propulsores de plasma e bastoes
    ]
    pal_ops_bytes = bytearray()
    for op, st, cnt, per, param in pal_ops:
        pal_ops_bytes += struct.pack("<BBBHB", op, st, cnt, per, param)

    s_offs, s_blob = encode_grid_rle(sky)
    m_offs, m_blob = encode_grid_rle(mist)
    d_offs, d_blob = encode_grid_rle(dock)
    spr_shuttle = encode_sprite_rle(shuttle)
    spr_droid = encode_sprite_rle(droid)
    spr_radar = encode_sprite_rle(radar)

    layers_meta = [
        (0, 0, 0, W, H, 0, 0, 0, s_offs + s_blob),
        (1, 0, 10, 120, 38, 20 * 256, 0, 0, m_offs + m_blob),  # +20 px/s -> 2 px/quadro a 10 fps
        (0, 0, 0, W, H, 0, 0, 0, d_offs + d_blob),
        (2, 38, 49, 48, 34, 0, 0, 10, spr_shuttle),
        (2, 20, 72, 14, 18, 0, 0, 10, spr_droid),
        (2, 94, 34, 14, 14, 0, 0, 10, spr_radar),
    ]

    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    ld_fmt = "<BhhHHhhBII"
    ld_size = struct.calcsize(ld_fmt)

    data_start = hdr_size + len(pal_bytes) + len(pal_ops_bytes) + len(layers_meta) * ld_size
    layer_descs = bytearray()
    data_blob = bytearray()
    layer_sizes = []
    for ltype, lx, ly, lw, lh, vx, vy, lfps, ldata in layers_meta:
        off = data_start + len(data_blob)
        layer_descs += struct.pack(ld_fmt, ltype, lx, ly, lw, lh, vx, vy, lfps, off, len(ldata))
        data_blob += ldata
        layer_sizes.append(len(ldata))

    header = struct.pack(
        hdr_fmt,
        b"PXS1", 1, 0, W, H, SCALE, FPS, 2, 64,
        len(pal_ops), len(layers_meta),
        b"porto-estelar", b"Porto Estelar",
    )
    pxs_bytes = header + pal_bytes + pal_ops_bytes + layer_descs + data_blob
    path.write_bytes(pxs_bytes)

    return {
        "total_bytes": len(pxs_bytes),
        "sky_bytes": layer_sizes[0],
        "mist_bytes": layer_sizes[1],
        "dock_bytes": layer_sizes[2],
        "shuttle_bytes": layer_sizes[3],
        "crew_bytes": layer_sizes[4] + layer_sizes[5],
    }


def decode_pxs_and_render(pxs_path: Path, pal_idx: int, frame_idx: int, layer_mask: int = 0x3F) -> Image.Image:
    raw = pxs_path.read_bytes()
    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    _, _, _, w, h, scale, _, pal_count, pal_colors, n_ops, n_layers, _, _ = struct.unpack(hdr_fmt, raw[:hdr_size])

    pos = hdr_size
    pal_size = pal_colors * 2
    pal_565 = list(struct.unpack(f"<{pal_colors}H", raw[pos + pal_idx * pal_size:pos + (pal_idx + 1) * pal_size]))
    pos += pal_count * pal_size

    ops = []
    for _ in range(n_ops):
        ops.append(struct.unpack("<BBBHB", raw[pos:pos + 6]))
        pos += 6

    ld_fmt = "<BhhHHhhBII"
    ld_size = struct.calcsize(ld_fmt)
    layers = []
    for _ in range(n_layers):
        layers.append(struct.unpack(ld_fmt, raw[pos:pos + ld_size]))
        pos += ld_size

    t_ms = frame_idx * FRAME_MS
    active_565 = list(pal_565)
    for op, st, cnt, per, param in ops:
        if op == 1:
            sh = (t_ms * cnt // per) % cnt
            orig = pal_565[st:st + cnt]
            for i in range(cnt):
                active_565[st + i] = orig[(i - sh) % cnt]
        elif op == 2:
            phase = (t_ms % per) / float(per)
            wave = 0.5 - 0.5 * math.cos(2 * math.pi * phase)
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

    lut_rgb = []
    for v in active_565:
        r5, g6, b5 = (v >> 11) & 31, (v >> 5) & 63, v & 31
        lut_rgb.append(((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)))

    decoded_static, decoded_scroll, decoded_sprites = {}, {}, {}
    for li, (ltype, lx, ly, lw, lh, vx, vy, lfps, doff, dlen) in enumerate(layers):
        if not (layer_mask & (1 << li)):
            continue
        blob = raw[doff:doff + dlen]
        if ltype == 0:
            offs = struct.unpack(f"<{lh}H", blob[:lh * 2])
            decoded_static[li] = (offs, blob[lh * 2:], lw, lh, lx, ly)
        elif ltype == 1:
            offs = struct.unpack(f"<{lh}H", blob[:lh * 2])
            rows = [rle_decode_row(blob[lh * 2:], offs[r], lw) for r in range(lh)]
            decoded_scroll[li] = (rows, lw, lh, lx, ly)
        else:
            _, _, nf = struct.unpack("<BBB", blob[:3])
            foffs = struct.unpack(f"<{nf}H", blob[3:3 + nf * 2])
            fo = foffs[frame_idx % nf]
            x0, y0, cw, ch = struct.unpack("<BBBB", blob[fo:fo + 4])
            srows = []
            p = fo + 4
            for _ in range(ch):
                srows.append(rle_decode_row(blob, p, cw))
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
            decoded_sprites[li] = (lx + x0, ly + y0, cw, ch, srows)

    img = Image.new("RGB", (w * scale, h * scale))
    px_out = img.load()
    for y in range(h):
        line_idx = [1] * w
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
                            if row_px[x]:
                                line_idx[slx + x] = row_px[x]
            elif ltype == 1:
                rows, tw, th, slx, sly = decoded_scroll[li]
                ox = (2 * frame_idx) % tw
                if sly <= y < sly + th:
                    srow = rows[y - sly]
                    for x in range(w):
                        c = srow[(x - ox) % tw]
                        if c:
                            line_idx[x] = c
            else:
                sx0, sy0, cw, ch, srows = decoded_sprites[li]
                if sy0 <= y < sy0 + ch:
                    srow = srows[y - sy0]
                    for x in range(cw):
                        if srow[x] and 0 <= sx0 + x < w:
                            line_idx[sx0 + x] = srow[x]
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
    q_frames = [f.quantize(colors=64, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE) for f in frames]
    q_frames[0].save(
        out_path, save_all=True, append_images=q_frames[1:],
        duration=FRAME_MS, loop=0, optimize=False, disposal=2,
    )


def overlay_clock_hud(img: Image.Image) -> Image.Image:
    out = img.copy()
    d = ImageDraw.Draw(out)
    font_big = ImageFont.load_default()
    font_small = ImageFont.load_default()
    for cand in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(cand):
            font_big = ImageFont.truetype(cand, 38)
            font_small = ImageFont.truetype(cand, 13)
            break
    tx, ty = 14, 10
    for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1), (0, 2), (1, 2)):
        d.text((tx + ox, ty + oy), "14:25", font=font_big, fill=(14, 24, 38))
        d.text((tx + ox, ty + 41 + oy), "QUA 02 DEZ  |  23°", font=font_small, fill=(14, 24, 38))
    d.text((tx, ty), "14:25", font=font_big, fill=(252, 254, 255))
    d.text((tx, ty + 41), "QUA 02 DEZ  |  23°", font=font_small, fill=(224, 246, 255))
    return out


def build_layers_sheet(pxs_path: Path, report: dict, out_path: Path):
    l0 = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b000001)
    l1 = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b000010)
    l2 = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b000100)
    day_full = decode_pxs_and_render(pxs_path, 0, 14, layer_mask=0b111111)
    night_full = decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0b111111)

    pad, tile = 24, 240
    cols, rows = 3, 2
    sheet = Image.new("RGB", (pad + cols * (tile + pad), 74 + rows * (tile + 48) + pad), (14, 17, 24))
    d = ImageDraw.Draw(sheet)
    font_title = ImageFont.load_default()
    font_sub = ImageFont.load_default()
    for cand in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(cand):
            font_title = ImageFont.truetype(cand, 20)
            font_sub = ImageFont.truetype(cand, 12)
            break

    d.text((pad, 14), "pxscene (PXS1) — Cena 2: 'Porto Estelar' (Canyon Docking Bay)", font=font_title, fill=(240, 246, 255))
    d.text(
        (pad, 42),
        f"Arquivo único: {report['total_bytes']} B ({report['total_bytes']/1024:.1f} KB)  |  120×120 @ 2× → 240×240  |  64 cores RGB565  |  Dia + Noite",
        font=font_sub,
        fill=(146, 210, 224),
    )

    cards = [
        (l0, "L0: Céu, Planeta + Mesas", f"{report['sky_bytes']} B RLE (estrelas acendem à noite)"),
        (l1, "L1: Nuvens + Tráfego (SCROLL)", f"{report['mist_bytes']} B RLE (scroll horizontal contínuo)"),
        (l2, "L2: Deck Isométrico + Torre", f"{report['dock_bytes']} B RLE + pista PAL_CYCLE"),
        (day_full, "Composição Final — Dia", f"Nave + droide + radar ({report['shuttle_bytes'] + report['crew_bytes']} B)"),
        (night_full, "Composição Final — Noite", "Mesma geometria, só muda a paleta (+128 B)"),
        (overlay_clock_hud(day_full), "Com HUD Relógio SmallTV", "14:25 + data + clima por cima do céu"),
    ]
    for idx, (im, title, sub) in enumerate(cards):
        col, row = idx % cols, idx // cols
        x0, y0 = pad + col * (tile + pad), 74 + row * (tile + 48)
        sheet.paste(im, (x0, y0))
        d.rectangle((x0 - 1, y0 - 1, x0 + tile, y0 + tile), outline=(48, 58, 76))
        d.text((x0, y0 + tile + 7), title, font=font_sub, fill=(235, 240, 250))
        d.text((x0, y0 + tile + 24), sub, font=font_sub, fill=(138, 160, 186))
    sheet.save(out_path)


def main():
    pxs_path = OUT_DIR / "porto-estelar.pxs"
    report = write_pxs(pxs_path)
    print("=== Relatorio PXS1 (porto-estelar.pxs) ===")
    for k, v in report.items():
        print(f"  {k:16s}: {v:6d} B")

    day_frames = [decode_pxs_and_render(pxs_path, 0, f) for f in range(TOTAL_FRAMES)]
    night_frames = [decode_pxs_and_render(pxs_path, 1, f) for f in range(TOTAL_FRAMES)]
    make_gif(day_frames, OUT_DIR / "porto-dia.gif")
    make_gif(night_frames, OUT_DIR / "porto-noite.gif")
    overlay_clock_hud(day_frames[14]).save(OUT_DIR / "porto-relogio.png")
    build_layers_sheet(pxs_path, report, OUT_DIR / "porto-camadas.png")
    print("Gerado com sucesso em:", OUT_DIR)


if __name__ == "__main__":
    main()
