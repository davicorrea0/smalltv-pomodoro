# Pacotes de mostrador (instalar sem atualizar o firmware)

English version: [PACOTES.en.md](PACOTES.en.md).

Um **pacote** é um arquivo `.json` pequeno (poucos KB) que descreve um mostrador em camadas. Ele é instalado pelo painel do relógio (*Relógio → Mais mostradores*) e fica guardado na memória de arquivos, junto com as fotos. Não é preciso regravar o firmware.

### Caminhos rápidos para criar

1. **Visual, no painel do relógio:** *Relógio → Mais mostradores → Criar mostrador* monta um mostrador a partir de modelos prontos, sem escrever JSON.
2. **Com IA (MCP):** o [MCP do Pomo Desk](../tools/pomo-desk-mcp/README.md) gera o `.json`, valida os limites do firmware e devolve a prévia da tela.
3. **Editando o `.json` na mão:** comece pelo exemplo abaixo ou por um arquivo de [`faces/`](../faces) e teste direto no painel (*Instalar de um arquivo*) ou no simulador.

Exemplos prontos: [`faces/`](../faces) (`bebas-gigante.json`, `cafe-pixel.json`, `radar-analogico.json`).

```json
{
  "format": 1,
  "id": "meu-relogio",
  "name": "Meu Relógio",
  "author": "seu-nome",
  "desc": "Uma frase sobre o mostrador",
  "bg": "#000000",
  "sprites": { },
  "layers": [
    { "type": "text", "x": 120, "y": 60, "font": "bebas", "size": 96, "align": "center", "color": "accent", "text": "{HH}:{MM}" },
    { "type": "text", "x": 120, "y": 180, "font": "pixel", "size": 2, "align": "center", "color": "muted", "text": "{WD} {DD} {MON}" }
  ]
}
```

