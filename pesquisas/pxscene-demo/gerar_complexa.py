#!/usr/bin/env python3
"""
Cena 3 do motor pxscene (PXS1 / .pxs): "Cidadela Neon"
Cena complexa em resolucao nativa 240x240 @ 1x, 256 cores RGB565, paletas Dia + Noite,
6 canais de animacao de paleta (3 PAL_CYCLE + 3 PAL_PULSE) e 8 camadas (backdrop,
4 faixas de scroll em parallax e 3 sprites RLE multi-quadro).

Gera em pesquisas/pxscene-demo/:
  - cidadela-neon.pxs
  - cidadela-dia.gif
  - cidadela-noite.gif
  - cidadela-relogio.png
  - cidadela-camadas.png
"""

from __future__ import annotations

import math
import os
import struct
from pathlib import Path
from typing import Dict, List, Tuple

from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent
RAW_MASTER = OUT_DIR / "cidadela_base_raw.png"
W, H, SCALE, FPS = 240, 240, 1, 10
TOTAL_FRAMES = 60  # 60 quadros @ 100 ms = 6,0 s (loop exato)
FRAME_MS = 100

# Mesma tabela PX_COS_Q8 de pxscene_core.h para fidelidade bit-a-bit no preview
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
            start = i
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
            _ = start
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
        if len(blob) > 65535:
            raise ValueError(f"rowOffs estourou uint16_t ({len(blob)})")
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


