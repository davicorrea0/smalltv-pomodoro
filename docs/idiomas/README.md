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

## Clima em chinês (`clima-chines.json`)

![Clima em chinês: a hora, 12月20日, 气温 23° e 湿度 44%](clima-chines.png)

A hora no alto, a data como `{MO}月{DD}日`, `气温` (temperatura) e `湿度` (umidade) com os números do clima. Quando vai
chover aparece `有雨` em azul (`"when": "rain"`); sem dados do tempo, `暂无天气` (`"when": "noweather"`). São 7 sprites
(983 B de RAM) e 15 camadas. A descrição do tempo (`{WX}`) fica de fora, porque vem do firmware no alfabeto latino.
Gerado por [`sim/gerar_clima_chines.py`](../../sim/gerar_clima_chines.py).

## Relógio japonês (`relogio-japones.json`)

![Relógio japonês: 12月20日, a hora grande, 集中 3 e 連続 5日 com a barra da meta](relogio-japones.png)

Data como `{MO}月{DD}日`, a hora, `集中` (foco) com os focos de hoje e `連続` (seguidos) com os dias seguidos na meta
e `日`, mais a barra da meta. Usa o arquivo `ja` da fonte: os ideogramas têm o desenho japonês. São 4 sprites (500 B de
RAM) e 13 camadas.

## Relógio coreano (`relogio-coreano.json`)

![Relógio coreano: 12월 20일, a hora grande, 오늘 집중 3 e 연속 5일](relogio-coreano.png)

Data como `{MO}월 {DD}일` (o coreano separa as palavras com espaço), a hora, `오늘 집중` (foco de hoje) e `연속`
(seguidos) com os dias seguidos na meta e `일`. O hangul vem do Galmuri, dentro da Fusion Pixel. São 5 sprites (661 B
de RAM) e 12 camadas.

Os textos em japonês e coreano destes exemplos ainda não foram revisados por quem fala a língua. Correções são bem-vindas.
Os dois são gerados por [`sim/gerar_relogios_cjk.py`](../../sim/gerar_relogios_cjk.py).

## Fazer o seu

[`sim/texto_sprite.py`](../../sim/texto_sprite.py) desenha um rótulo com uma fonte pixel em BDF e imprime os sprites e as
camadas para colar no `.json`:

```sh
python -I sim/texto_sprite.py --fonte fusion-pixel-12px-monospaced-zh_hans.bdf --texto 今日专注 \
    --cor "#8e8e93" --x 120 --y 160 --size 2 --align center --nome foco
```

A fonte não vem no repositório. Use uma fonte de licença livre e dê o crédito.

Use o arquivo da fonte do idioma certo. Chinês simplificado, chinês tradicional, japonês e coreano usam muitos
ideogramas com o mesmo código Unicode, mas com desenho diferente em cada país (por exemplo `直`, `骨` e `今`). A Fusion
Pixel tem um arquivo para cada um (`zh_hans`, `zh_hant`, `ja`, `ko`): na versão de 12 px, mais de 4 mil ideogramas
mudam de desenho entre o `zh_hans` e o `ja`.

## Crédito da fonte

Os ideogramas e o kana destes exemplos (chinês, japonês e coreano) foram desenhados com a [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font)
12px, release 2026.11.10 (Copyright (c) 2022, TakWolf), sob a [SIL Open Font License 1.1](../../licenses/FusionPixel-OFL.txt).
Ela reúne a Ark Pixel Font e a Cubic 11, também sob a OFL 1.1. O hangul do relógio coreano vem do
[Galmuri](https://github.com/quiple/galmuri) (Copyright (c) Lee Minseo), sob a
[SIL Open Font License 1.1](../../licenses/Galmuri-OFL.txt). Esses desenhos continuam na OFL; o resto dos mostradores
segue a licença do projeto.

## In English

The clock's fonts draw Latin (with accents) and Russian letters only. For Chinese, Japanese, Korean and other scripts, a
face can carry its labels as **sprites**: one-colour pixel drawings with a transparent background. This works on any
firmware that installs packages, with no update. `relogio-chines.json` is a Simplified Chinese example: the date as
`{MO}月{DD}日`, the time, and `今日专注` (today's focus) with the count and the goal bar. `clima-chines.json` shows
the time, the date, `气温` (temperature) and `湿度` (humidity), plus `有雨` when rain is coming.
`relogio-japones.json` and `relogio-coreano.json` show the date (`12月20日`, `12월 20일`), the time, today's focus
sessions and the streak; their Japanese and Korean text has not been reviewed by native speakers yet, so corrections
are welcome. Korean hangul comes from [Galmuri](https://github.com/quiple/galmuri), under the SIL Open Font License 1.1. The weekday is left out,
because a sprite does not change with the day. Use the font file for the right language (`zh_hans`, `zh_hant`, `ja` or
`ko`): many ideographs share a code point but are drawn differently in each country.

To install it, download the `.json` ("Download raw file" on GitHub) and, in the clock's web panel, open
**Clock → More faces → Install from a file**. To make your own labels, run `sim/texto_sprite.py` with a free pixel
font in BDF format (see the command above). The Chinese glyphs come from
[Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px, release 2026.11.10, under the SIL Open Font
License 1.1.
