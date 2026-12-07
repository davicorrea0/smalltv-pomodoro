#!/usr/bin/env python3
"""
Cena 4 do motor pxscene (PXS1 / .pxs): "Jardim na Chuva"
Patio de templo japones e lago de carpas em 120x120 -> 240x240 (2x), 256 cores RGB565,
paletas Dia + Noite, 5 canais de animacao de paleta e 6 camadas (chuva diagonal continua,
reflexos no lago, lanterna balancando, respingos na agua e vagalumes que acendem a noite).

Gera em pesquisas/pxscene-demo/:
  - jardim-chuva.pxs
  - jardim-dia.gif
  - jardim-noite.gif
  - jardim-relogio.png
  - jardim-camadas.png
"""

from __future__ import annotations

import math
import os
import struct
from pathlib import Path
from typing import Dict, List, Tuple

from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent
RAW_MASTER = OUT_DIR / "jardim_base_raw.png"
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


def build_base_and_palettes() -> Tuple[List[List[int]], List[int], List[int]]:
    if not RAW_MASTER.exists():
        raise FileNotFoundError(f"Master nao encontrada: {RAW_MASTER}")

    src = Image.open(RAW_MASTER).convert("RGB").resize((W, H), Image.Resampling.LANCZOS)
    q_img = src.quantize(colors=219, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    raw_pal = q_img.getpalette()[:219 * 3]
    px_q = q_img.load()

    day_rgb: List[Tuple[int, int, int]] = [(0, 0, 0)] * 256
    for idx in range(219):
        rq, gq, bq, _ = rgb565_quantize(raw_pal[idx * 3], raw_pal[idx * 3 + 1], raw_pal[idx * 3 + 2])
        day_rgb[idx + 1] = (rq, gq, bq)

    # Slots animados e de destaque 220..255
    reserved_day: Dict[int, Tuple[int, int, int]] = {
        # 220..225: PAL_CYCLE 1 — reflexos ambar/ouro ondulantes na agua do lago
        220: (96, 62, 46),
        221: (162, 102, 52),
        222: (226, 152, 68),
        223: (252, 206, 114),
        224: (212, 138, 62),
        225: (128, 82, 48),
        # 226..231: PAL_CYCLE 2 — brilho azul-prata nas bordas de pedra/beiral molhado
        226: (64, 88, 122),
        227: (94, 124, 158),
        228: (146, 178, 208),
        229: (198, 224, 242),
        230: (132, 162, 194),
        231: (78, 106, 140),
        # 232..235: PAL_PULSE 1 — lanterna pendurada em papel arroz (respirando)
        232: (196, 112, 44),
        233: (238, 158, 64),
        234: (254, 212, 114),
        235: (255, 246, 196),
        # 236..239: PAL_PULSE 2 — vagalumes (suaves no crepusculo, brilham verde-ouro a noite!)
        236: (108, 142, 124),
        237: (144, 186, 146),
        238: (194, 226, 164),
        239: (234, 246, 196),
        # 240..243: PAL_PULSE 3 — janela shoji aconchegante e lanterna de pedra
        240: (178, 108, 48),
        241: (228, 154, 68),
        242: (252, 202, 108),
        243: (255, 236, 168),
        # 244..255: gotas de chuva, respingos e detalhes da lanterna
        244: (136, 158, 194),  # risco de chuva medio
        245: (184, 206, 234),  # risco de chuva claro / respingo topo
        246: (106, 128, 164),  # anel do respingo medio
        247: (74, 44, 30),     # tampa/base madeira da lanterna pendurada
    }
    for k, rgb in reserved_day.items():
        day_rgb[k] = rgb565_quantize(*rgb)[:3]

    src_px = src.load()
    grid = [[1] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            r, g, b = src_px[x, y]
            idx = px_q[x, y] + 1
            # Suaviza a lanterna pendurada na arte original (x=58..66, y=45..55) substituindo pelo ceu vizinho,
            # para o sprite L3 balancar perfeitamente sem duplicacao
            if 58 <= x <= 66 and 45 <= y <= 55:
                grid[y][x] = px_q[52, y] + 1
                continue
            # Reflexos quentes na agua (y >= 92, tons ambar) -> PAL_CYCLE 220..225
            if y >= 92 and r > 145 and g > 85 and b < 110 and (r - b > 50):
                grid[y][x] = 220 + ((x + y) % 6)
            # Janela shoji e lanterna de pedra -> PAL_PULSE 240..243
            elif 42 <= y <= 84 and x >= 72 and r > 175 and g > 110 and b < 115 and (r - b > 65):
                luma = (r + g) // 2
                grid[y][x] = 242 if luma > 205 else (241 if luma > 165 else 240)
            else:
                grid[y][x] = idx

    # Paleta noturna: chuva profunda sob indigo escuro + vagalumes/lanternas acesos forte!
    night_rgb: List[Tuple[int, int, int]] = [(0, 0, 0)] * 256
    for i in range(1, 220):
        r, g, b = day_rgb[i]
        luma = 0.299 * r + 0.587 * g + 0.114 * b
        is_warm = (r > 165 and g > 100 and b < 120 and (r - b > 55))
        if is_warm:
            nr = min(255, int(r * 1.08))
            ng = min(255, int(g * 1.04))
            nb = int(b * 0.78)
        elif luma > 150:
            nr, ng, nb = int(r * 0.55), int(g * 0.62), min(255, int(b * 0.78))
        else:
            nr = int(r * 0.34 + 3)
            ng = int(g * 0.40 + 5)
            nb = min(255, int(b * 0.58 + 12))
        night_rgb[i] = rgb565_quantize(nr, ng, nb)[:3]

    for k in range(220, 226):
        r, g, b = day_rgb[k]
        night_rgb[k] = rgb565_quantize(min(255, int(r * 1.12)), min(255, int(g * 1.1)), int(b * 0.85))[:3]
    for k in range(226, 232):
        r, g, b = day_rgb[k]
        night_rgb[k] = rgb565_quantize(int(r * 0.65), int(g * 0.78), min(255, int(b * 0.96)))[:3]
    for k in range(232, 236):
        r, g, b = day_rgb[k]
        night_rgb[k] = rgb565_quantize(min(255, r + 16), min(255, g + 12), b)[:3]
    # Vagalumes explodem de brilho a noite!
    night_fireflies = {
        236: (118, 198, 52),
        237: (176, 242, 74),
        238: (234, 255, 134),
        239: (255, 255, 212),
        244: (82, 114, 168),
        245: (138, 174, 224),
        246: (64, 92, 144),
        247: (42, 24, 18),
    }
    for k in range(240, 244):
        r, g, b = day_rgb[k]
        night_rgb[k] = rgb565_quantize(min(255, int(r * 1.10)), min(255, int(g * 1.06)), int(b * 0.8))[:3]
    for k, rgb in night_fireflies.items():
        night_rgb[k] = rgb565_quantize(*rgb)[:3]

    day_565 = [rgb565_quantize(*c)[3] for c in day_rgb]
    night_565 = [rgb565_quantize(*c)[3] for c in night_rgb]
    return grid, day_565, night_565


def build_rain_layer() -> List[List[int]]:
    # L1: 120x120 esparso, vx=-10*256 (-1 px/q), vy=30*256 (+3 px/q)
    g = [[0] * W for _ in range(H)]
    rng = 0x5A17C0DE
    for _ in range(28):
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        x0 = rng % W
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        y0 = rng % H
        length = 3 + (rng % 2)
        for s in range(length):
            yy = (y0 + s) % H
            xx = (x0 - (s // 2)) % W
            g[yy][xx] = 245 if s == 0 else 244
    return g


def build_pond_ripples_layer() -> List[List[int]]:
    # L2: 120x26 @ y=94, scroll lento horizontal +10 px/s
    tw, th = W, 26
    g = [[0] * tw for _ in range(th)]
    rng = 0x71AB92C1
    for y in range(2, th - 2, 3):
        for x in range(8, 86, 6):
            rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
            if rng % 3 == 0:
                col = (221 + (rng % 4)) if x >= 44 else (227 + (rng % 3))
                g[y][x] = col
                if x + 1 < 92:
                    g[y][x + 1] = col
    return g


def build_hanging_lantern_frames() -> List[List[List[int]]]:
    # L3: lanterna pendurada balancando suavemente em x=56, y=43 (12x16, 12 quadros @ 8 fps)
    sw, sh, nf = 12, 16, 12
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        sway = int(round(math.sin(2 * math.pi * f / nf) * 1.1))
        cx = 6 + sway
        # Corda no topo
        fr[0][6] = 247
        fr[1][(6 + cx) // 2] = 247
        # Tampa superior
        for dx in (-2, -1, 0, 1, 2):
            fr[2][cx + dx] = 247
        # Corpo de papel de arroz brilhando (4 linhas)
        for dy in range(3, 9):
            hw = 2 if dy in (3, 8) else 3
            for dx in range(-hw, hw + 1):
                if abs(dx) <= 1 and 4 <= dy <= 7:
                    col = 235 if dy in (5, 6) and dx == 0 else 234
                elif abs(dx) == hw:
                    col = 232
                else:
                    col = 233
                fr[dy][cx + dx] = col
        # Base de madeira
        for dx in (-2, -1, 0, 1, 2):
            fr[9][cx + dx] = 247
        fr[10][cx] = 247
        frames.append(fr)
    return frames


def build_pond_splash_frames() -> List[List[List[int]]]:
    # L4: 28x12 @ x=16, y=102, 10 quadros @ 8 fps — aneis de gota caindo no lago
    sw, sh, nf = 28, 12, 10
    drops = [(6, 5, 0), (20, 7, 5)]
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        for dx0, dy0, phase in drops:
            age = (f - phase) % nf
            if age == 0:
                if dy0 - 2 >= 0: fr[dy0 - 2][dx0] = 245
                fr[dy0][dx0] = 245
            elif age <= 5:
                rx = age + 1
                ry = max(1, age // 2)
                col = 245 if age <= 2 else 246
                for ang_i in range(16):
                    a = 2 * math.pi * ang_i / 16.0
                    px = int(round(dx0 + math.cos(a) * rx))
                    py = int(round(dy0 + math.sin(a) * ry))
                    if 0 <= px < sw and 0 <= py < sh:
                        fr[py][px] = col
        frames.append(fr)
    return frames


def build_firefly_frames() -> List[List[List[int]]]:
    # L5: 36x26 @ x=14, y=62, 12 quadros @ 6 fps — vagalumes vagando pelos arbustos
    sw, sh, nf = 36, 26, 12
    bugs = [(8, 14, 4, 2, 0), (19, 8, 5, 3, 4), (28, 17, 4, 2, 8)]
    frames = []
    for f in range(nf):
        fr = [[0] * sw for _ in range(sh)]
        for bx, by, ax, ay, ph in bugs:
            t = 2 * math.pi * ((f + ph) % nf) / float(nf)
            px = int(round(bx + math.sin(t) * ax))
            py = int(round(by + math.cos(t * 2) * ay))
            pulse = (f + ph) % 6
            core = 239 if pulse in (1, 2, 3) else 238
            halo = 237 if pulse in (1, 2, 3) else 236
            if 1 <= px < sw - 1 and 1 <= py < sh - 1:
                fr[py][px] = core
                if pulse in (1, 2, 3):
                    fr[py][px - 1] = halo
                    fr[py][px + 1] = halo
        frames.append(fr)
    return frames


def write_pxs(path: Path) -> dict:
    grid, day_565, night_565 = build_base_and_palettes()
    rain = build_rain_layer()
    ripples = build_pond_ripples_layer()
    lantern = build_hanging_lantern_frames()
    splash = build_pond_splash_frames()
    fireflies = build_firefly_frames()

    pal_bytes = bytearray()
    for arr in (day_565, night_565):
        for v in arr:
            pal_bytes += struct.pack("<H", v)

    pal_ops = [
        (1, 220, 6, 1000, 1),   # reflexos ambar na agua
        (1, 226, 6, 1300, 1),   # reflexos frios na pedra/agua
        (2, 232, 4, 1900, 1),   # respiracao lanterna pendurada
        (2, 236, 4, 1500, 2),   # pulso vagalumes
        (2, 240, 4, 2500, 1),   # janela shoji + lanterna de pedra
    ]
    pal_ops_bytes = bytearray()
    for op, st, cnt, per, param in pal_ops:
        pal_ops_bytes += struct.pack("<BBBHB", op, st, cnt, per, param)

    o0, b0 = encode_grid_rle(grid)
    o1, b1 = encode_grid_rle(rain)
    o2, b2 = encode_grid_rle(ripples)
    b3 = encode_sprite_rle(lantern)
    b4 = encode_sprite_rle(splash)
    b5 = encode_sprite_rle(fireflies)

    layers_meta = [
        (0,  0,   0, W,  H,   0,       0,       0, o0 + b0),
        (1,  0,   0, W,  H, -10 * 256, 30 * 256, 0, o1 + b1),
        (1,  0,  94, W, 26,  10 * 256,  0,       0, o2 + b2),
        (2, 56,  43, 12, 16,  0,       0,       8, b3),
        (2, 16, 102, 28, 12,  0,       0,       8, b4),
        (2, 14,  62, 36, 26,  0,       0,       6, b5),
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
        b"PXS1", 1, 0, W, H, SCALE, FPS, 2, 0,
        len(pal_ops), len(layers_meta),
        b"jardim-chuva", b"Jardim na Chuva",
    )
    pxs = header + pal_bytes + pal_ops_bytes + layer_descs + data_blob
    cache_used = sum(sizes[1:])
    assert cache_used <= 4600, f"Cache {cache_used} > 4600 B"
    path.write_bytes(pxs)
    return {
        "total_bytes": len(pxs),
        "cache_bytes": cache_used,
        "l0_bytes": sizes[0],
        "rain_bytes": sizes[1] + sizes[2],
        "sprites_bytes": sizes[3] + sizes[4] + sizes[5],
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
    q_frames = [f.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE) for f in frames]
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
    l0 = decode_pxs_and_render(pxs_path, 0, 0, layer_mask=0b000001)
    l_rain = decode_pxs_and_render(pxs_path, 0, 12, layer_mask=0b000110)
    l_spr = decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0b111000)
    day_full = decode_pxs_and_render(pxs_path, 0, 14, layer_mask=0x3F)
    night_full = decode_pxs_and_render(pxs_path, 1, 14, layer_mask=0x3F)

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

    d.text((pad, 14), "pxscene (PXS1) — Cena 4: 'Jardim na Chuva' (Santuário e Carpas)", font=font_title, fill=(240, 246, 255))
    d.text(
        (pad, 42),
        f"Arquivo: {report['total_bytes']} B ({report['total_bytes']/1024:.1f} KB) | 120×120 @ 2× | 256 cores | 6 camadas | Cache RAM: {report['cache_bytes']} B",
        font=font_sub,
        fill=(146, 210, 224),
    )

    cards = [
        (l0, "L0: Pátio + Lago (120×120)", f"{report['l0_bytes']} B RLE + reflexos e shoji"),
        (l_rain, "L1..L2: Chuva + Ondas (SCROLL)", f"Diagonal (-1,+3)/q + lago ({report['rain_bytes']} B)"),
        (l_spr, "L3..L5: Lanterna + Gotas + Vagalumes", f"Sprites animados ({report['sprites_bytes']} B)"),
        (day_full, "Composição Final — Crepúsculo", "Chuva contínua + lanterna suave"),
        (night_full, "Composição Final — Noite", "Vagalumes verde-ouro acendem (+512 B)"),
        (overlay_clock_hud(night_full), "Com HUD Relógio SmallTV", "14:25 + data + clima no céu calmo"),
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
    pxs_path = OUT_DIR / "jardim-chuva.pxs"
    report = write_pxs(pxs_path)
    print("=== Relatorio PXS1 (jardim-chuva.pxs) ===")
    for k, v in report.items():
        print(f"  {k:16s}: {v:6d} B")

    day_frames = [decode_pxs_and_render(pxs_path, 0, f) for f in range(TOTAL_FRAMES)]
    night_frames = [decode_pxs_and_render(pxs_path, 1, f) for f in range(TOTAL_FRAMES)]
    make_gif(day_frames, OUT_DIR / "jardim-dia.gif")
    make_gif(night_frames, OUT_DIR / "jardim-noite.gif")
    overlay_clock_hud(night_frames[14]).save(OUT_DIR / "jardim-relogio.png")
    build_layers_sheet(pxs_path, report, OUT_DIR / "jardim-camadas.png")
    print("Gerado com sucesso em:", OUT_DIR)


if __name__ == "__main__":
    main()
