#!/usr/bin/env python3
"""Texto -> sprite: desenha um rótulo com uma fonte pixel BDF e devolve sprites e camadas para um pacote (.json).

Serve para letras que a fonte do relógio não tem (chinês, japonês, coreano...) sem mudar o firmware: o rótulo vira
um ou mais sprites de uma cor, com transparência. Limites do pacote: cada sprite tem até 32 px de largura, então um
rótulo maior é dividido em pedaços (no limite dos caracteres); são até 12 sprites por pacote e o mesmo pedaço é
reaproveitado. Texto fixo: os valores do relógio ({HH}, {DD}, {FOCOS}...) continuam em camadas "text".

A fonte não vem no repositório. Use uma fonte pixel de licença livre em BDF, por exemplo a Fusion Pixel 12px
(OFL-1.1, https://github.com/TakWolf/fusion-pixel-font), e dê o crédito no README do pacote.

Uso (imprime o trecho JSON para colar em "sprites" e "layers"):
  python -I sim/texto_sprite.py --fonte fusion-pixel-12px-monospaced-zh_hans.bdf --texto 今日专注 \
      --cor "#8e8e93" --x 120 --y 160 --size 2 --align center --nome foco
"""
import argparse
import json
import sys

LARGURA_MAX = 32  # sprite: até 32x32 (docs/PACOTES.md, "Sprites")


def ler_bdf(caminho):
    """Lê um BDF: devolve (ascent, descent, {codepoint: (avanço, w, h, xoff, yoff, linhas de bits)})."""
    glifos, ascent, descent = {}, None, None
    with open(caminho, encoding='latin-1') as f:
        linhas = iter(f.read().splitlines())
    for ln in linhas:
        if ln.startswith('FONT_ASCENT '):
            ascent = int(ln.split()[1])
        elif ln.startswith('FONT_DESCENT '):
            descent = int(ln.split()[1])
        elif ln.startswith('STARTCHAR'):
            cp, avanco, bbx, bits = None, 0, (0, 0, 0, 0), []
            for ln in linhas:
                if ln.startswith('ENCODING '):
                    cp = int(ln.split()[1])
                elif ln.startswith('DWIDTH '):
                    avanco = int(ln.split()[1])
                elif ln.startswith('BBX '):
                    bbx = tuple(int(v) for v in ln.split()[1:5])
                elif ln == 'BITMAP':
                    for ln in linhas:
                        if ln == 'ENDCHAR':
                            break
                        n = len(ln) * 4
                        bits.append([(int(ln, 16) >> (n - 1 - i)) & 1 for i in range(bbx[0])])
                    break
            if cp is not None and cp >= 0:
                glifos[cp] = (avanco,) + bbx + (bits,)
    if ascent is None or descent is None:
        raise ValueError('BDF sem FONT_ASCENT/FONT_DESCENT: ' + caminho)
    return ascent, descent, glifos


def desenhar(fonte, texto):
    """Desenha o texto numa grade de 0/1 com a altura da linha da fonte; devolve (grade, [x inicial de cada caractere])."""
    ascent, descent, glifos = fonte
    faltam = sorted({c for c in texto if ord(c) not in glifos})
    if faltam:
        raise ValueError('a fonte não tem: ' + ' '.join('%s (U+%04X)' % (c, ord(c)) for c in faltam))
    alt = ascent + descent
    largura = sum(glifos[ord(c)][0] for c in texto)
    grade = [[0] * largura for _ in range(alt)]
    x, inicios = 0, []
    for c in texto:
        avanco, w, h, xoff, yoff, bits = glifos[ord(c)]
        inicios.append(x)
        topo = ascent - (yoff + h)
        for j, linha in enumerate(bits):
            for i, b in enumerate(linha):
                gx, gy = x + xoff + i, topo + j
                if b and 0 <= gy < alt and 0 <= gx < largura:
                    grade[gy][gx] = 1
        x += avanco
    return grade, inicios


def pedacos(texto, inicios, largura):
    """Divide o texto em pedaços de até LARGURA_MAX px, sempre no limite de um caractere."""
    fins = inicios[1:] + [largura]
    out, ini = [], 0
    for k in range(1, len(texto) + 1):
        if k == len(texto) or fins[k] - inicios[ini] > LARGURA_MAX:
            if fins[k - 1] - inicios[ini] > LARGURA_MAX:
                raise ValueError('o caractere %r passa de %d px' % (texto[ini], LARGURA_MAX))
            out.append((ini, k))
            ini = k
    return out