| Campo | |
|---|---|
| `format` | `1`, ou `2` para usar movimento, texto por cima do fundo, mais de 8 quadros ou mais de 6 KB de sprites (ver [Formato 2](#formato-2-firmware-1260)) |
| `id` | nome do arquivo no relógio (minúsculas, números, `-` e `_`, até 23). Reinstalar com o mesmo `id` substitui |
| `name`, `author`, `desc` | aparecem na galeria |
| `bg` | cor de fundo |
| `sprites` | desenhos em pixel art usados pelas camadas `sprite` |
| `layers` | camadas, desenhadas na ordem (a primeira fica embaixo) |

A tela tem **240 × 240** pixels; `x` cresce para a direita e `y` para baixo.

## Diretrizes de design

Vale para qualquer mostrador, em qualquer formato. Os números de limite (camadas, sprites, bytes) ficam só em [Limites](#limites).
Técnica de desenho e animação (rampas, linhas, dithering, ciclos) e o verificador `sim/pixel_lint.py`: [PIXEL-ART.md](PIXEL-ART.md).

| Assunto | Diretriz |
|---|---|
| Tela | IPS de 240 × 240, pequena, vista de uma mesa ou estante. Projete para 1 a 2 m, não para um celular. |
| Área segura | Deixe o que precisa ser lido a pelo menos **12 px** das bordas: a moldura e os cantos da caixa comem a margem. Fundo e enfeites podem ir até a borda. |
| Tamanhos mínimos | Hora com **40 px de altura ou mais** (`bebas`, `outfit`, `righteous`, `geo`, `dseg` ≥ 40; `pixel` tamanho ≥ 5; `dm` tamanho ≥ 6). Texto secundário em `pixel` tamanho 2 ou mais (12 × 16 px). `pixel` tamanho 1 só para enfeite. |
| Contraste | Texto contra o fundo em cerca de 4,5:1 ou melhor. A hora deve ser a primeira coisa que se vê, a 2 m. |
| Escuro primeiro | Comece por um `bg` escuro: poupa a vista à noite e fica melhor no IPS. Mostrador claro vale, mas confira à noite. |
| Cores (RGB565) | A tela tem 5 bits de vermelho, 6 de verde e 5 de azul. `#rrggbb` é arredondado: vermelho e azul andam de uns 8 em 8, verde de 4 em 4. Degradê liso vira faixas e dois quase-pretos (`#101010`, `#141414`) podem virar a mesma cor. Deixe um degrau claro entre cores vizinhas e confira a prévia. |
| À noite | O relógio pode tingir a tela de âmbar: **o vermelho fica e o azul perde até 45 %** (azul e brancos frios viram âmbar, cinzas esquentam). Texto azul puro perde brilho e pode quase sumir; prefira acentos quentes ou a cor `accent`. Teste com o tingimento ligado. |
| Brilho baixo | À noite a luz de fundo fica bem baixa. Cinzas médios-escuros (`dim`, `card`) somem; deixe a hora bem mais clara que o fundo. |
| Verde LCD | O verde de LCD antigo é um estilo dos mostradores retrô embutidos, aplicado só neles. Não conte com ele num pacote; se quiser esse visual, escolha as cores no próprio `.json`. |
| Animação calma | No máximo **10 fps** (o relógio desenha 10 vezes por segundo). Movimento pequeno e lento. **Nunca piscar nem fazer strobe.** Camadas com `{SS}` ou ponteiro de segundos são redesenhadas a cada segundo: mantenha-as pequenas. |
| Timer do foco | O timer do Pomodoro é o coração do projeto. Não desenhe por cima dele; deixe o meio livre durante o foco ou esconda camadas cheias com `"when"`. |
| Miniapps | Todo miniapp mostra a hora, nem que seja pequena (o relógio fica no rodízio com os outros mostradores). |
| Identidade própria | Faça do seu jeito. Pixel art é muito bem-vinda. |
| Direitos | Sem logos, marcas ou personagens que não sejam seus (jogos, filmes, marcas, animes…). Desenhado do zero e "inspirado em" pode; cópia não. |
| Remix | Diga quem fez o original em `author`/`desc` e na postagem. |

Para miniapps (telas com dados de fora, `{x.campo}`), veja também a [diretriz de design dos miniapps](DESIGN-MINIAPPS.md): cor em bloco, um ponto focal, "sem dados", falha e a hora sempre visível.

### Cena em tela cheia

Para mostradores que são uma cena (paisagem, quarto, fundo do mar…), no [formato 2](#formato-2-firmware-1260). O
exemplo completo é o [`inverno`](../faces/inverno.json), gerado por `sim/gerar_inverno.cjs`.

| Assunto | Como fazer |
|---|---|
| Tela cheia | Sem faixa de cor em cima nem embaixo e sem cartões: a cena ocupa os 240 × 240 e a hora fica sobre ela. |
| Grade única | Desenhe numa grade de 80 × 80 e amplie tudo 3×, sem misturar escalas. A exceção é o que está longe (neve ou estrelas miúdas em 2×). Ao renovar um mostrador que já existe, use a escala do protagonista (por exemplo, grade de 48 × 48 com ponto de 5 px se o gato é desenhado em 5×). |
| Renovar o que existe | Mantenha o protagonista do mostrador antigo (o mesmo sprite, tamanho e lugar: o gato, a chama) e melhore só o que está em volta. Só troque o desenho dele se o autor pedir. |
| Profundidade | Pelo menos três planos: fundo (céu em faixas, morros), meio (árvores, casa, objeto principal) e frente (chão, neve, detalhes). O plano de trás é mais escuro e menos contrastado. |
| Céu e chão | Céu em retângulos de faixa (um degradê em 6 a 9 passos pequenos; nenhuma faixa pode parecer barra atrás do texto) e chão de uma cor só. O resto vira sprites de até 32 × 32 com transparência onde há céu ou chão liso. |
| Paleta | Até 15 cores por sprite e uma família de cores na cena inteira. Contorno escuro colorido (azul-noite, marrom), não preto puro. Uma fonte de luz só, com sombra do lado oposto em todos os objetos. |
| Hora | `outfit` 52 com `"overlay": true` no céu ou numa parede lisa, mais uma cópia escura 2 px abaixo e à direita, também com overlay, como sombra. A data vai logo abaixo, em `pixel` 2. Não ponha detalhe forte atrás da hora e da data. |
| Focos | `pixel` 2, discreto, numa área lisa do chão, numa cor da própria cena. |
| Animação | Veja [Animação em cenas](#animação-em-cenas) logo abaixo. |

#### Animação em cenas

Calma não quer dizer pouca: a cena deve ter vida em todo canto, desde que nada pisque nem corra. O limite é o custo de
desenho, não o número de sprites: use o orçamento até chegar perto do koi.

| Assunto | Como fazer |
|---|---|
| Custo | Meça com `sim/custo_miniapp.cpp` (o cabeçalho do arquivo mostra como compilar). O alvo é o koi: quadro médio 0,115 e pior quadro 0,328 de um desenho completo. Se a média sobrar, gaste em mais movimento; se o pior quadro passar, tire o que troca junto. |
| Quadros que trocam juntos | Todo sprite com quadros muda no mesmo instante dos outros de mesmo `fps`. Vários a 1 fps somam um pico a cada segundo, e o pior quadro é o que decide. Misture 1, 2, 3 e 4 fps e use sprites pequenos: o relógio redesenha o retângulo inteiro do sprite, não só os pixels que mudaram. |
| Vagas de sprite | São só 12. Estrelas, nuvens e objetos parados saem do sprite e viram retângulos ou ficam na cena parada; a vaga vai para o que se mexe. Reuse o mesmo sprite em várias camadas (algas, bolhas, flocos). |
| Caminhos (`motion`) | De 2 a 6 pontos, com o último em `t` = `period` (de 100 a 60.000 ms). Para o sprite esperar fora da tela, repita a posição de fora; para recomeçar, o salto de volta ao primeiro ponto deve acontecer fora da tela, onde ninguém vê. Um caminho que atravessa a tela ao contrário na volta (peixe de cabeça para a direita andando para a esquerda) é erro comum: confira os pontos. |
| Sentido | O sprite não gira: um peixe que nada para a esquerda precisa de um desenho próprio, espelhado. Desenhe com a cabeça no sentido do caminho. |
| Movimento de verdade | Dê a cada coisa o seu ritmo: peixe com cauda de 4 quadros (4 fps) que acelera, para um pouco (a cauda continua batendo) e sobe ou desce; alga que balança só na ponta; fogo com 6 a 8 quadros; planeta girando com uma mancha que atravessa o disco; braço que acena com 8 quadros em vez de 2. Quadros que só alternam entre dois desenhos parecem relógio de parede. |
| Eventos raros | Cometa, foguete, cardume, satélite: período longo (30 a 60 s), esperando fora da tela quase o tempo todo. Dão surpresa sem custar quadro a quadro. |
| Brilho que respira | Estrelas, luzes e olhos mudam em quadros defasados (cada ponto em um quadro diferente); nada acende e apaga todo junto, e nenhum ponto troca mais de 1,5 vez por segundo. |
| Longe da hora | Os sprites que andam passam longe do texto com overlay. Estrelas atrás da hora são retângulos fixos. |

Confira o contraste e os degraus com o verificador de pixel art do projeto (`sim/pixel_lint.py`, quando disponível) e olhe
o GIF em 3× em câmera lenta antes de abrir o PR.

Para gerar as prévias, rode `sh sim/build.sh`: ele grava a `faces/<id>.png` e a linha `pack-<id> ok`, que precisa dar
0 pixels diferentes e 0 piscando. Para a animação, faça um GIF de 10 a 12 s a 10 quadros por segundo, desenhando o
pacote no simulador com o `ms` avançando 100 por quadro. Confira o GIF ampliado 3× antes de publicar: é nele que se vê
se algo pisca ou anda rápido demais.

### Testar

1. **Prévia no PC:** coloque o `.json` em [`faces/`](../faces) e rode `sh sim/build.sh` (veja [TECHNICAL.md](TECHNICAL.md#building)). Sai `faces/<id>.png` e a linha `pack-<id>  ok`, que confirma que o redesenho não deixa sobras.
2. **Instalar:** no painel, *Relógio → Mais mostradores → Instalar de um arquivo* (o `.json` e, se tiver, o `.png`). Uma recusa traz a mensagem do que corrigir.
3. **Prévia no relógio por 15 s:** o painel mostra o mostrador na tela do relógio por 15 s e depois volta ao anterior.
4. Confira **dia e noite** (com o tingimento e com brilho baixo), **chuva e sem chuva** se usou `when`, e **sem Wi-Fi** (os `--` não podem quebrar o layout). Deixe rodar alguns minutos: nada deve piscar nem deixar marcas.

### Compartilhar

1. Abra a [issue #84](https://github.com/davicorrea0/smalltv-pomodoro/issues/84) e anexe o **`.json`** e **sempre uma imagem** (foto do relógio ou a prévia `.png`); diga o nome, o que mostra e o firmware em que testou.
2. **Licença e crédito:** o crédito é seu (`author`). Ao enviar, você concorda que o mostrador seja distribuído e mostrado na galeria sob a GPL-3.0 (a licença do projeto), com crédito em `author`. Desenhos e imagens precisam ser seus ou de uso livre.

### Checklist final

1. A hora é a primeira coisa que se vê e dá para ler a 2 m.
2. O texto importante fica a 12 px ou mais das bordas; o secundário é `pixel` tamanho 2 ou mais.
3. Fundo escuro, ou conferido à noite se for claro.
4. Fica bom com o tingimento âmbar e com brilho baixo.
5. Nenhum par de cores que o RGB565 funda; sem faixas de degradê indesejadas.
6. Animação calma: 10 fps no máximo, nada piscando.
7. Não cobre o timer do foco.
8. Sem logos, marcas ou personagens que não são seus; remix com crédito.
9. Instala sem erro, funciona sem Wi-Fi e cabe nos [limites](#limites).
10. `.json` mais imagem postados na [#84](https://github.com/davicorrea0/smalltv-pomodoro/issues/84), com seu nome e o firmware testado.

## Cores

`"#rrggbb"` ou um nome da paleta: `accent` (a cor escolhida no painel), `text`, `muted`, `dim`, `card`, `card2`, `bg`, `work` (vermelho-tomate), `short` (verde), `long` (azul), `sun`, `cloud`, `rain`, ou `none` (não desenha).

## Variáveis de texto

| | | | |
|---|---|---|---|
| `{HH}` hora (2 dígitos, respeita 12/24 h) | `{H}` hora sem zero | `{MM}` minutos | `{SS}` segundos |
| `{WD}` dia da semana (`TER`) | `{DD}` dia | `{MON}` mês (`OUT`) | `{MO}` mês (`10`) |
| `{YYYY}` ano | `{AMPM}` | `{TEMP}` temperatura | `{TMIN}` `{TMAX}` |
| `{HUM}` umidade | `{WX}` descrição do clima | `{CITY}` cidade | `{IP}` |
| `{FOCOS}` focos de hoje | `{META}` meta diária | `{STREAK}` dias seguidos na meta | `{BEST}` recorde de dias seguidos |
| `{UNIT}` `C` ou `F` (1.19.0+) | `{RAIN}` `chuva 15 min` / `chuva logo`, vazio sem chuva na próxima hora (1.19.0+) | | |
| `{WK}` semana ISO (1–53) (1.28.0+) | `{time.moon}` fase da Lua (0–7) (1.28.0+) | `{time.illum}` iluminação da Lua (0–100) (1.28.0+) | `{PRESS}` pressão ao nível do mar (hPa) (1.28.0+) |
| `{F1_WD}` dia da semana de amanhã (1.28.0+) | `{F1_TMAX}` máxima (1.28.0+) | `{F1_TMIN}` mínima (1.28.0+) | `{F1_RAIN}` chance de chuva em % (1.28.0+) |

Previsão: `F1` é amanhã, e `F2`, `F3` e `F4` são os dias seguintes (`{F2_TMAX}`...). As temperaturas respeitam °C ou °F, e um valor sem dado
mostra `--`. Nas versões anteriores à 1.28.0 essas variáveis ficam vazias, sem erro.

`{TEMP}`, `{TMIN}` e `{TMAX}` já vêm na unidade escolhida no painel (°C ou °F).

`°` pode ser escrito direto no texto (`"{TEMP}°"`).

A semana ISO usa a data local, começa na segunda-feira e a semana 1 contém 4 de janeiro.
A fase e a iluminação são estimadas sem rede para o meio-dia da data local. As fases são
0 nova, 1 crescente, 2 quarto crescente, 3 gibosa crescente, 4 cheia, 5 gibosa minguante,
6 quarto minguante e 7 minguante. Exemplo de texto: `"{time.illum}%"`.
As variáveis de data mostram `--` enquanto o relógio estiver sem hora válida.

A pressão vem da leitura atual do Open-Meteo, arredondada ao hPa mais próximo. Use `"{PRESS} hPa"`.
Sem leitura de pressão válida, o pacote mostra `--`.

**Valores de fora** (formato 2, firmware 1.26.2+): `{x.campo}` mostra um valor que o Home Assistant ou um script mandou
ao relógio (`POST /api/apps/data`), por exemplo `"{x.temp}°"`. Mostra `--` quando o valor nunca chegou, venceu (cada
envio tem prazo) ou o campo não existe. O nome tem até 8 caracteres `a-z`, `0-9` e `_`, e o valor até 15 bytes.
Números grandes ficam melhor na fonte `pixel`: `outfit`, `bebas` e `righteous` só têm dígitos, e `--`, `.` e `%`
somem nelas. Como configurar o Home Assistant e o contrato completo: [HOME-ASSISTANT.md](HOME-ASSISTANT.md).

**Texto em 3 idiomas** (firmware 1.10.0+): em vez de uma string, `text` aceita um objeto com uma versão por idioma, e o relógio mostra a do idioma escolhido no painel. `en` e `es` são opcionais (sem eles, vale o `pt`):

```json
{ "type": "text", "x": 16, "y": 140, "text": { "pt": "FOCOS", "en": "FOCUS", "es": "FOCOS" } }
```

## Camadas

Toda camada aceita `"when"` para aparecer só em certas condições: `day`, `night`, `rain`, `dry`, `weather` (clima disponível), `noweather`, `goal` (meta do dia batida), `nogoal`, `streak` (sequência de pelo menos 1 dia).

Condições do céu de agora (1.28.0+): `clear` (limpo ou quase), `clouds` (nuvens), `fog` (neblina), `snow` (neve) e `storm` (tempestade). Sem clima, todas
são falsas. Na tempestade, `rain` também vale: desenhe a camada de `storm` por cima.

Use `"when": "time.moon=4"` (1.28.0+) para mostrar uma camada somente na Lua cheia. Versões anteriores recusam
o pacote inteiro ("when" desconhecido), em vez de mostrar as fases empilhadas.
Para selecionar o desenho de cada fase, use camadas de sprite de um quadro na mesma posição,
cada uma com sua condição de `time.moon=0` a `time.moon=7`. Sem hora válida, essas camadas ficam ocultas.
Desenhe as fases como no hemisfério norte (crescente iluminada à direita): com a cidade do clima no hemisfério sul, o relógio
troca sozinho o **sprite** pelo da fase espelhada. Textos e outras camadas usam a fase real.

**Condições e formatos com valores de fora** (formato 2, firmware 1.26.2+; ver [HOME-ASSISTANT.md](HOME-ASSISTANT.md)):

| Expressão | Resultado |
|---|---|
| `"when": "x.porta"` | aparece quando o valor chegou, está no prazo e não é `""` nem `"0"` |
| `"when": "x.porta=ABERTA"` | aparece quando o valor é exatamente `ABERTA` (`"x.porta="` = chegou vazio) |
| `"when": "x.temp>=28"`, `>N`, `<N`, `<=N` | comparação numérica inteira (valor não numérico ou ausente dá falso) |
| `"when": "!..."` | nega qualquer uma das condições acima (inclusive quando o valor não chegou ou venceu) |
| `{t.campo}` em `text` | formata segundos inteiros positivos como `M:SS` ou `H:MM:SS` (`--:--` se ausente/inválido) |

Assim um ícone, uma cor ou um texto troca conforme o estado: por exemplo, uma camada com `"when": "x.lv_est=LAVANDO"` e
outra com `"when": "x.lv_est=PRONTA"` no mesmo lugar. Para "sem dados", use `"!x.campo"`. Até **12** referências
diferentes por pacote em `when`/`value`/`max` (a mesma usada em várias camadas, com ou sem `!`, conta uma vez). Na **1.26.x** o limite é 8: um pacote com mais de 8 não instala nela.

| `type` | Campos |
|---|---|
| `rect` | `x`, `y`, `w`, `h`, `r` (cantos), `color` (preenchimento), `stroke` (contorno) |
| `circle` | `x`, `y` (centro), `r`, `color`, `stroke` |
| `line` | `x`, `y`, `x2`, `y2`, `size` (espessura), `color` |
| `text` | `x`, `y`, `text`, `font`, `size`, `align` (`left`/`center`/`right`; `x` é o ponto de alinhamento), `color`, e conforme a fonte `off` ou `bg`; opcionais `glow`, `pulse`, `spread`, `base` (veja "Brilho pulsante"). Na fonte `pixel`, `scroll` é a largura da janela em pixels (8 a 240): o texto que não cabe nela corre de um lado ao outro, com pausa nas pontas (firmware 1.28.2+; nos anteriores fica parado e pode passar da janela) |
| `sprite` | `x`, `y`, `sprite` (nome em `sprites`), `size` (ampliação inteira) |
| `mascot` | o tomate do projeto: `x`, `y`, `size`, `mood`: `auto` (dorme à noite, guarda-chuva na chuva, comemora a meta, cachecol no frio, óculos no calor), `feliz`, `dormindo`, `focado`, `relax`, `comemorando`, `guarda-chuva`, `cachecol`, `oculos` |
| `plant` | a planta do tomate, que cresce com a sequência (semente, broto, flor, tomate verde, maduro, dourado com 7+ dias): `x`, `y`, `size` (ampliação do desenho de 16×16) (requer firmware 1.8.0+) |
| `weather` | ícone do clima: `x`, `y` (centro), `size` (10 = ~40 px) |
| `bar` | `x`, `y`, `w`, `h`, `r`, `value` (`sec`, `min`, `hour`, `focos`, `hum`, ou `x.campo` no formato 2: o número do começo do valor, de 0 para cima), `max` (inteiro opcional padrão 100, ou `"x.campo"` no formato 2), `color`, `track` |
| `hand` | ponteiro: `x`, `y` (centro), `value` (`hour`, `min`, `sec`), `len`, `tail`, `size` (espessura), `color` |
| `image` | JPEG em `/faces/` no relógio (ou `"$live"` para a foto enviada por `POST /api/apps/image`, reduzida automaticamente se maior que 240×240): `x`, `y`, `w`, `h`, `file` |
| `arc` | anel de progresso com pontas redondas, do topo no sentido horário: `x`, `y` (centro), `r` (raio externo), `size` (espessura), `value` (como no `bar`, inclusive `x.campo`), `max` (inteiro opcional ou `"x.campo"`), `color`, `track` (requer firmware 1.6.6+) |
| `ticks` | marcações de mostrador analógico: `x`, `y` (centro), `r` (raio externo), `len`, `count` (12 = horas, 60 = minutos), `size`, `color` (requer firmware 1.6.6+) |

### Fontes (`text`)

| `font` | `size` | Observações |
|---|---|---|
| `pixel` | escala da fonte 6×8 (1, 2, 3…) | qualquer texto, já desenha com fundo transparente (sem precisar de `overlay`). Exibe acentos latinos (português, espanhol, francês e alemão: `á à â ã é è ê í ó ô õ ú ç ñ ä ö ü ß Ä Ö Ü`, entre outros) e letras russas (`А-Я, а-я, Ё ё`); outras letras cirílicas, como as do ucraniano, são ignoradas |
| `dm` | lado de cada "pixel" do dígito (5×7) | dígitos, `:`, `-`, `.`; fundo transparente por padrão (`off` pinta os pixels apagados) |
| `geo` | altura em px | dígitos, `:` e `-` (a partir da 1.27.0); fundo transparente por padrão; `w` muda a espessura do traço |
| `dseg` | altura em px | 7 segmentos de LCD (dígitos, `:` e `-` a partir da 1.27.0); fundo transparente por padrão (`off` mostra os segmentos apagados) |
| `bebas` | altura em px | dígitos, `:` e `-` (a partir da 1.27.0) suavizados; `bg` é a cor de fundo da suavização (padrão: `bg` do pacote) ou use `"overlay": true` |
| `outfit` | altura em px | geométrica limpa, estilo widget (Outfit SemiBold); igual a `bebas` no resto (requer firmware 1.6.5+) |
| `righteous` | altura em px | geométrica arredondada, estilo Bauhaus/art déco (Righteous); igual a `bebas` (requer firmware 1.6.5+) |

Alemão na fonte `pixel` (simulador, tamanhos 1 e 2; a linha de baixo é a mesma sem trema):

![ÄÖÜäöüß na fonte pixel, tamanhos 1 e 2](img/idiomas/alemao-tamanhos.png)

Russo na fonte `pixel` (simulador, tamanhos 2 e 1):

![Alfabeto russo na fonte pixel, tamanhos 2 e 1](img/idiomas/russo-alfabeto.png)

### Letras que a fonte não tem (chinês, japonês, coreano)

Nenhuma fonte do relógio desenha ideogramas: num `text`, eles são pulados. Para um rótulo fixo nessas escritas, desenhe o
texto como [sprite](#sprites) de uma cor, com fundo transparente. Não precisa de firmware novo.

- [`sim/texto_sprite.py`](../sim/texto_sprite.py) faz isso a partir de uma fonte pixel em BDF de licença livre (por
  exemplo a [Fusion Pixel 12px](https://github.com/TakWolf/fusion-pixel-font), OFL 1.1) e já devolve as camadas
  posicionadas como num `text` (`x`, `y`, `size`, `align`). Dê o crédito da fonte junto do pacote.
- Cada sprite tem até 32 px de largura, então a ferramenta divide o rótulo a cada 2 ideogramas de 12 px e reaproveita
  pedaços repetidos. Um rótulo de 4 ideogramas em `size` 2 ocupa 2 sprites e cerca de 320 B de RAM. As 12 vagas de sprite
  limitam quantos rótulos cabem.
- Valores do relógio continuam em `text`. A data em chinês sai com `{MO}` + sprite 月 + `{DD}` + sprite 日: `{MO}` e
  `{DD}` sempre têm 2 dígitos (janeiro sai como `01月`, como num relógio digital), então as posições ficam fixas.
- O sprite é o mesmo em qualquer idioma escolhido no painel e não muda com o dia, então `{WD}` e `{MON}` não têm
  equivalente.

Exemplo completo, com a prévia e o crédito da fonte: [docs/idiomas](idiomas/README.md).

## Sprites

```json
"sprites": {
  "xicara": {
    "pal": { "o": "#3a2a20", "w": "#f5f5f5", "c": "#6f4e37" },
    "px": [
      ".oooooooo.",
      ".occcccco.",
      ".owwwwwwoo",
      "..oooooo.."
    ]
  }
}
```

Cada caractere de `px` é um pixel; `.` é transparente e os demais vêm de `pal` (até 15 cores, um caractere cada). Até 32×32 e até 12 sprites por pacote.

### Sprites animados

Em vez de `px`, use `frames`: uma lista de quadros, cada um no mesmo formato de `px` e com a mesma `pal`. `fps` (1 a 10, padrão 4) é a velocidade.

```json
"sprites": {
  "pisca": {
    "fps": 2,
    "pal": { "o": "#3a2a20", "y": "#ffd166" },
    "frames": [
      ["..oooo..", ".oyyyyo.", ".oyooyo.", ".oyyyyo.", "..oooo.."],
      ["..oooo..", ".oyyyyo.", ".oyyyyo.", ".oyyyyo.", "..oooo.."]
    ]
  }
}
```

O quadro vem do relógio do aparelho, então a animação anda sozinha e só a área do sprite é redesenhada. Um sprite com `px` continua parado. Limites: todos os quadros com o mesmo tamanho (até 32×32), no máximo **8 quadros** por sprite e **6 KB** de sprites no pacote (no [formato 2](#formato-2-firmware-1260): **16 quadros** e **8 KB**) (cada quadro de 32×32 ocupa 512 bytes; um de 16×16, 128). Veja um exemplo completo em [`faces/tomate-pulando.json`](../faces/tomate-pulando.json); outros animados: [`fogueira`](../faces/fogueira.json) (chama de 6 quadros), [`inverno`](../faces/inverno.json) (um sprite de neve repetido em duas escalas), [`gato-soneca`](../faces/gato-soneca.json), [`pausa-cafe`](../faces/pausa-cafe.json), [`aquario`](../faces/aquario.json) e [`janela`](../faces/janela.json) (chuva).

### Brilho pulsante

Uma camada `text` pode ter um halo que respira atrás das letras, como um tubo nixie (requer firmware 1.22.0+; antes disso o campo é ignorado e o pacote instala sem brilho):

```json
{ "type": "text", "x": 66, "y": 78, "font": "geo", "size": 58, "w": 8, "color": "#4a2d1b", "text": "{HH}", "align": "center",
  "glow": "#ff8a2a", "base": "#1c1e1a", "spread": 3, "pulse": 2400 }
```

- `glow`: cor do halo (ativa o recurso);
- `spread`: alcance de 1 a 3 px (padrão 2);
- `pulse`: período em ms, de 400 a 10000 (sem ele, o brilho fica fixo);
- `base`: cor da superfície sob o halo (padrão: `bg` do pacote). O halo é uma mistura de `base` com `glow`, então use a cor real do que está atrás do texto.

A intensidade varia em 8 níveis e só a área do texto é redesenhada a cada mudança. Em `geo` o halo é o próprio traço mais grosso (barato); nas outras fontes custa 8 desenhos por pixel de alcance, então prefira textos pequenos. Exemplo: [`faces/nixie.json`](../faces/nixie.json).

## Formato 2 (firmware 1.26.0)

Com `"format": 2` o pacote pode usar os recursos abaixo. O firmware 1.26.0 aceita os formatos 1 e 2; um pacote no formato 1 que use qualquer um deles é recusado com "use \"format\": 2". Versões anteriores recusam o formato 2 ("formato desconhecido"), por isso a galeria marca esses mostradores como "requer v1.26.0".

- sprites com até **16 quadros** e até **8 KB** de sprites no pacote (a conta é a mesma: 4 + 30 + quadros × (largura × altura + 1) / 2 por sprite); `fps` continua de 1 a 10, porque o relógio desenha 10 vezes por segundo;
- arquivo de até **24 KB**;
- `motion` (sprite que anda) e `overlay` (hora com borda suave por cima do fundo e dos sprites), descritos a seguir.

### Sprite que anda (`motion`)

Uma camada `sprite` pode seguir um caminho em volta. As posições são absolutas (o `x`/`y` da camada não é usado) e o sprite vai em linha reta de um ponto ao seguinte:

```json
{ "type": "sprite", "sprite": "nave", "size": 5,
  "motion": { "period": 12000, "keys": [
    { "t": 0, "x": -75, "y": 70 }, { "t": 6000, "x": 120, "y": 60 }, { "t": 12000, "x": -75, "y": 70 } ] } }
```

- `period` de 100 a 60000 ms; de 2 a 6 pontos em `keys`;
- `t` começa em 0, sempre cresce e o último ponto tem `t` = `period` (para a volta não pular, repita nele a posição do primeiro);
- `x` e `y` de −480 a 480 (fora da tela vale, para o sprite entrar e sair);
- no máximo **12 camadas** com `motion` por pacote.

Exemplos: [`cena-espacial`](../faces/cena-espacial.json), [`odisseia-estelar`](../faces/odisseia-estelar.json) e [`globo`](../faces/globo.json) (a Terra de 16 quadros girando, com a lua em `motion`).

### Hora por cima do fundo (`overlay`)

Em texto com fonte `bebas`, `outfit` ou `righteous`, `"overlay": true` desenha os dígitos sem fundo, com a borda misturada às cores que estão atrás (fundo, formas e sprites). Sem isso, cada dígito leva um retângulo da cor `bg` (ou `color2`).

As fontes `pixel`, `geo`, `dm` e `dseg` **já desenham com fundo transparente por padrão** (sem retângulo atrás do texto), então não precisam de `overlay` e o campo é recusado nelas.

### Memória e desempenho

Com `overlay` o relógio desenha a tela inteira em faixas fora da tela, como nas áreas que mudam. O tamanho do arquivo não diz quanta memória a carga usa: confira no relógio (Ajustes → Sistema, `pack` e maior bloco livre) antes de publicar. Um pacote com `"type": "world3d"` (cena 3D, só existiu nas primeiras versões de teste da 1.26.0) é recusado com "tipo desconhecido".

## Motor de animação

O que o motor (`facepack.cpp`) faz de fato. Vale ler antes de desenhar o primeiro quadro.

| Regra | O que muda no desenho |
|---|---|
| Um relógio só | O quadro de um sprite é `tempo × fps` módulo a quantidade de quadros. Sprites com o mesmo `fps` e a mesma quantidade de quadros andam juntos, e não há atraso por camada. Para desencontrar, mude o `fps` ou a quantidade de quadros. |
| Quadro repetido também redesenha | O motor compara o número do quadro, não o desenho. Segurar uma pose repetindo quadros redesenha do mesmo jeito (a repetição só não ocupa RAM duas vezes, mas conta no limite de bytes). |
| Redesenho por retângulo | Muda um quadro, o relógio repinta o retângulo inteiro do sprite (largura × `size`, altura × `size`), margem transparente incluída, com todas as camadas que passam por ali, na ordem. Corte a margem, evite um `size` grande para uma mudança pequena e não empilhe várias formas grandes sob o que se mexe. |
| `motion` é reto | Linha reta entre os pontos, em pixels inteiros. Não há aceleração, giro, espelhamento nem mudança de tamanho. Aceleração se imita com mais pontos (até 6). Quem volta precisa de um segundo desenho, espelhado. |
| Caminhos usam o mesmo relógio | A posição vem do tempo módulo `period`. Duas camadas com o mesmo `period` ficam sincronizadas, o que permite o vai e volta e o bando. Parado fora da tela quase não custa. |
| Ordem | As camadas são desenhadas na ordem da lista, de trás para a frente. |
| Texto | Só é redesenhado quando o conteúdo muda. `{SS}` muda a cada segundo e o `glow` pulsante redesenha a área do texto. |
| `overlay` | A borda dos dígitos é misturada com o que está atrás, e o desenho completo passa a ser feito em faixas. |
| De graça | `mascot`, `plant` e `weather` são desenhos prontos: não ocupam vaga nem bytes de sprite. |

**Orçamento.** A medida é pixels escritos por quadro (a cada 100 ms) divididos por um desenho completo, em 300 quadros com
uma virada de minuto (`sim/custo_miniapp.cpp`). Não é tempo em milissegundos. O koi, o mostrador mais carregado em uso,
fica em média 0,115 e pior quadro perto de 0,33: trate isso como teto.

### Receitas de animação

Três pacotes completos, pequenos, para copiar a técnica e não o desenho.

**Ritmos diferentes:** a bandeira a 4 fps e a estrela a 1 fps nunca trocam sempre juntas.

```json
{"format":1,"id":"receita-ritmos","name":"Dois ritmos","bg":"#141a3a","sprites":{
 "bandeira":{"fps":4,"pal":{"m":"#8a4a2c","r":"#e2483d","R":"#a82c3c"},"frames":[
  ["mrrr....","mrrrrrr.","mRRrrrrr","m..RRRRr","m.......","m......."],
  ["mrrrr...","mrrrrrrr","mRrrrrrr","m.RRRR..","m.......","m......."],
  ["mrr.....","mrrrrr..","mRRRrrrr","m...RRrr","m.....RR","m......."]]},
 "estrela":{"fps":1,"pal":{"s":"#8d7bb8","S":"#fff0cf"},"frames":[
  [".s.","sSs",".s."],["...",".S.","..."],["...",".s.","..."]]}},
 "layers":[
  {"type":"sprite","sprite":"estrela","x":30,"y":40,"size":4},
  {"type":"sprite","sprite":"bandeira","x":96,"y":150,"size":6},
  {"type":"text","x":120,"y":70,"font":"bebas","size":64,"align":"center","color":"#fff0cf","text":"{HH}:{MM}"}]}
```

**Vai e volta com desenho espelhado:** duas camadas com o mesmo `period`; cada uma espera fora da tela enquanto a outra atravessa.

```json
{"format":2,"id":"receita-vai-volta","name":"Vai e volta","bg":"#0f3550","sprites":{
 "peixeDir":{"fps":4,"pal":{"o":"#f08a3c","y":"#ffd47a","k":"#10182c"},"frames":[
  ["....ooo..","oo.ooooo.",".oooooko.","oo.yyyoo.","....yyy.."],[".o..ooo..",".o.ooooo.",".oooooko.",".o.yyyoo.",".o..yyy.."]]},
 "peixeEsq":{"fps":4,"pal":{"o":"#f08a3c","y":"#ffd47a","k":"#10182c"},"frames":[
  ["..ooo....",".ooooo.oo",".okooooo.",".ooyyy.oo","..yyy...."],["..ooo..o.",".ooooo.o.",".okooooo.",".ooyyy.o.","..yyy..o."]]}},
 "layers":[
  {"type":"sprite","sprite":"peixeDir","size":4,"motion":{"period":24000,"keys":[
   {"t":0,"x":-40,"y":150},{"t":10000,"x":240,"y":140},{"t":24000,"x":240,"y":140}]}},
  {"type":"sprite","sprite":"peixeEsq","size":4,"motion":{"period":24000,"keys":[
   {"t":0,"x":240,"y":180},{"t":12000,"x":240,"y":180},{"t":22000,"x":-40,"y":172},{"t":24000,"x":240,"y":180}]}},
  {"type":"text","x":120,"y":50,"font":"bebas","size":64,"align":"center","color":"#fff0cf","text":"{HH}:{MM}"}]}
```

**Hora sobre a cena, com neve em laço:** os caminhos começam e terminam fora da tela, então o salto da volta não aparece; a
hora tem uma cópia escura 2 px abaixo como sombra.

```json
{"format":2,"id":"receita-neve","name":"Hora sobre a cena","bg":"#16204a","sprites":{
 "flocos":{"pal":{"n":"#c4d2ee"},"px":["n.......","........","....n...","........",".n......","......n.","........","...n...."]}},
 "layers":[
  {"type":"rect","x":0,"y":150,"w":240,"h":60,"color":"#2a3a6e"},
  {"type":"rect","x":0,"y":210,"w":240,"h":30,"color":"#c4d2ee"},
  {"type":"sprite","sprite":"flocos","size":3,"motion":{"period":9000,"keys":[{"t":0,"x":4,"y":-24},{"t":9000,"x":8,"y":240}]}},
  {"type":"sprite","sprite":"flocos","size":3,"motion":{"period":13000,"keys":[{"t":0,"x":212,"y":-24},{"t":13000,"x":208,"y":240}]}},
  {"type":"text","x":122,"y":38,"font":"outfit","size":52,"align":"center","color":"#070a1c","overlay":true,"text":"{HH}:{MM}"},
  {"type":"text","x":120,"y":36,"font":"outfit","size":52,"align":"center","color":"#fff0cf","overlay":true,"text":"{HH}:{MM}"}]}
```

## Limites

- arquivo de até **16 KB** (formato 2: **24 KB**), até **48 camadas**, cada texto com até **47 bytes** e até **1,5 KB** de textos no pacote;
- o relógio redesenha só o que muda: camadas com `{SS}` ou ponteiro de segundos são redesenhadas a cada segundo — prefira áreas pequenas para elas.

## Testar e publicar

1. Coloque o `.json` em [`faces/`](../faces) e rode `sim/build.sh`: o simulador desenha o pacote, confere o redesenho incremental (`pack-<id>  ok`), grava a prévia `faces/<id>.png` e atualiza `faces/catalog.json`.
2. Para entrar na galeria online, abra um pull request com o `.json`, a prévia e o catálogo atualizado. Mostradores `quartinho` e `globo` são bons pontos de partida: o primeiro muda sozinho com dia, noite e chuva (`when`), o segundo usa os 16 quadros e `motion`.
