# Mostradores com letras que a fonte do relógio não tem

A fonte `pixel` do relógio desenha letras latinas (com acentos) e russas. Para chinês, japonês, coreano e outras
escritas, o texto entra no mostrador como **sprite**: um desenho de uma cor, com fundo transparente. Funciona em
qualquer firmware que instala pacotes, sem atualizar nada. O como e os limites estão em
[PACOTES.md](../PACOTES.md#letras-que-a-fonte-não-tem-chinês-japonês-coreano).

## Relógio chinês (`relogio-chines.json`)

![Relógio chinês: 11月16日, a hora grande, 今日专注 e o número de focos com a barra da meta](relogio-chines.png)

Data como `{MO}月{DD}日`, a hora, `今日专注` (focos de hoje) com o número e a barra da meta. São 4 sprites
(494 B de RAM) e 10 camadas. O dia da semana fica de fora: o sprite não muda conforme o dia.

Para instalar, baixe o `.json` (abra o arquivo aqui no GitHub e use "Download raw file") e, no painel do relógio, use
**Relógio → Mais mostradores → Instalar de um arquivo**. O arquivo é gerado por
[`sim/gerar_relogio_chines.py`](../../sim/gerar_relogio_chines.py); para mudar um rótulo, edite o script e gere de novo.

## Fazer o seu

[`sim/texto_sprite.py`](../../sim/texto_sprite.py) desenha um rótulo com uma fonte pixel em BDF e imprime os sprites e as
camadas para colar no `.json`:

```sh
python -I sim/texto_sprite.py --fonte fusion-pixel-12px-monospaced-zh_hans.bdf --texto 今日专注 \
    --cor "#8e8e93" --x 120 --y 160 --size 2 --align center --nome foco
```

A fonte não vem no repositório. Use uma fonte de licença livre e dê o crédito.

## Crédito da fonte

As letras chinesas deste exemplo foram desenhadas com a [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font)
12px, release 2026.11.10 (Copyright (c) 2022, TakWolf), sob a [SIL Open Font License 1.1](../../licenses/FusionPixel-OFL.txt).
Ela reúne a Ark Pixel Font e a Cubic 11, também sob a OFL 1.1. Esses desenhos continuam na OFL; o resto do mostrador
segue a licença do projeto.

## In English

The clock's fonts draw Latin (with accents) and Russian letters only. For Chinese, Japanese, Korean and other scripts, a
face can carry its labels as **sprites**: one-colour pixel drawings with a transparent background. This works on any
firmware that installs packages, with no update. `relogio-chines.json` is a Simplified Chinese example: the date as
`{MO}月{DD}日`, the time, and `今日专注` (today's focus) with the count and the goal bar. The weekday is left out, because a
sprite does not change with the day.

To install it, download the `.json` ("Download raw file" on GitHub) and, in the clock's web panel, open
**Clock → More faces → Install from a file**. To make your own labels, run `sim/texto_sprite.py` with a free pixel
font in BDF format (see the command above). The Chinese glyphs come from
[Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px, release 2026.11.10, under the SIL Open Font
License 1.1.