def rotulo(fonte, texto, cor, x, y, size=1, align='left', nome='txt', sprites=None, when=None):
    """Sprites e camadas de um rótulo. `x`/`y` como numa camada "text" (o x é o ponto de alinhamento; o y é o topo
    da linha da fonte). Pedaços repetidos (mesmo texto e cor) reaproveitam o sprite que já está em `sprites`."""
    if not texto:
        raise ValueError('texto vazio')
    if not (cor.startswith('#') and len(cor) == 7):
        raise ValueError('cor em "#rrggbb" (a paleta do sprite não aceita "accent")')
    sprites = {} if sprites is None else sprites
    grade, inicios = desenhar(fonte, texto)
    largura = len(grade[0])
    # tinta de verdade: corta colunas vazias no fim e linhas vazias em cima e embaixo (cada pixel ocupa RAM)
    while largura > 0 and not any(l[largura - 1] for l in grade):
        largura -= 1
    if largura == 0:
        raise ValueError('rótulo sem tinta: %r' % texto)
    linhas = [j for j, l in enumerate(grade) if any(l[:largura])]
    y0, y1 = linhas[0], linhas[-1] + 1
    x_ini = {'left': x, 'center': x - largura * size // 2, 'right': x - largura * size}[align]
    camadas = []
    for a, b in pedacos(texto, inicios, largura):
        cx0 = inicios[a]
        cx1 = inicios[b] if b < len(texto) else largura
        while cx1 > cx0 and not any(grade[j][cx1 - 1] for j in range(y0, y1)):
            cx1 -= 1
        px = [''.join('x' if grade[j][i] else '.' for i in range(cx0, cx1)) for j in range(y0, y1)]
        chave = (texto[a:b], cor)
        nome_spr = next((n for n, s in sprites.items() if s.get('_chave') == chave), None)
        if nome_spr is None:
            nome_spr = '%s%d' % (nome, len([n for n in sprites if n.startswith(nome)]) + 1)
            sprites[nome_spr] = {'_chave': chave, 'pal': {'x': cor}, 'px': px}
        camada = {'type': 'sprite', 'sprite': nome_spr, 'x': x_ini + cx0 * size, 'y': y + y0 * size, 'size': size}
        if when:
            camada['when'] = when
        camadas.append(camada)
    return sprites, camadas


def limpar(sprites):
    """Tira a chave interna de reaproveitamento antes de gravar o pacote."""
    return {n: {k: v for k, v in s.items() if k != '_chave'} for n, s in sprites.items()}


def bytes_ram(sprites):
    """RAM dos sprites como o firmware conta (docs/PACOTES.md): 4 + 30 + quadros x (largura x altura + 1) / 2."""
    total = 0
    for s in sprites.values():
        quadros = s.get('frames') or [s['px']]
        total += 4 + 30 + len(quadros) * ((len(quadros[0][0]) * len(quadros[0]) + 1) // 2)
    return total


def main():
    ap = argparse.ArgumentParser(description='Texto -> sprite para pacotes de mostrador')
    ap.add_argument('--fonte', required=True, help='fonte pixel em BDF (licença livre)')
    ap.add_argument('--texto', required=True)
    ap.add_argument('--cor', default='#ffffff')
    ap.add_argument('--x', type=int, default=0)
    ap.add_argument('--y', type=int, default=0)
    ap.add_argument('--size', type=int, default=1)
    ap.add_argument('--align', choices=['left', 'center', 'right'], default='left')
    ap.add_argument('--nome', default='txt')
    a = ap.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')
    try:
        sprites, camadas = rotulo(ler_bdf(a.fonte), a.texto, a.cor, a.x, a.y, a.size, a.align, a.nome)
    except ValueError as e:
        print('erro:', e, file=sys.stderr)
        return 1
    sprites = limpar(sprites)
    json.dump({'sprites': sprites, 'layers': camadas}, sys.stdout, ensure_ascii=False, indent=1)
    print('\n%d sprite(s), %d B de RAM no pacote' % (len(sprites), bytes_ram(sprites)), file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main())
