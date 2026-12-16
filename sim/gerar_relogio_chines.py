#!/usr/bin/env python3
"""Gera docs/idiomas/relogio-chines.json: exemplo de mostrador com rótulos em chinês simplificado, sem mudar o firmware.

As letras chinesas são sprites feitos por sim/texto_sprite.py a partir da Fusion Pixel 12px (OFL-1.1); números e hora
continuam nas fontes do relógio. A data sai como {MO}月{DD}日 ({MO} e {DD} sempre têm 2 dígitos, então as posições
são fixas). O dia da semana fica de fora: não há condição por dia da semana para trocar o sprite.

A fonte não fica no repositório. Baixe o BDF do release oficial 2026.11.10 (https://github.com/TakWolf/fusion-pixel-font,
arquivo fusion-pixel-font-12px-monospaced-bdf-v2026.11.10.zip; licença em licenses/FusionPixel-OFL.txt) e rode:
  python -I sim/gerar_relogio_chines.py <pasta>/fusion-pixel-12px-monospaced-zh_hans.bdf
"""
import json
import os
import sys

sys.dont_write_bytecode = True  # sem sim/__pycache__ no repositório
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texto_sprite import bytes_ram, ler_bdf, limpar, rotulo  # noqa: E402

AQUI = os.path.dirname(os.path.abspath(__file__))
SAIDA = os.path.normpath(os.path.join(AQUI, '..', 'docs', 'idiomas', 'relogio-chines.json'))
MUTED = '#8e8e93'  # o "muted" do relógio: os rótulos ficam com a mesma cor dos textos secundários


def largura(sprites, camada):
    return len(sprites[camada['sprite']]['px'][0]) * camada['size']


def main():
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 1
    fonte = ler_bdf(sys.argv[1])
    sprites, layers = {}, []

    # data: {MO}月{DD}日, centrada. Dígitos na fonte pixel 3 (tinta de 2 dígitos = 33 px, 21 px de altura);
    # ideogramas em size 2 (22 px de altura), com o topo na mesma linha dos dígitos.
    DIG, GAP, Y = 33, 4, 12
    _, mes = rotulo(fonte, '月', MUTED, 0, Y - 2, 2, 'left', 'mes', sprites)
    _, dia = rotulo(fonte, '日', MUTED, 0, Y - 2, 2, 'left', 'dia', sprites)
    total = DIG + GAP + largura(sprites, mes[0]) + 2 * GAP + DIG + GAP + largura(sprites, dia[0])
    x = 120 - total // 2
    layers.append({'type': 'text', 'x': x, 'y': Y, 'font': 'pixel', 'size': 3, 'color': 'muted', 'text': '{MO}'})
    x += DIG + GAP
    mes[0]['x'] = x
    layers += mes
    x += largura(sprites, mes[0]) + 2 * GAP
    layers.append({'type': 'text', 'x': x, 'y': Y, 'font': 'pixel', 'size': 3, 'color': 'muted', 'text': '{DD}'})
    x += DIG + GAP
    dia[0]['x'] = x
    layers += dia

    # hora grande, como no Bebas Gigante
    layers.append({'type': 'text', 'x': 120, 'y': 46, 'font': 'bebas', 'size': 96, 'align': 'center', 'color': 'accent',
                   'text': '{HH}:{MM}'})
    layers.append({'type': 'rect', 'x': 20, 'y': 152, 'w': 200, 'h': 2, 'color': 'card2'})

    # "今日专注" (focos de hoje), o número e a barra da meta
    _, foco = rotulo(fonte, '今日专注', MUTED, 120, 160, 2, 'center', 'foco', sprites)
    layers += foco
    layers.append({'type': 'text', 'x': 120, 'y': 188, 'font': 'bebas', 'size': 30, 'align': 'center', 'color': 'text',
                   'text': '{FOCOS}'})
    layers.append({'type': 'bar', 'x': 20, 'y': 226, 'w': 200, 'h': 5, 'r': 2, 'value': 'focos', 'color': 'work',
                   'track': 'card2'})

    pacote = {
        'format': 1,
        'id': 'relogio-chines',
        'name': 'Relógio chinês (exemplo)',
        'desc': 'Rótulos em chinês como sprites. Letras: Fusion Pixel (OFL)',
        'author': 'davicorrea0',
        'bg': '#000000',
        'sprites': limpar(sprites),
        'layers': layers,
    }
    assert len(pacote['sprites']) <= 12 and len(layers) <= 48
    os.makedirs(os.path.dirname(SAIDA), exist_ok=True)
    with open(SAIDA, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(pacote, f, ensure_ascii=False, indent=1)
        f.write('\n')
    tam = os.path.getsize(SAIDA)
    print('%s: %d sprites (%d B de RAM), %d camadas, %d B' % (os.path.relpath(SAIDA), len(pacote['sprites']),
          bytes_ram(pacote['sprites']), len(layers), tam))
    return 0


if __name__ == '__main__':
    sys.exit(main())
