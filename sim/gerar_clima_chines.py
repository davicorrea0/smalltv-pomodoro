#!/usr/bin/env python3
"""Gera docs/idiomas/clima-chines.json: mostrador de clima com rótulos em chinês simplificado, sem mudar o firmware.

Mesmo caminho de sim/gerar_relogio_chines.py: os ideogramas são sprites de sim/texto_sprite.py (Fusion Pixel 12px,
OFL-1.1); números, hora, {TEMP} e {HUM} continuam nas fontes do relógio. 有雨 (vai chover) aparece com "when": "rain"
e 暂无天气 (sem dados do tempo) com "when": "noweather". A descrição do tempo ({WX}) e o dia da semana ficam de fora:
vêm do firmware, no alfabeto latino.

A fonte não fica no repositório. Baixe o BDF do release oficial 2026.11.10 (https://github.com/TakWolf/fusion-pixel-font,
arquivo fusion-pixel-font-12px-monospaced-bdf-v2026.11.10.zip; licença em licenses/FusionPixel-OFL.txt) e rode:
  python -I sim/gerar_clima_chines.py <pasta>/fusion-pixel-12px-monospaced-zh_hans.bdf
"""
import json
import os
import sys

sys.dont_write_bytecode = True  # sem sim/__pycache__ no repositório
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texto_sprite import bytes_ram, ler_bdf, limpar, rotulo  # noqa: E402

AQUI = os.path.dirname(os.path.abspath(__file__))
SAIDA = os.path.normpath(os.path.join(AQUI, '..', 'docs', 'idiomas', 'clima-chines.json'))
MUTED = '#8e8e93'  # o "muted" do relógio
CHUVA = '#5ac8fa'  # azul de chuva


def largura(sprites, camada):
    return len(sprites[camada['sprite']]['px'][0]) * camada['size']


def main():
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 1
    fonte = ler_bdf(sys.argv[1])
    sprites, layers = {}, []

    # hora no alto
    layers.append({'type': 'text', 'x': 120, 'y': 12, 'font': 'bebas', 'size': 72, 'align': 'center', 'color': 'accent',
                   'text': '{HH}:{MM}'})

    # data {MO}月{DD}日 como no relógio chinês: dígitos pixel 3 (2 dígitos = 33 px), ideogramas size 2
    DIG, GAP, Y = 33, 4, 92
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

    layers.append({'type': 'rect', 'x': 20, 'y': 124, 'w': 200, 'h': 2, 'color': 'card2'})

    # duas colunas: 气温 (temperatura) e 湿度 (umidade); o número termina no meio da coluna e o símbolo vem depois
    # (° no alto, como expoente; % na base dos dígitos: bebas 40 termina em y=202, pixel 3 tem 21 px)
    for centro, nome, texto, var, sufixo, ys in ((64, 'temp', '气温', '{TEMP}', '°', 164),
                                                (176, 'umid', '湿度', '{HUM}', '%', 181)):
        _, rot = rotulo(fonte, texto, MUTED, centro, 134, 2, 'center', nome, sprites)
        layers += rot
        layers.append({'type': 'text', 'x': centro + 14, 'y': 162, 'font': 'bebas', 'size': 40, 'align': 'right',
                       'color': 'text', 'text': var})
        layers.append({'type': 'text', 'x': centro + 17, 'y': ys, 'font': 'pixel', 'size': 3, 'color': 'muted',
                       'text': sufixo})

    # 有雨 (vai chover) ou 暂无天气 (sem dados do tempo), no mesmo lugar
    _, chuva = rotulo(fonte, '有雨', CHUVA, 120, 206, 2, 'center', 'chuva', sprites, when='rain')
    _, sem = rotulo(fonte, '暂无天气', MUTED, 120, 206, 2, 'center', 'sem', sprites, when='noweather')
    layers += chuva + sem

    pacote = {
        'format': 1,
        'id': 'clima-chines',
        'name': 'Clima em chinês (exemplo)',
        'desc': 'Temperatura e umidade com rótulos em chinês. Letras: Fusion Pixel (OFL)',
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
