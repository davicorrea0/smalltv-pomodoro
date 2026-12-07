#!/usr/bin/env python3
"""
Cena 5 do motor pxscene (PXS1 / .pxs): "Expresso do Crepusculo"
Trem panoramico em 120x120 -> 240x240 (2x), 64 cores RGB565, paletas Dia + Noite.
Demonstra o compositor com ordenacao em profundidade:
  - L0: ceu de por-do-sol / noite estrelada + oceano distante (STATIC_STREAM)
  - L1: nuvens distantes lentas (SCROLL -10 px/s)
  - L2: montanhas costeiras + cidade com janelas que acendem a noite (SCROLL -20 px/s)
  - L3: postes da catenaria + pinheiros passando rapido (SCROLL -60 px/s)
  - L4: moldura da cabine do trem + cortina + mesa de madeira recortando a janela (STATIC_STREAM por cima!)
  - L5: alca de mao balancando suavemente no teto (SPRITE 12 quadros)
  - L6: caneca de cafe fumegante no peitoril da janela (SPRITE 10 quadros)

Gera em pesquisas/pxscene-demo/:
  - expresso-noturno.pxs
  - expresso-dia.gif
  - expresso-noite.gif
  - expresso-relogio.png
  - expresso-camadas.png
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
TOTAL_FRAMES = 60
FRAME_MS = 100

PX_COS_Q8 = [
    0,   1,   2,   5,   9,  15,  21,  29,  37,  47,  57,  68,  79,  91, 103, 115,
    128, 140, 152, 164, 176, 187, 198, 208, 218, 226, 234, 240, 246, 250, 253, 254,
    255, 254, 253, 250, 246, 240, 234, 226, 218, 208, 198, 187, 176, 164, 152, 140,
    128, 115, 103,  91,  79,  68,  57,  47,  37,  29,  21,  15,   9,   5,   2,   1,
]


def rgb565_quantize(r: int, g: int, b: int) -> Tuple[int, int, int, int]:
    r5 = (max(0, min(255, int(r))) >> 3) & 0x1F
    g6 = (max(0, min(255, int(g))) >> 2) & 0x3F
    b5 = (max(0, min(255, int(b))) >> 3) & 0x1F
    val = (r5 << 11) | (g6 << 5) | b5
    rq = (r5 << 3) | (r5 >> 2)
    gq = (g6 << 2) | (g6 >> 4)
    bq = (b5 << 3) | (b5 >> 2)
    return rq, gq, bq, val


def build_palettes():
    day_raw = {
        0: (0, 0, 0),
        # 1..10: Ceu crepusculo / horizonte + lua + estrelas + mar
        1: (54, 62, 112),     # ceu alto
        2: (84, 78, 134),     # ceu medio-alto
        3: (146, 98, 136),    # ceu medio violaceo
        4: (212, 134, 118),   # ceu baixo salmao
        5: (248, 186, 122),   # horizonte dourado
        6: (252, 228, 176),   # sol / brilho da lua
        7: (58, 66, 116),     # estrelas (ocultas de dia, acendem a noite!)
        8: (64, 88, 136),     # mar distante
        9: (102, 118, 158),   # brilho suave do mar
        10: (196, 162, 154),  # nuvem contorno suave
        # 11..15: Nuvens (L1)
        11: (252, 222, 190),  # nuvem topo iluminado
        12: (232, 176, 158),  # nuvem meio
        13: (176, 128, 146),  # nuvem base
        14: (132, 98, 132),   # nuvem sombra
        15: (255, 242, 212),  # filete de sol na nuvem
        # 16..24: Montanhas costeiras e vila distante (L2)
        16: (106, 90, 126),   # serra distante
        17: (82, 70, 106),    # montanha media
        18: (58, 52, 86),     # montanha base
        19: (40, 38, 68),     # cidade silhueta
        20: (96, 86, 116),    # janela apagada de dia -> ACENDE A NOITE!
        21: (118, 102, 128),  # janela secundaria -> acende laranja a noite!
        22: (68, 72, 104),    # telhado vila
        23: (218, 168, 126),  # areia / encosta iluminada
        24: (34, 34, 58),     # sombra vila
        # 25..30: Primeiro plano rapido fora da janela (L3: postes, fios e pinheiros)
        25: (24, 24, 42),     # poste e fio
        26: (42, 40, 62),     # destaque metal poste
        27: (20, 34, 46),     # pinheiro escuro
        28: (34, 56, 66),     # pinheiro iluminado
        29: (48, 42, 62),     # trilho / guard-rail
        30: (14, 16, 28),     # contorno escuro primeiro plano
        # 31..46: Cabine interna do trem (L4) + cortina + mesa + alca + caneca
        31: (46, 36, 44),     # parede escura superior da cabine (fundo otimo pro relogio!)
        32: (68, 52, 60),     # moldura media da cabine
        33: (96, 74, 78),     # borda iluminada da moldura
        34: (26, 20, 28),     # sombra / fenda / parafuso
        35: (126, 84, 60),    # madeira clara do peitoril/mesa
        36: (94, 60, 44),     # madeira media
        37: (64, 38, 30),     # madeira sombra
        38: (158, 110, 78),   # brilho madeira
        39: (146, 56, 64),    # cortina vermelha-vinho clara
        40: (108, 38, 48),    # cortina media
        41: (72, 24, 34),     # cortina sombra
        42: (224, 214, 200),  # caneca ceramica clara & alca creme
        43: (176, 164, 154),  # caneca sombra
        44: (92, 54, 38),     # liquido do cafe
        45: (234, 232, 238),  # vapor do cafe
        46: (144, 152, 174),  # haste metalica da alca / luminaria
        # 47..52: PAL_CYCLE 1 — reflexos e luzinhas da costa (L0/L2)
        47: (54, 82, 130),
        48: (74, 108, 156),
        49: (126, 154, 192),
        50: (246, 204, 138),
        51: (255, 242, 196),
        52: (104, 138, 182),
        # 53..56: PAL_PULSE 1 — luz de teto aconchegante da cabine
        53: (188, 128, 72),
        54: (228, 174, 98),
        55: (252, 224, 154),
        56: (255, 248, 216),
        # 57..60: PAL_PULSE 2 — farol distante da costa / sinal ferroviario
        57: (132, 48, 52),
        58: (212, 84, 64),
        59: (252, 168, 84),
        60: (255, 240, 184),
        # 61..63: detalhes extras da cabine
        61: (54, 48, 66),     # assento estofado sombra
        62: (84, 74, 98),     # assento estofado medio
        63: (116, 104, 132),  # assento estofado luz
    }

    night_raw = dict(day_raw)
    night_raw.update({
        1: (10, 14, 34),
        2: (14, 20, 48),
        3: (22, 28, 66),
        4: (32, 36, 80),
        5: (46, 46, 94),
        6: (236, 244, 255),   # lua brilhante a noite
        7: (226, 236, 255),   # estrelas acendem forte a noite!
        8: (14, 24, 52),
        9: (28, 48, 86),
        10: (48, 56, 96),
        11: (58, 66, 112),
        12: (42, 48, 88),
        13: (28, 34, 66),
        14: (18, 22, 48),
        15: (82, 92, 142),
        16: (34, 38, 68),
        17: (24, 28, 54),
        18: (16, 18, 38),
        19: (10, 12, 26),
        20: (252, 214, 108),  # janelas da vila ACENDEM em amarelo quente!
        21: (242, 138, 72),   # janelas secundarias laranja!
        22: (20, 24, 46),
        23: (36, 42, 74),
        24: (10, 12, 24),
        25: (8, 10, 20),
        26: (22, 26, 44),
        27: (8, 16, 26),
        28: (14, 28, 42),
        29: (20, 22, 36),
        30: (4, 6, 14),
        # Cabine fica bem aconchegante de noite sob a luz quente de leitura
        31: (28, 24, 34),
        32: (46, 38, 48),
        33: (78, 62, 66),
        34: (14, 12, 20),
        35: (104, 68, 48),
        36: (74, 46, 34),
        37: (48, 28, 22),
        38: (146, 98, 64),
        39: (122, 44, 54),
        40: (88, 28, 38),
        41: (52, 16, 24),
        42: (202, 192, 178),
        43: (138, 126, 120),
        45: (184, 194, 222),
        47: (16, 32, 66),
        48: (28, 58, 102),
        49: (64, 118, 174),
        50: (248, 196, 86),
        51: (255, 244, 176),
        52: (44, 88, 136),
        61: (36, 32, 48),
        62: (58, 50, 74),
        63: (86, 74, 106),
    })

    def encode(raw):
        rgb = [(0, 0, 0)] * 64
        u16 = [0] * 64
        for idx, c in raw.items():
            rq, gq, bq, val = rgb565_quantize(*c)
            rgb[idx] = (rq, gq, bq)
            u16[idx] = val
        return rgb, u16

    return encode(day_raw), encode(night_raw)


def rle_encode_row(row: List[int]) -> bytes:
    out = bytearray()
    n = len(row)
    i = 0
    while i < n:
        if i + 1 < n and row[i] == row[i + 1]:
            val = row[i]
            run = 2
            while i + run < n and row[i + run] == val and run < 129:
                run += 1
            out.append(128 + (run - 2))
            out.append(val)
            i += run
        else:
            lit: List[int] = []
            while i < n and len(lit) < 128:
                if i + 1 < n and row[i] == row[i + 1]:
                    break
                lit.append(row[i])
                i += 1
            if not lit:
                lit.append(row[i])
                i += 1
            out.append(len(lit) - 1)
            out.extend(lit)
    return bytes(out)


def rle_decode_row(buf: bytes, off: int, width: int) -> List[int]:
    out: List[int] = []
    pos = off
    while len(out) < width and pos < len(buf):
        ctrl = buf[pos]
        pos += 1
        if ctrl < 128:
            cnt = ctrl + 1
            out.extend(buf[pos:pos + cnt])
            pos += cnt
        else:
            cnt = (ctrl - 128) + 2
            val = buf[pos]
            pos += 1
            out.extend([val] * cnt)
    if len(out) > width:
        del out[width:]
    while len(out) < width:
        out.append(0)
    return out


def encode_grid_rle(grid: List[List[int]]) -> Tuple[bytes, bytes]:
    offs = bytearray()
    blob = bytearray()
    for row in grid:
        enc = rle_encode_row(row)
        offs += struct.pack("<H", len(blob))
        blob += enc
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


def build_sky_sea_l0() -> List[List[int]]:
    g = [[1] * W for _ in range(H)]
    for y in range(H):
        if y < 22: col = 1
        elif y < 38: col = 2
        elif y < 52: col = 3
        elif y < 64: col = 4
        elif y < 74: col = 5
        elif y < 94: col = 8
        else: col = 1
        for x in range(W):
            g[y][x] = col

    # Estrelas ocultas no crepusculo que acendem na paleta Noite (indice 7)
    stars = [
        (78, 16), (86, 22), (94, 15), (66, 25), (102, 27), (74, 31),
        (56, 19), (89, 29), (44, 34), (62, 37), (81, 39), (98, 35),
    ]
    for sx, sy in stars:
        g[sy][sx] = 7

    # Lua crescente no canto superior direito da janela (x=88, y=24)
    mx, my = 86, 26
    for dy in range(-5, 6):
        for dx in range(-5, 6):
            d2 = dx * dx + dy * dy
            d_cut = (dx + 2) * (dx + 2) + (dy + 1) * (dy + 1)
            if d2 <= 22 and d_cut > 18:
                g[my + dy][mx + dx] = 6

    # Brilhos no mar distante (indices 47..52 PAL_CYCLE)
    for y in range(74, 92, 2):
        for x in range(10, 108, 4):
            if (x * 7 + y * 3) % 5 == 0:
                ph = (x // 4 + y) % 6
                for dx in range(2):
                    g[y][x + dx] = 47 + ph
    return g


def build_clouds_l1() -> List[List[int]]:
    # L1: 120x28 @ y=14, SCROLL lento -10 px/s
    tw, th = W, 28
    g = [[0] * tw for _ in range(th)]

    def puff(cx, cy, rx, ry, col):
        for dy in range(-ry, 1):
            for dx in range(-rx, rx + 1):
                if (dx * dx) / float(rx * rx) + (dy * dy) / float(ry * ry) <= 1.0:
                    py = cy + dy
                    if 0 <= py < th:
                        g[py][(cx + dx) % tw] = col

    for bx, by in ((22, 16), (68, 12), (104, 21)):
        puff(bx, by, 14, 5, 13)
        puff(bx - 5, by - 1, 8, 5, 12)
        puff(bx + 5, by - 1, 9, 4, 12)
        puff(bx - 2, by - 3, 7, 3, 11)
        puff(bx + 2, by - 4, 5, 2, 15)
    return g


def build_hills_town_l2() -> List[List[int]]:
    # L2: 120x38 @ y=44, SCROLL medio -20 px/s (montanhas + vilarejo costeiro + farol)
    tw, th = W, 38
    g = [[0] * tw for _ in range(th)]
    for x in range(tw):
        h_far = int(round(12 + math.sin(2 * math.pi * x / tw) * 5 + math.cos(4 * math.pi * x / tw) * 2))
        h_near = int(round(20 + math.sin(2 * math.pi * (x + 28) / tw) * 4 + math.sin(6 * math.pi * x / tw) * 2))
        for y in range(h_far, th):
            g[y][x] = 16 if y < h_far + 4 else 17
        for y in range(h_near, th):
            g[y][x] = 18 if y < th - 4 else 23

    # Pequena cidade costeira no cais + janelas que acendem a noite (20 e 21)
    buildings = [
        (14, 10, 12), (24, 14, 15), (38, 9, 10), (74, 11, 13), (85, 15, 16), (99, 8, 11)
    ]
    for bx, bw, bh in buildings:
        y0 = th - 5 - bh
        for y in range(y0, th - 4):
            for x in range(bx, bx + bw):
                xx = x % tw
                if y == y0:
                    g[y][xx] = 22
                else:
                    g[y][xx] = 19 if x % 2 == 0 else 24
        # Janelas espacadas
        for wy in range(y0 + 3, th - 6, 3):
            for wx in range(bx + 2, bx + bw - 2, 3):
                g[wy][wx % tw] = 20 if (wx + wy) % 2 == 0 else 21

    # Farol na ponta do molhe (x=58) com luz PAL_PULSE (57..60)
    for y in range(th - 18, th - 4):
        g[y][58] = 22
        g[y][59] = 24
    g[th - 20][58] = 59
    g[th - 20][59] = 60
    g[th - 19][58] = 58
    return g


def build_foreground_poles_l3() -> List[List[int]]:
    # L3: 120x46 @ y=44, SCROLL rapido -60 px/s (-6 px/quadro)
    tw, th = W, 46
    g = [[0] * tw for _ in range(th)]

    # Fios da catenaria ligando dois postes (cada 60 px)
    for x in range(tw):
        dx = x % 60
        sag = int(round(3.5 * math.sin(math.pi * dx / 60.0)))
        g[7 + sag][x] = 25
        g[13 + sag // 2][x] = 26

    # Postes a cada 60 px
    for px in (15, 75):
        for y in range(2, th):
            g[y][px] = 25
            g[y][px + 1] = 26
        for kx in range(-5, 6):
            g[6][px + kx] = 25
            g[12][px + kx] = 25

    # Silhuetas de pinheiros correndo na base
    trees = [(4, 15), (32, 18), (44, 13), (62, 16), (92, 19), (105, 14)]
    for tx, th_tree in trees:
        for dy in range(th_tree):
            y = th - th_tree + dy
            half = max(1, (dy * 5) // th_tree)
            for dx in range(-half, half + 1):
                g[y][(tx + dx) % tw] = 28 if dx < 0 else 27

    # Guarda-corpo da ferrovia embaixo
    for x in range(tw):
        g[th - 3][x] = 29
        g[th - 1][x] = 30
    return g


def build_cabin_frame_l4() -> List[List[int]]:
    # L4: STATIC_STREAM 120x120 com furo transparente (0) na janela panoramica!
    # A janela vai de x=14..105, y=14..88 (cantos chanfrados)
    g = [[31] * W for _ in range(H)]

    for y in range(H):
        for x in range(W):
            # Parede superior & esquerda bem limpa para o relogio HUD (x=6..62, y=4..42)
            # A janela abre em (12..108, 16..88), mantendo topo-esquerdo parcialmente escuro sobre o ceu calmo
            in_win = (12 <= x <= 107 and 14 <= y <= 88)
            # Cantos arredondados da janela
            if in_win:
                if (x < 16 and y < 18 and (16 - x) + (18 - y) > 4): in_win = False
                if (x > 103 and y < 18 and (x - 103) + (18 - y) > 4): in_win = False
                if (x < 16 and y > 84 and (16 - x) + (y - 84) > 4): in_win = False
                if (x > 103 and y > 84 and (x - 103) + (y - 84) > 4): in_win = False

            if in_win:
                g[y][x] = 0  # TRANSPARENTE! Mostra L0..L3 passando la fora
                # Borda metalica da esquadria
                if x in (12, 107) or y in (14, 88):
                    g[y][x] = 32
                elif x in (13, 106) or y in (15, 87):
                    g[y][x] = 33
                continue

            # Painel acima da janela: parede calma da cabine + luminaria em x=66..78, y=2..6
            if y < 14:
                g[y][x] = 31 if y < 10 else 32
            elif y <= 88:
                if x < 12:
                    g[y][x] = 31 if x < 8 else 32
                else:
                    # Cortina vinho no canto direito x=104..119
                    if x >= 106 and y < 86:
                        fold = (x + (y // 8)) % 4
                        g[y][x] = 39 if fold == 0 else (40 if fold < 3 else 41)
                    else:
                        g[y][x] = 32
            elif y < 94:
                # Peitoril / mesa de madeira horizontal (y=89..93)
                if y == 89: g[y][x] = 38
                elif y <= 91: g[y][x] = 35
                elif y == 92: g[y][x] = 36
                else: g[y][x] = 37
            else:
                # Inferior da cabine: painel escuro + estofado do banco
                if x < 34 or x > 86:
                    shade = ((x + y) // 6) % 3
                    g[y][x] = 63 if y < 98 else (62 if shade else 61)
                else:
                    g[y][x] = 34 if y == 94 else (31 if (y % 6) else 32)

    # Luminaria quente no teto (x=76..86, y=3..7, nao atrapalha o relogio na esquerda!)
    for x in range(76, 86):
        g[2][x] = 34
        g[3][x] = 55
        g[4][x] = 56 if 78 <= x <= 83 else 54
    for x in range(74, 88):
        g[5][x] = 53
    return g


def build_strap_frames() -> List[List[List[int]]]:
    # L5: alca de mao balancando suavemente em x=96, y=8 (14x24, 12 quadros @ 10 fps)
    sw, sh, nf = 14, 24, 12
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        ang = 0.24 * math.sin(2 * math.pi * f / nf)
        pivot_x, pivot_y = 7, 1
        # Presilha no teto
        for dx in (-1, 0, 1):
            fr[0][pivot_x + dx] = 34
            fr[1][pivot_x + dx] = 46
        # Haste ate o anel
        end_x = pivot_x + math.sin(ang) * 9.0
        end_y = pivot_y + math.cos(ang) * 9.0
        for s in range(1, 10):
            px = int(round(pivot_x + math.sin(ang) * s))
            py = int(round(pivot_y + math.cos(ang) * s))
            fr[py][px] = 46
        # Triangulo/anel da alca
        cx, cy = int(round(end_x)), int(round(end_y + 4))
        for dy in range(-3, 5):
            for dx in range(-4, 5):
                ax, ay = cx + dx, cy + dy
                if not (0 <= ax < sw and 0 <= ay < sh):
                    continue
                if abs(dy) >= 3 or abs(dx) >= 3:
                    if dy >= -2 and abs(dx) <= 4:
                        fr[ay][ax] = 42 if dx <= 0 else 43
        frames.append(fr)
    return frames


def build_mug_frames() -> List[List[List[int]]]:
    # L6: caneca de cafe no peitoril em x=78, y=73 (20x20, 10 quadros @ 8 fps)
    sw, sh, nf = 20, 20, 10
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        # Caneca (base em y=12..18)
        for y in range(12, 19):
            for x in range(6, 14):
                fr[y][x] = 42 if x < 11 else 43
        for x in range(7, 13):
            fr[12][x] = 44  # cafe escuro no topo
        # Asa da caneca
        for y in (13, 14, 15, 16):
            fr[y][14] = 42
            fr[y][15] = 43
        fr[13][14] = 42; fr[16][14] = 43

        # Vapor subindo suavemente (2 fios ondulados)
        for step in range(9):
            y = 10 - step
            phase = (f + step) * 0.65
            x1 = int(round(8.5 + math.sin(phase) * 1.4))
            x2 = int(round(11.5 + math.cos(phase + 1.0) * 1.3))
            if (step + f) % 3 != 2 and 0 <= y < sh:
                fr[y][x1] = 45
            if (step + f + 1) % 3 != 0 and 0 <= y - 1 < sh:
                fr[y - 1][x2] = 45
        frames.append(fr)
    return frames


def write_pxs(path: Path) -> dict:
    (_, day_565), (_, night_565) = build_palettes()
    l0 = build_sky_sea_l0()
    l1 = build_clouds_l1()
    l2 = build_hills_town_l2()
    l3 = build_foreground_poles_l3()
    l4 = build_cabin_frame_l4()
    l5 = build_strap_frames()
    l6 = build_mug_frames()

    pal_bytes = bytearray()
    for arr in (day_565, night_565):
        for v in arr:
            pal_bytes += struct.pack("<H", v)

    pal_ops = [
        (1, 47, 6, 950, 1),     # reflexos no mar
        (2, 53, 4, 2200, 1),    # luz quente da cabine
        (2, 57, 4, 1400, 2),    # farol distante da costa
    ]
    pal_ops_bytes = bytearray()
    for op, st, cnt, per, param in pal_ops:
        pal_ops_bytes += struct.pack("<BBBHB", op, st, cnt, per, param)

    o0, b0 = encode_grid_rle(l0)
    o1, b1 = encode_grid_rle(l1)
    o2, b2 = encode_grid_rle(l2)
    o3, b3 = encode_grid_rle(l3)
    o4, b4 = encode_grid_rle(l4)
    b5 = encode_sprite_rle(l5)
    b6 = encode_sprite_rle(l6)

    layers_meta = [
        (0,  0,  0, W, H,   0, 0,  0, o0 + b0),
        (1,  0, 14, W, 28, -10 * 256, 0,  0, o1 + b1),
        (1,  0, 44, W, 38, -20 * 256, 0,  0, o2 + b2),
        (1,  0, 44, W, 46, -60 * 256, 0,  0, o3 + b3),
        (0,  0,  0, W, H,   0, 0,  0, o4 + b4),  # moldura estatica POR CIMA do parallax!
        (2, 92,  6, 14, 24,  0, 0, 10, b5),
        (2, 76, 73, 20, 20,  0, 0,  8, b6),
    ]

    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    ld_fmt = "<BhhHHhhBII"
    ld_size = struct.calcsize(ld_fmt)
    data_start = hdr_size + len(pal_bytes) + len(pal_ops_bytes) + len(layers_meta) * ld_size

    layer_descs = bytearray()
    data_blob = bytearray()
    sizes = []
    for ltype, lx, ly, lw, lh, vx, vy, lfps, ldata in layers_meta:
        off = data_start + len(data_blob)
        layer_descs += struct.pack(ld_fmt, ltype, lx, ly, lw, lh, vx, vy, lfps, off, len(ldata))
        data_blob += ldata
        sizes.append(len(ldata))

    header = struct.pack(
        hdr_fmt,
        b"PXS1", 1, 0, W, H, SCALE, FPS, 2, 64,
        len(pal_ops), len(layers_meta),
        b"expresso-crepusculo", b"Expresso do Crepusculo",
    )
    pxs = header + pal_bytes + pal_ops_bytes + layer_descs + data_blob
    cache_used = sizes[1] + sizes[2] + sizes[3] + sizes[5] + sizes[6]
    assert cache_used <= 5500, f"Cache {cache_used} > 5500 B"
    path.write_bytes(pxs)
    return {
        "total_bytes": len(pxs),
        "cache_bytes": cache_used,
        "sky_bytes": sizes[0],
        "parallax_bytes": sizes[1] + sizes[2] + sizes[3],
        "cabin_bytes": sizes[4],
        "sprites_bytes": sizes[5] + sizes[6],
    }


def _scroll_pos(v_q8: int, dim: int, ms: int) -> int:
    if not v_q8 or not dim:
        return 0
    v_int = int(v_q8 / 256) if v_q8 >= 0 else -int((-v_q8) / 256)
    v_frac = v_q8 - v_int * 256
    sec = ms // 1000
    rem = ms % 1000
    sec_d = sec % dim
    sec_256 = sec % (dim * 256)
    px_whole = (sec_d * v_int) % dim
    q8_frac = (sec_256 * v_frac) % (dim * 256) + int((rem * v_q8) / 1000)
    px_frac = ((q8_frac + 128) // 256) if q8_frac >= 0 else -((-q8_frac + 128) // 256)
    return (px_whole + px_frac) % dim


def _spr_frame(nf: int, fps: int, ms: int) -> int:
    if nf <= 1 or not fps:
        return 0
    return (((ms // 1000) % nf) * (fps % nf) + ((ms % 1000) * fps) // 1000) % nf


def decode_pxs_and_render(pxs_path: Path, pal_idx: int, frame_idx: int, layer_mask: int = 0xFF) -> Image.Image:
    raw = pxs_path.read_bytes()
    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    _, _, _, w, h, scale, _, pal_count, pal_cols_u8, n_ops, n_layers, _, _ = struct.unpack(hdr_fmt, raw[:hdr_size])
    pal_colors = pal_cols_u8 or 256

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
            t = t_ms % per
            sh = (t * cnt // per) % cnt
            orig = pal_565[st:st + cnt]
            for i in range(cnt):
                active_565[st + i] = orig[(i + cnt - sh) % cnt]
        elif op == 2:
            t = t_ms % per
            ph = (t * 64) // per
            wave = PX_COS_Q8[ph & 63]
            gain = 218 if param == 2 else 184
            k = (wave * gain) >> 8
            for i in range(cnt):
                c0 = pal_565[st + i]
                c1 = pal_565[st + (i + 1 if i + 1 < cnt else i)]
                r0, g0, b0 = (c0 >> 11) & 31, (c0 >> 5) & 63, c0 & 31
                r1, g1, b1 = (c1 >> 11) & 31, (c1 >> 5) & 63, c1 & 31
                rr = (r0 * (256 - k) + r1 * k + 128) >> 8
                gg = (g0 * (256 - k) + g1 * k + 128) >> 8
                bb = (b0 * (256 - k) + b1 * k + 128) >> 8
                active_565[st + i] = (rr << 11) | (gg << 5) | bb

    lut_rgb = [((14, 18, 28) if i == 0 else (((v >> 11) & 31) << 3 | ((v >> 11) & 31) >> 2,
                                             ((v >> 5) & 63) << 2 | ((v >> 5) & 63) >> 4,
                                             (v & 31) << 3 | (v & 31) >> 2))
               for i, v in enumerate(active_565)]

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
            decoded_scroll[li] = (rows, lw, lh, lx, ly, vx, vy)
        else:
            _, _, nf = struct.unpack("<BBB", blob[:3])
            foffs = struct.unpack(f"<{nf}H", blob[3:3 + nf * 2])
            fo = foffs[_spr_frame(nf, lfps, t_ms)]
            x0, y0, cw, ch = struct.unpack("<BBBB", blob[fo:fo + 4])
            srows = []
            p = fo + 4
            for _ in range(ch):
                srows.append(rle_decode_row(blob, p, cw))
                x = 0
                while x < cw and p < len(blob):
                    ctrl = blob[p]; p += 1
                    if ctrl < 128:
                        cnt = ctrl + 1; p += cnt; x += cnt
                    else:
                        cnt = (ctrl - 128) + 2; p += 1; x += cnt
            decoded_sprites[li] = (lx + x0, ly + y0, cw, ch, srows)

    img = Image.new("RGB", (w * scale, h * scale))
    px_out = img.load()
    for y in range(h):
        line_idx = [1 if (layer_mask & 1) else 0] * w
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
                            if row_px[x] and 0 <= slx + x < w:
                                line_idx[slx + x] = row_px[x]
            elif ltype == 1:
                rows, tw, th, slx, sly, svx, svy = decoded_scroll[li]
                if sly <= y < sly + th:
                    ox = _scroll_pos(svx, tw, t_ms)
                    oy = _scroll_pos(svy, th, t_ms)
                    srow = rows[(y - sly - oy) % th]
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
    q_frames[0].save(out_path, save_all=True, append_images=q_frames[1:], duration=FRAME_MS, loop=0, optimize=True, disposal=2)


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
        d.text((tx + ox, ty + oy), "14:25", font=font_big, fill=(10, 14, 24))
        d.text((tx + ox, ty + 41 + oy), "QUA 02 DEZ  |  23°", font=font_small, fill=(10, 14, 24))
    d.text((tx, ty), "14:25", font=font_big, fill=(252, 254, 255))
    d.text((tx, ty + 41), "QUA 02 DEZ  |  23°", font=font_small, fill=(224, 244, 255))
    return out


def build_layers_sheet(pxs_path: Path, report: dict, out_path: Path):
    l_out = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b00001111)
    l_cabin = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b01110000)
    day_full = decode_pxs_and_render(pxs_path, 0, 14, layer_mask=0x7F)
    night_full = decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0x7F)

    pad, tile = 24, 240
    cols, rows = 3, 2
    sheet = Image.new("RGB", (pad + cols * (tile + pad), 74 + rows * (tile + 48) + pad), (12, 15, 22))
    d = ImageDraw.Draw(sheet)
    font_title = ImageFont.load_default()
    font_sub = ImageFont.load_default()
    for cand in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(cand):
            font_title = ImageFont.truetype(cand, 20)
            font_sub = ImageFont.truetype(cand, 12)
            break

    d.text((pad, 14), "pxscene (PXS1) — Cena 5: 'Expresso do Crepúsculo' (Parallax em Profundidade)", font=font_title, fill=(240, 246, 255))
    d.text(
        (pad, 42),
        f"Arquivo: {report['total_bytes']} B ({report['total_bytes']/1024:.1f} KB) | 120×120 @ 2× | 64 cores | 7 camadas | Cache RAM: {report['cache_bytes']} B",
        font=font_sub,
        fill=(146, 210, 224),
    )

    cards = [
        (l_out, "L0..L3: Parallax 3 Velocidades", f"Céu + -10 / -20 / -60 px/s ({report['parallax_bytes']} B)"),
        (l_cabin, "L4..L6: Cabine + Alça + Café", f"Recorte sobre o parallax ({report['cabin_bytes'] + report['sprites_bytes']} B)"),
        (decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0b00001111), "Noite: Estrelas + Vila Acesa", "Estrelas e janelas acendem à noite"),
        (day_full, "Composição Final — Dia", "Pôr do sol + alça + vapor em loop"),
        (night_full, "Composição Final — Noite", "Luminária quente sob céu estrelado"),
        (overlay_clock_hud(day_full), "Com HUD Relógio SmallTV", "14:25 + data + clima no canto calmo"),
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
    pxs_path = OUT_DIR / "expresso-noturno.pxs"
    report = write_pxs(pxs_path)
    print("=== Relatorio PXS1 (expresso-noturno.pxs) ===")
    for k, v in report.items():
        print(f"  {k:16s}: {v:6d} B")

    day_frames = [decode_pxs_and_render(pxs_path, 0, f) for f in range(TOTAL_FRAMES)]
    night_frames = [decode_pxs_and_render(pxs_path, 1, f) for f in range(TOTAL_FRAMES)]
    make_gif(day_frames, OUT_DIR / "expresso-dia.gif")
    make_gif(night_frames, OUT_DIR / "expresso-noite.gif")
    overlay_clock_hud(day_frames[14]).save(OUT_DIR / "expresso-relogio.png")
    build_layers_sheet(pxs_path, report, OUT_DIR / "expresso-camadas.png")
    print("Gerado com sucesso em:", OUT_DIR)


if __name__ == "__main__":
    main()