def build_base_layer_and_palettes() -> Tuple[List[List[int]], List[int], List[int], List[Tuple[int, int, int]]]:
    if not RAW_MASTER.exists():
        raise FileNotFoundError(f"Master nao encontrada: {RAW_MASTER}")

    src = Image.open(RAW_MASTER).convert("RGB").resize((W, H), Image.Resampling.LANCZOS)

    # Quantiza para 219 cores adaptativas -> indices 1..219 (0=transparente, 220..255=animacoes/sprites)
    q_img = src.quantize(colors=219, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    raw_pal = q_img.getpalette()[:219 * 3]
    px_q = q_img.load()

    day_rgb: List[Tuple[int, int, int]] = [(0, 0, 0)] * 256
    for idx in range(219):
        r, g, b = raw_pal[idx * 3], raw_pal[idx * 3 + 1], raw_pal[idx * 3 + 2]
        rq, gq, bq, _ = rgb565_quantize(r, g, b)
        day_rgb[idx + 1] = (rq, gq, bq)

    # Slots reservados 220..255
    reserved_day: Dict[int, Tuple[int, int, int]] = {
        # 220..225: PAL_CYCLE 1 — dutos/neon ciano (onda fluindo)
        220: (18, 128, 168),
        221: (32, 178, 212),
        222: (68, 226, 244),
        223: (168, 250, 255),
        224: (84, 234, 248),
        225: (36, 164, 200),
        # 226..231: PAL_CYCLE 2 — luzes sequenciais ambar nas pontes/torres
        226: (132, 72, 34),
        227: (192, 114, 42),
        228: (242, 168, 62),
        229: (255, 228, 146),
        230: (246, 176, 68),
        231: (168, 96, 38),
        # 232..237: PAL_CYCLE 3 — reflexos cintilantes na agua do porto
        232: (24, 62, 104),
        233: (36, 112, 152),
        234: (62, 188, 214),
        235: (144, 240, 250),
        236: (52, 152, 186),
        237: (30, 88, 132),
        # 238..241: PAL_PULSE 1 — balizas e holo magenta/carmesim
        238: (146, 40, 128),
        239: (212, 74, 178),
        240: (248, 136, 222),
        241: (255, 216, 248),
        # 242..245: PAL_PULSE 2 — lanternas do cais e janelas quentes respirando
        242: (164, 96, 42),
        243: (224, 148, 62),
        244: (252, 208, 112),
        245: (255, 244, 196),
        # 246..249: PAL_PULSE 3 — propulsores de plasma da nave & nucleo holo
        246: (36, 148, 214),
        247: (78, 214, 248),
        248: (172, 248, 255),
        249: (252, 255, 255),
        # 250..255: destaques fixos dos sprites/nuvens/trafego
        250: (158, 148, 174),  # brilho sutil das nuvens de crepusculo
        251: (92, 92, 128),    # corpo das nuvens de crepusculo
        252: (218, 228, 242),  # fuselagem clara da nave
        253: (92, 108, 136),   # fuselagem sombra da nave
        254: (68, 228, 248),   # vidro ciano da cabine / farol trafego
        255: (126, 140, 172),  # vapor industrial / neblina leve
    }
    for k, rgb in reserved_day.items():
        rq, gq, bq, _ = rgb565_quantize(*rgb)
        day_rgb[k] = (rq, gq, bq)

    # Remapeamento inteligente em L0: pixels emissivos passam a usar os canais animados 220..245
    src_px = src.load()
    grid = [[1] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            idx = px_q[x, y] + 1
            r, g, b = src_px[x, y]
            # Zona da agua do porto (reflexos)
            if y >= 178 and b > 120 and g > 110 and r < 145:
                phase = (x // 4 + y) % 6
                grid[y][x] = 232 + phase
            # Dutos/neons cianos brilhantes na cidade
            elif b > 140 and g > 140 and r < 140 and (b - r > 45):
                phase = (x // 3 + y // 3) % 6
                grid[y][x] = 220 + phase
            # Luzes magenta / becons nos topos e reflexo magenta na agua
            elif r > 140 and b > 115 and g < r - 35 and g < b - 20:
                luma = (r + b) // 2
                grid[y][x] = 240 if luma > 185 else 238
            # Lanternas do cais e luzes ambar quentes
            elif r > 170 and g > 105 and b < 115 and (r - b > 65):
                if 152 <= y <= 184:
                    grid[y][x] = 244 if g > 155 else 242
                elif y < 152 and ((x // 5 + y // 5) % 3 == 0):
                    phase = (x // 4 + y // 4) % 6
                    grid[y][x] = 226 + phase
                else:
                    grid[y][x] = 243 if g > 145 else idx
            else:
                grid[y][x] = idx

    # Garante L0 RLE < 65535 B (ideal <= 54000 B) consolidando apenas transicoes suaves adjacentes se necessario
    def measure_rle(g_in: List[List[int]]) -> int:
        return sum(len(rle_encode_row(row)) for row in g_in)

    rle_len = measure_rle(grid)
    for thresh in (14, 24, 34, 46):
        if rle_len <= 52000:
            break
        for y in range(H):
            row = grid[y]
            for x in range(1, W):
                a, b_idx = row[x - 1], row[x]
                if a == b_idx or a >= 220 or b_idx >= 220:
                    continue
                ra, ga, ba = day_rgb[a]
                rb, gb, bb = day_rgb[b_idx]
                if abs(ra - rb) + abs(ga - gb) + abs(ba - bb) <= thresh:
                    row[x] = a
        rle_len = measure_rle(grid)

    print(f"L0 RLE apos quantizacao/consolidacao: {rle_len} B (limite uint16 rowOffs = 65535 B)")

    # Paleta noturna derivada: aprofunda ceu/rocha/arquitetura e intensifica emissivos!
    night_rgb: List[Tuple[int, int, int]] = [(0, 0, 0)] * 256
    for i in range(1, 220):
        r, g, b = day_rgb[i]
        luma = 0.299 * r + 0.587 * g + 0.114 * b
        # Mantem janelas/neons bem acesos de noite
        is_cyan_glow = (b > 125 and g > 125 and r < 140)
        is_warm_glow = (r > 175 and g > 125 and b < 130)
        if is_cyan_glow:
            nr, ng, nb = int(r * 0.8), min(255, int(g * 1.08)), min(255, int(b * 1.12))
        elif is_warm_glow:
            nr, ng, nb = min(255, int(r * 1.05)), min(255, int(g * 1.02)), int(b * 0.85)
        elif luma > 170:
            nr, ng, nb = int(r * 0.72), int(g * 0.76), min(255, int(b * 0.90 + 18))
        else:
            # Sombra noturna fria (indigo profundo)
            nr = int(r * 0.34 + 3)
            ng = int(g * 0.38 + 5)
            nb = min(255, int(b * 0.54 + 14))
        rq, gq, bq, _ = rgb565_quantize(nr, ng, nb)
        night_rgb[i] = (rq, gq, bq)

    for k in range(220, 250):
        r, g, b = day_rgb[k]
        nr = min(255, int(r * 1.08))
        ng = min(255, int(g * 1.08))
        nb = min(255, int(b * 1.10))
        rq, gq, bq, _ = rgb565_quantize(nr, ng, nb)
        night_rgb[k] = (rq, gq, bq)

    night_overrides = {
        250: (74, 82, 128),
        251: (44, 52, 92),
        252: (184, 200, 228),
        253: (68, 82, 114),
        254: (84, 242, 255),
        255: (82, 98, 134),
    }
    for k, rgb in night_overrides.items():
        rq, gq, bq, _ = rgb565_quantize(*rgb)
        night_rgb[k] = (rq, gq, bq)

    day_565 = [rgb565_quantize(*c)[3] for c in day_rgb]
    night_565 = [rgb565_quantize(*c)[3] for c in night_rgb]
    return grid, day_565, night_565, day_rgb


def build_clouds_layer() -> List[List[int]]:
    # L1: 240x28 (y=6..34) nuvens estilizadas em pixel art (base plana, puffs suaves)
    tw, th = 240, 28
    g = [[0] * tw for _ in range(th)]

    def put_puff(cx: int, cy: int, rx: int, ry: int, col: int):
        for dy in range(-ry, 1):  # base plana estilizada
            for dx in range(-rx, rx + 1):
                if (dx * dx) / float(rx * rx) + (dy * dy) / float(ry * ry) <= 1.0:
                    g[(cy + dy) % th][(cx + dx) % tw] = col

    clouds = [
        (134, 16, [(0, 0, 14, 4), (-8, -1, 8, 5), (7, -1, 9, 4)]),
        (216, 11, [(0, 0, 12, 3), (-6, -1, 6, 4), (6, 0, 7, 3)]),
        (46, 22, [(0, 0, 11, 3), (-5, 0, 6, 3), (5, -1, 6, 3)]),
    ]
    for bx, by, puffs in clouds:
        for ox, oy, rx, ry in puffs:
            put_puff(bx + ox, by + oy, rx, ry, 251)
        # Borda superior iluminada em 1 px
        for ox, oy, rx, ry in puffs:
            put_puff(bx + ox, by + oy - 1, max(3, rx - 3), max(2, ry - 2), 250)
        for ox, oy, rx, ry in puffs:
            put_puff(bx + ox, by + oy, rx, max(1, ry - 2), 251)
    return g


def build_traffic_upper() -> List[List[int]]:
    # L2: 240x16 (y=84..100) faixa de trafego aereo L->R
    tw, th = 240, 16
    g = [[0] * tw for _ in range(th)]
    ships = [(24, 3, 254, 222), (96, 10, 229, 227), (168, 5, 254, 221), (218, 12, 240, 238)]
    for x, y, head, tail in ships:
        for dx, col in ((0, tail), (1, tail), (2, 253), (3, 252), (4, head)):
            g[y][(x + dx) % tw] = col
        g[y + 1][(x + 3) % tw] = 253
    return g


def build_traffic_lower() -> List[List[int]]:
    # L3: 240x16 (y=110..126) faixa de trafego aereo R->L
    tw, th = 240, 16
    g = [[0] * tw for _ in range(th)]
    ships = [(40, 4, 229, 227), (126, 11, 254, 222), (195, 6, 240, 238)]
    for x, y, head, tail in ships:
        for dx, col in ((0, head), (1, 252), (2, 253), (3, tail), (4, tail), (5, tail)):
            g[y][(x + dx) % tw] = col
    return g


def build_water_glints() -> List[List[int]]:
    # L4: 240x28 (y=184..212) brilhos animados restritos a lamina d'agua aberta do porto
    tw, th = 240, 28
    g = [[0] * tw for _ in range(th)]
    rng = 0x9E3779B9
    for y in range(0, th, 2):
        # Fica entre os rochedos/ponte (x=40..194)
        for x in range(44, 194, 5):
            rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
            in_cyan_col = 132 <= x <= 186
            in_lantern_col = 96 <= x <= 146
            prob = 3 if in_cyan_col else (5 if in_lantern_col else 14)
            if rng % prob == 0:
                wlen = 2 + (rng % 3)
                col = (233 + ((x + y) % 4)) if in_cyan_col else (227 + (rng % 3))
                for dx in range(wlen):
                    if x + dx < 196:
                        g[y][x + dx] = col
    return g


def build_shuttle_frames() -> List[List[List[int]]]:
    # L5: sprite 44x24, 12 quadros, pairando sobre o deck da direita (x=148, y=116)
    sw, sh, nf = 44, 24, 12
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        bob = int(round(math.sin(2 * math.pi * f / nf) * 1.4))
        oy = 4 + bob

        def p(x: int, y: int, c: int):
            if 0 <= x < sw and 0 <= y < sh:
                fr[y][x] = c

        # Contorno sutil escuro + barbatana superior
        for x in range(13, 18):
            p(x, oy + 1, 253)
        p(16, oy, 240 if f % 6 < 3 else 238)  # farol piscante

        # Casco principal (perfil aerodinamico)
        for y in range(oy + 2, oy + 9):
            x_start = 11 if y >= oy + 4 else 13
            x_end = 33 - max(0, y - (oy + 3))
            for x in range(x_start, x_end):
                col = 252 if y <= oy + 4 else 253
                p(x, y, col)
        # Cabine de vidro ciano
        for x in range(23, 29):
            p(x, oy + 3, 254)
        for x in range(24, 30):
            p(x, oy + 4, 254)
        # Asa e faixa neon lateral
        for x in range(13, 27):
            p(x, oy + 6, 222)
        for x in range(15, 22):
            p(x, oy + 9, 253)

        # Jato de plasma traseiro + jatos VTOL
        flame = 4 + (f % 3)
        for dx in range(flame):
            c_pl = 249 if dx == 0 else (248 if dx < 2 else 247)
            p(10 - dx, oy + 5, c_pl)
            p(10 - dx, oy + 6, 246 if dx > 1 else c_pl)
        for dy in range(1, 3 + (f % 2)):
            p(16, oy + 9 + dy, 249 if dy == 1 else 247)
            p(24, oy + 8 + dy, 248 if dy == 1 else 246)
        frames.append(fr)
    return frames


def build_steam_frames() -> List[List[List[int]]]:
    # L6: sprite 20x28, 10 quadros, baforadas irregulares subindo da baia (x=118, y=132)
    sw, sh, nf = 20, 28, 10
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        for p_idx in range(4):
            prog = ((f + p_idx * 2.5) % nf) / float(nf)
            py = int(round(sh - 3 - prog * (sh - 6)))
            px = int(round(10 + math.sin(prog * math.pi * 2 + p_idx) * 2.5))
            col = 255 if prog < 0.6 else 251
            # Formato organico irregular (cruz + cantos alternados)
            offsets = [(0, 0), (-1, 0), (1, 0), (0, -1), (0, 1)]
            if prog > 0.25 and prog < 0.8:
                offsets.extend([(-2 if (f + p_idx) % 2 == 0 else 2, 0), (1, -1)])
            for dx, dy in offsets:
                xx, yy = px + dx, py + dy
                if 0 <= xx < sw and 0 <= yy < sh:
                    fr[yy][xx] = col
        frames.append(fr)
    return frames


def build_holo_beacon_frames() -> List[List[List[int]]]:
    # L7: sprite 22x26, 10 quadros, projecao holografica coroando a torre principal (x=173, y=2)
    sw, sh, nf = 22, 26, 10
    cx, cy = 11, 12
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        ang0 = 2 * math.pi * f / nf
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                fr[cy + dy][cx + dx] = 249 if (dx == 0 and dy == 0) else 223
        for y in range(cy + 2, sh):
            if (y + f) % 2 == 0:
                fr[y][cx] = 222
        for k in range(16):
            a = ang0 + (2 * math.pi * k) / 16.0
            rx = int(round(cx + math.cos(a) * 8.0))
            ry = int(round(cy + math.sin(a) * 3.0 - math.cos(a) * 2.2))
            if 0 <= rx < sw and 0 <= ry < sh:
                fr[ry][rx] = 240 if (k % 4 == 0) else (223 if math.sin(a) > 0 else 221)
        frames.append(fr)
    return frames


def write_pxs(path: Path) -> dict:
    grid, day_565, night_565, _ = build_base_layer_and_palettes()
    clouds = build_clouds_layer()
    tr_up = build_traffic_upper()
    tr_dn = build_traffic_lower()
    glints = build_water_glints()
    shuttle = build_shuttle_frames()
    steam = build_steam_frames()
    holo = build_holo_beacon_frames()

    pal_bytes = bytearray()
    for arr in (day_565, night_565):
        for v in arr:
            pal_bytes += struct.pack("<H", v)

    # 6 canais de animacao de paleta (3 PAL_CYCLE + 3 PAL_PULSE)
    pal_ops = [
        (1, 220, 6, 900, 1),    # dutos cianos
        (1, 226, 6, 1100, 1),   # luzes ambar sequenciais
        (1, 232, 6, 1400, 1),   # reflexos agua do porto
        (2, 238, 4, 1800, 1),   # balizas magenta
        (2, 242, 4, 2400, 1),   # lanternas do cais
        (2, 246, 4, 1200, 2),   # plasma dos propulsores / holo
    ]
    pal_ops_bytes = bytearray()
    for op, st, cnt, per, param in pal_ops:
        pal_ops_bytes += struct.pack("<BBBHB", op, st, cnt, per, param)

    l0_offs, l0_blob = encode_grid_rle(grid)
    l1_offs, l1_blob = encode_grid_rle(clouds)
    l2_offs, l2_blob = encode_grid_rle(tr_up)
    l3_offs, l3_blob = encode_grid_rle(tr_dn)
    l4_offs, l4_blob = encode_grid_rle(glints)
    l5_blob = encode_sprite_rle(shuttle)
    l6_blob = encode_sprite_rle(steam)
    l7_blob = encode_sprite_rle(holo)

    layers_meta = [
        (0,   0,   0, W,   H,  0,       0,  0, l0_offs + l0_blob),
        (1,   0,   6, 240, 28, 10 * 256, 0, 0, l1_offs + l1_blob),
        (1,   0,  84, 240, 16, 30 * 256, 0, 0, l2_offs + l2_blob),
        (1,   0, 110, 240, 16, -20 * 256, 0, 0, l3_offs + l3_blob),
        (1,   0, 184, 240, 28, -10 * 256, 0, 0, l4_offs + l4_blob),
        (2, 148, 116,  44, 24,  0,       0, 10, l5_blob),
        (2, 118, 132,  20, 28,  0,       0, 8, l6_blob),
        (2, 173,   2,  22, 26,  0,       0, 10, l7_blob),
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

    # palColors == 256 e codificado como 0 no campo uint8 hdr[15]
    header = struct.pack(
        hdr_fmt,
        b"PXS1", 1, 0, W, H, SCALE, FPS, 2, 0,
        len(pal_ops), len(layers_meta),
        b"cidadela-neon", b"Cidadela Neon",
    )
    pxs_bytes = header + pal_bytes + pal_ops_bytes + layer_descs + data_blob
    cache_sum = sum(layer_sizes[1:])
    assert len(l0_blob) < 65535, f"L0 blob {len(l0_blob)} >= 65535"
    assert cache_sum <= 5500, f"Cache das camadas {cache_sum} > 5500 B"
    assert len(pxs_bytes) <= 131072, f"Arquivo {len(pxs_bytes)} > 128 KB"

    path.write_bytes(pxs_bytes)
    return {
        "total_bytes": len(pxs_bytes),
        "cache_bytes": cache_sum,
        "l0_bytes": layer_sizes[0],
        "clouds_bytes": layer_sizes[1],
        "traffic_bytes": layer_sizes[2] + layer_sizes[3],
        "water_bytes": layer_sizes[4],
        "sprites_bytes": layer_sizes[5] + layer_sizes[6] + layer_sizes[7],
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
    m = (px_whole + px_frac) % dim
    return m


def _spr_frame(nf: int, fps: int, ms: int) -> int:
    if nf <= 1 or not fps:
        return 0
    sec = ms // 1000
    rem = ms % 1000
    return ((sec % nf) * (fps % nf) + (rem * fps) // 1000) % nf


def decode_pxs_and_render(pxs_path: Path, pal_idx: int, frame_idx: int, layer_mask: int = 0xFF) -> Image.Image:
    raw = pxs_path.read_bytes()
    hdr_fmt = "<4sHHHHBBBBBB24s32s"
    hdr_size = struct.calcsize(hdr_fmt)
    _, _, _, w, h, scale, _, pal_count, pal_colors_u8, n_ops, n_layers, _, _ = struct.unpack(hdr_fmt, raw[:hdr_size])
    pal_colors = pal_colors_u8 if pal_colors_u8 else 256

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

    lut_rgb = []
    for i, v in enumerate(active_565):
        if i == 0:
            lut_rgb.append((14, 18, 28))
        else:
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
                    ty = (y - sly - oy) % th
                    srow = rows[ty]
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
        if scale == 1:
            for x in range(w):
                px_out[x, y] = row_rgb[x]
        else:
            for sy in range(scale):
                yy = y * scale + sy
                for x in range(w):
                    rgb = row_rgb[x]
                    xx0 = x * scale
                    for sx in range(scale):
                        px_out[xx0 + sx, yy] = rgb
    return img


def make_gif(frames: List[Image.Image], out_path: Path):
    q_frames = [f.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE) for f in frames]
    q_frames[0].save(
        out_path, save_all=True, append_images=q_frames[1:],
        duration=FRAME_MS, loop=0, optimize=True, disposal=2,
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
        d.text((tx + ox, ty + oy), "14:25", font=font_big, fill=(10, 14, 28))
        d.text((tx + ox, ty + 41 + oy), "QUA 02 DEZ  |  23°", font=font_small, fill=(10, 14, 28))
    d.text((tx, ty), "14:25", font=font_big, fill=(252, 254, 255))
    d.text((tx, ty + 41), "QUA 02 DEZ  |  23°", font=font_small, fill=(214, 244, 255))
    return out


def build_layers_sheet(pxs_path: Path, report: dict, out_path: Path):
    l0 = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b00000001)
    scroll_only = decode_pxs_and_render(pxs_path, 0, 10, layer_mask=0b00011110)
    sprites_only = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b11100000)
    day_full = decode_pxs_and_render(pxs_path, 0, 14, layer_mask=0xFF)
    night_full = decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0xFF)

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

    d.text((pad, 14), "pxscene (PXS1) — Cena 3: 'Cidadela Neon' (Stress-Test 240×240 @ 1×)", font=font_title, fill=(240, 246, 255))
    d.text(
        (pad, 42),
        f"Arquivo: {report['total_bytes']} B ({report['total_bytes']/1024:.1f} KB) | 256 cores RGB565 | 6 canais de paleta | 8 camadas | cache RAM: {report['cache_bytes']} B",
        font=font_sub,
        fill=(146, 210, 224),
    )

    cards = [
        (l0, "L0: Cidade + Porto (240×240)", f"{report['l0_bytes']} B RLE + 3× CYCLE + 2× PULSE"),
        (scroll_only, "L1..L4: 4 Camadas SCROLL", f"Nuvens + 2 vias de trafego + agua ({report['clouds_bytes']+report['traffic_bytes']+report['water_bytes']} B)"),
        (sprites_only, "L5..L7: 3 Sprites Multi-Quadro", f"Nave 12q + vapor 10q + holo 10q ({report['sprites_bytes']} B)"),
        (day_full, "Composição Final — Dia", "8 camadas + 6 canais de paleta simultâneos"),
        (night_full, "Composição Final — Noite", "Mesma cena, paleta noturna (+512 B)"),
        (overlay_clock_hud(day_full), "Com HUD Relógio SmallTV", "14:25 + data + clima sobre o céu calmo"),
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
    pxs_path = OUT_DIR / "cidadela-neon.pxs"
    report = write_pxs(pxs_path)
    print("=== Relatorio PXS1 (cidadela-neon.pxs) ===")
    for k, v in report.items():
        print(f"  {k:16s}: {v:6d} B")

    day_frames = [decode_pxs_and_render(pxs_path, 0, f) for f in range(TOTAL_FRAMES)]
    night_frames = [decode_pxs_and_render(pxs_path, 1, f) for f in range(TOTAL_FRAMES)]
    make_gif(day_frames, OUT_DIR / "cidadela-dia.gif")
    make_gif(night_frames, OUT_DIR / "cidadela-noite.gif")
    overlay_clock_hud(day_frames[14]).save(OUT_DIR / "cidadela-relogio.png")
    build_layers_sheet(pxs_path, report, OUT_DIR / "cidadela-camadas.png")
    print("Gerado com sucesso em:", OUT_DIR)


if __name__ == "__main__":
    main()
