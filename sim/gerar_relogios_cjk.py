#!/usr/bin/env python3
"""Gera docs/idiomas/relogio-japones.json e docs/idiomas/relogio-coreano.json: relógios de exemplo com rótulos em
japonês e coreano, sem mudar o firmware.

Mesmo caminho de sim/gerar_relogio_chines.py: as letras são sprites de sim/texto_sprite.py e números e hora continuam
nas fontes do relógio. Cada idioma usa o arquivo da Fusion Pixel 12px do seu país (os ideogramas têm desenho diferente
no japonês e no chinês; o hangul vem do Galmuri). Nos dois, o mês é número: {MO}月{DD}日 e {MO}월 {DD}일. O dia da
semana fica de fora: não há condição por dia da semana para trocar o sprite.

A fonte não fica no repositório. Baixe o BDF do release oficial 2026.11.10 (https://github.com/TakWolf/fusion-pixel-font,
arquivo fusion-pixel-font-12px-monospaced-bdf-v2026.11.10.zip; licenças em licenses/FusionPixel-OFL.txt e
licenses/Galmuri-OFL.txt), descompacte e rode com a pasta:
  python -I sim/gerar_relogios_cjk.py <pasta com fusion-pixel-12px-monospaced-ja.bdf e -ko.bdf>
"""
import json
import os
import sys

sys.dont_write_bytecode = True  # sem sim/__pycache__ no repositório
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texto_sprite import bytes_ram, ler_bdf, limpar, rotulo  # noqa: E402

AQUI = os.path.dirname(os.path.abspath(__file__))
PASTA = os.path.normpath(os.path.join(AQUI, '..', 'docs', 'idiomas'))
MUTED = '#8e8e93'  # o "muted" do relógio
DIG, GAP = 33, 4   # {MO}/{DD} em pixel 3: tinta de 2 dígitos = 33 px


def largura(sprites, camada):
    return len(sprites[camada['sprite']]['px'][0]) * camada['size']


def data(fonte, sprites, y, mes, dia, espaco):
    """{MO}<mes>{espaco}{DD}<dia>, centrada; ideogramas em size 2 com o topo na linha dos dígitos."""
    _, m = rotulo(fonte, mes, MUTED, 0, y - 2, 2, 'left', 'mes', sprites)
    _, d = rotulo(fonte, dia, MUTED, 0, y - 2, 2, 'left', 'dia', sprites)
    total = DIG + GAP + largura(sprites, m[0]) + espaco + DIG + GAP + largura(sprites, d[0])
    x = 120 - total // 2
    out = [{'type': 'text', 'x': x, 'y': y, 'font': 'pixel', 'size': 3, 'color': 'muted', 'text': '{MO}'}]
    x += DIG + GAP
    m[0]['x'] = x
    out += m
    x += largura(sprites, m[0]) + espaco
    out.append({'type': 'text', 'x': x, 'y': y, 'font': 'pixel', 'size': 3, 'color': 'muted', 'text': '{DD}'})
    x += DIG + GAP
    d[0]['x'] = x
    return out + d


def hora():
    return [{'type': 'text', 'x': 120, 'y': 46, 'font': 'bebas', 'size': 96, 'align': 'center', 'color': 'accent',
             'text': '{HH}:{MM}'},
            {'type': 'rect', 'x': 20, 'y': 152, 'w': 200, 'h': 2, 'color': 'card2'}]


def japones(fonte):
    sprites, layers = {}, []
    layers += data(fonte, sprites, 12, '月', '日', 2 * GAP)
    layers += hora()
    # duas colunas: 集中 (foco) com os focos de hoje e 連続 (seguidos) com os dias na meta + 日
    _, foco = rotulo(fonte, '集中', MUTED, 64, 160, 2, 'center', 'foco', sprites)
    _, seq = rotulo(fonte, '連続', MUTED, 176, 160, 2, 'center', 'seq', sprites)
    layers += foco + seq
    layers.append({'type': 'rect', 'x': 119, 'y': 162, 'w': 2, 'h': 54, 'color': 'card2'})
    layers.append({'type': 'text', 'x': 64, 'y': 188, 'font': 'bebas', 'size': 30, 'align': 'center', 'color': 'text',
                   'text': '{FOCOS}'})
    layers.append({'type': 'text', 'x': 176, 'y': 188, 'font': 'bebas', 'size': 30, 'align': 'right', 'color': 'text',
                   'text': '{STREAK}'})
    _, dias = rotulo(fonte, '日', MUTED, 180, 194, 2, 'left', 'dia', sprites)  # mesmo sprite da data
    layers += dias
    layers.append({'type': 'bar', 'x': 20, 'y': 226, 'w': 200, 'h': 5, 'r': 2, 'value': 'focos', 'color': 'work',
                   'track': 'card2'})
    return {
        'format': 1, 'id': 'relogio-japones', 'name': 'Relógio japonês (exemplo)',
        'desc': 'Rótulos em japonês como sprites. Letras: Fusion Pixel (OFL)', 'author': 'davicorrea0',
        'bg': '#000000', 'sprites': limpar(sprites), 'layers': layers,
    }


def coreano(fonte):
    sprites, layers = {}, []
    layers += data(fonte, sprites, 12, '월', '일', 3 * GAP)  # o coreano separa as palavras: 12월 20일
    layers += hora()
    # duas linhas: 오늘 집중 (foco de hoje) e 연속 (seguidos) + 일, com o número à direita
    _, foco = rotulo(fonte, '오늘 집중', MUTED, 20, 166, 2, 'left', 'foco', sprites)
    _, seq = rotulo(fonte, '연속', MUTED, 20, 202, 2, 'left', 'seq', sprites)
    layers += foco + seq
    layers.append({'type': 'text', 'x': 220, 'y': 162, 'font': 'bebas', 'size': 30, 'align': 'right', 'color': 'text',
                   'text': '{FOCOS}'})
    layers.append({'type': 'text', 'x': 194, 'y': 198, 'font': 'bebas', 'size': 30, 'align': 'right', 'color': 'text',
                   'text': '{STREAK}'})
    _, dias = rotulo(fonte, '일', MUTED, 198, 204, 2, 'left', 'dia', sprites)  # mesmo sprite da data
    layers += dias
    return {
        'format': 1, 'id': 'relogio-coreano', 'name': 'Relógio coreano (exemplo)',
        'desc': 'Rótulos em coreano como sprites. Letras: Fusion Pixel e Galmuri (OFL)', 'author': 'davicorrea0',
        'bg': '#000000', 'sprites': limpar(sprites), 'layers': layers,
    }


def gravar(pacote):
    assert len(pacote['sprites']) <= 12 and len(pacote['layers']) <= 48
    saida = os.path.join(PASTA, pacote['id'] + '.json')
    os.makedirs(PASTA, exist_ok=True)
    with open(saida, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(pacote, f, ensure_ascii=False, indent=1)
        f.write('\n')
    print('%s: %d sprites (%d B de RAM), %d camadas, %d B' % (os.path.relpath(saida), len(pacote['sprites']),
          bytes_ram(pacote['sprites']), len(pacote['layers']), os.path.getsize(saida)))


def main():
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 1
    base = os.path.join(sys.argv[1], 'fusion-pixel-12px-monospaced-')
    gravar(japones(ler_bdf(base + 'ja.bdf')))
    gravar(coreano(ler_bdf(base + 'ko.bdf')))
    return 0


if __name__ == '__main__':
    sys.exit(main())
