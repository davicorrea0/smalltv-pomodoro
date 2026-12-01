#!/usr/bin/env python3
"""GIFs do Tomatinho animado no mostrador Tomate e a folha dos quadros novos.

Entrada: sim/out/tomate_anim/<estado>_NN.raw (RGB565, 240x240), gravados pelo simulador (checkTomateAnim em
sim.cpp, que o sim/build.sh roda), um a cada 100 ms. Os quadros saem do firmware de verdade.
Saída em sim/out/tomate-animado/ (fora do git): <estado>.gif (1x), <estado>-3x.gif (3x, pixels nítidos) e quadros.png
(todos os quadros de assets/tomate_anim_*.txt em escala 6, um estado por linha).

Uso (depois do sim/build.sh): python3 sim/gif_tomate_anim.py   (precisa do Pillow)
"""
import glob
import os
import re

from PIL import Image, ImageDraw

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.join(AQUI, "..")
ENTRADA = os.path.join(AQUI, "out", "tomate_anim")
SAIDA = os.path.join(AQUI, "out", "tomate-animado")  # fora do git: as prévias vão no corpo do PR
ESTADOS = ["dia", "noite", "meta", "chuva", "chuva_chegando", "neve", "calor"]


def rgb565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def le_raw(caminho):
    d = open(caminho, "rb").read()
    px = [rgb565(d[i] | d[i + 1] << 8) for i in range(0, len(d), 2)]
    im = Image.new("RGB", (240, 240))
    im.putdata(px)
    return im


def gif(quadros, caminho, escala):
    qs = [q.resize((240 * escala, 240 * escala), Image.NEAREST) if escala > 1 else q for q in quadros]
    # quadros iguais em seguida viram um só, mais longo (o Pillow soma as durações)
    qs[0].save(caminho, save_all=True, append_images=qs[1:], duration=100, loop=0, optimize=False, disposal=1)


def sprite(caminho):
    """Quadros de um assets/*.txt como listas de linhas e a tabela caractere -> cor."""
    cores, quadros, cur = {}, [], None
    for raw in open(caminho, encoding="utf-8"):
        l = re.sub(r"\s+#\s.*$", "", raw).strip()
        if not l or l.startswith("#"):
            continue
        m = re.match(r"^paleta\s+(\S+)$", l)
        if m:
            for pl in open(os.path.join(RAIZ, "assets", "paletas", m.group(1) + ".txt"), encoding="utf-8"):
                pm = re.match(r"^cor\s+(\S)\s+#([0-9a-fA-F]{6})", pl.strip())
                if pm:
                    cores[pm.group(1)] = "#" + pm.group(2)
            continue
        m = re.match(r"^cor\s+(\S)\s+#([0-9a-fA-F]{6})$", l)
        if m:
            cores[m.group(1)] = "#" + m.group(2)
            continue
        if l.startswith("ms ") or l.startswith("fundo "):
            continue
        if l == "quadro":
            cur = []
            quadros.append(cur)
            continue
        if cur is None:
            cur = []
            quadros.append(cur)
        cur.append(l)
    return quadros, cores


def folha():
    S, M = 6, 12
    nomes = ["dia", "noite", "meta", "chuva", "frio", "calor"]
    dados = [(n, *sprite(os.path.join(RAIZ, "assets", f"tomate_anim_{n}.txt"))) for n in nomes]
    cw = max(len(q[0]) for _, qs, _ in dados for q in qs) * S + M
    ch = max(len(q) for _, qs, _ in dados for q in qs) * S + M + 14
    cols = max(len(qs) for _, qs, _ in dados)
    im = Image.new("RGB", (70 + cols * cw + M, len(dados) * ch + M), "#1d1d22")
    d = ImageDraw.Draw(im)
    for j, (nome, qs, cores) in enumerate(dados):
        y0 = M + j * ch
        d.text((M, y0 + ch // 2 - 10), nome, fill="#f2efe6")
        for i, q in enumerate(qs):
            x0 = 70 + i * cw
            d.rectangle([x0, y0, x0 + cw - M, y0 + ch - M - 14], fill="#2a2a31")
            for yy, linha in enumerate(q):
                for xx, c in enumerate(linha):
                    if c != ".":
                        d.rectangle([x0 + xx * S, y0 + yy * S, x0 + xx * S + S - 1, y0 + yy * S + S - 1], fill=cores[c])
            d.text((x0, y0 + ch - M - 12), f"quadro {i}" + (" (original)" if i == 0 else ""), fill="#8a8a82")
    im.save(os.path.join(SAIDA, "quadros.png"))


def main():
    os.makedirs(SAIDA, exist_ok=True)
    for e in ESTADOS:
        arqs = sorted(glob.glob(os.path.join(ENTRADA, f"{e}_[0-9][0-9].raw")))
        assert arqs, f"sem quadros de {e}: rode o sim/build.sh antes"
        quadros = [le_raw(a) for a in arqs]
        gif(quadros, os.path.join(SAIDA, f"{e}.gif"), 1)
        gif(quadros, os.path.join(SAIDA, f"{e}-3x.gif"), 3)
        print(f"{e}: {len(quadros)} quadros")
    folha()
    for f in sorted(os.listdir(SAIDA)):
        print(f"sim/out/tomate-animado/{f}: {os.path.getsize(os.path.join(SAIDA, f))} B")


if __name__ == "__main__":
    main()
