# Proposta Técnica: Motor `pxscene` (`PXS1` / `.pxs`) e Compatibilidade com o `smalltv-mod`

> Documento para revisão arquitetural (SmallTV Pomodoro — ESP8266 4M2M, ST7789 240×240).

---

## 1. Objetivo

Viabilizar cenas animadas em pixel art de alta densidade visual — no nível de peças como **“Cliff Top Save Point”** do SLYNYRD — rodando no **ESP8266** com nitidez (`1×` ou `2×`), fluidez (**12–20 FPS**), baixo consumo de RAM e arquivo pequeno no LittleFS, **sem quebrar os mostradores JSON atuais nem fechar as portas para interoperabilidade com o `smalltv-mod` (`giovi321/smalltv-mod#31`)**.

---

## 2. Referência Visual e Decomposição Técnica

- **Referência:** [Cliff Top Save Point — SLYNYRD](https://www.slynyrd.com/gallery-animated/zu4ha2d2a7wol13l24ywk6vfe9viy2)
- **Especificações publicadas na galeria:**
  - Grade lógica: `188 × 256` px (exibida em GIF `564 × 768` com upscale inteiro `3×`)
  - Paleta: **62 cores** (*Bright Future*)
  - Animação: **372 quadros** a `0,08 s/quadro` (`12,5 FPS`, loop de ~29,76 s)

### Por que 372 quadros em GIF pesam, mas em motor de camadas ficam minúsculos

A cena parece gigantesca se armazenada quadro a quadro (~35 MB crus em RGB565 ou centenas de KB/MB em GIF), mas é composta por poucos elementos independentes:

1. **Fundo distante estático:** vale, rio sinuoso, encostas e árvores (1 camada estática).
2. **Camada intermediária em *scroll* contínuo:** banco de nuvens deslizando em diagonal por trás da borda do penhasco (1 faixa/tile com wrap seamless — substitui os 372 quadros de deslocamento).
3. **Primeiro plano estático com transparência:** penhasco, gramado, ruína isométrica e dois pilares (1 camada estática sobrepondo as nuvens).
4. **Efeitos luminosos por *palette cycling / pulse*:** circuitos ciano percorrendo o santuário, orbes esmeralda-ciano pulsando no topo dos pilares e brilho do pad do save-point (0 bytes de quadros extras: anima apenas alterando entradas da paleta em RAM).
5. **Sprite animado pequeno:** personagem central (~24×40 px) com cabelo e capa ao vento + aura nos pés (6–8 quadros curtos em loop).
6. **Partículas leves (opcional/evolutivo):** faíscas subindo sobre os orbes e na aura do save-point.

**Resultado da decomposição:** de centenas de KB / >1 MB em GIF para **~18–35 KB** em formato binário indexado em camadas, além de permitir hora, clima, Pomodoro e condições `when` por cima da cena.

---

## 3. Gargalos Atuais e Orçamento Real do Hardware (ESP8266 4M2M)

### Limites atuais do código

1. **`smalltv-pomodoro/facepack.cpp` (Formatos 1 e 2):**
   - Pixels descritos em ASCII dentro de JSON (teto de `24 KB` de arquivo em `modulos/album.cpp`; `V1_FILE = 16384`).
   - Pico de heap durante o `deserializeJson` (~15 KB mesmo com passadas filtradas).
   - `MAX_SPRITES = 12`, tamanho máximo `32 × 32` px, até **15 cores** por sprite (`sprBits`: 1, 2 ou 4 bpp), `MAX_FRAMES = 16` (`V1_FRAMES = 8`), `fps` de `1` a `10`, teto bruto de `MAX_SPR_BYTES = 8192` B (`V1_SPR_BYTES = 6144` B) em RAM.
   - Sem paleta compartilhada de 256 cores, sem *palette cycling*, sem *scroll/parallax* contínuo (apenas `motion` linear de 2–6 keyframes).
   - Desenho pixel-a-pixel/run-a-run via `G->fillRect()` (`drawLayer`), o que obrigou pacotes como `faces/quartinho.json` a fatiar uma sala de `80 × 64` em 6 tiles de `32 × 32` ampliados em `size: 3`.

2. **`smalltv-pomodoro/album_gif_renderer.h` e `smalltv-pomodoro/modulos/album.cpp`:**
   - GIFs com 372 quadros cheios consomem centenas de KB/MB no LittleFS, demandam ~20,5 KB de heap para o decodificador LZW + buffers e não integram relógio/clima/Pomodoro/`when`.

### Orçamento real do ESP8266 no build atual

Conforme `docs/OTIMIZACOES-1.26.3.md` e `compilar.sh` (`esp8266:esp8266:generic:eesz=4M2M,xtal=160,ip=lm2n`, `build.float=`):

| Recurso | Uso atual | Limite / Total | Margem disponível |
|---|---|---|---|
| **RAM fixa (`DATA+RODATA+BSS`)** | `36.408 B` | `39.936 B` (`LIMITE_RAM`) / `80.192 B` | **~3,5 KB** até a trava de build |
| **Heap livre em operação** | — | ~31 KB livres típicos | Disputado por Wi-Fi, HTTP e `uiOffscreen` (~8 KB) |
| **IRAM** | `59.851 B` (91%) | `65.536 B` | **~5,6 KB** → código novo **não** deve usar `IRAM_ATTR` |
| **IROM (flash de código)** | `577.860 B` (55%) | `1.048.576 B` | **~470 KB** livres (`.bin` = `615.616 B`, `.bin.gz` = `455.759 B`) |
| **LittleFS (4M2M)** | — | `2 MB` (`0x200000–0x3FA000`) | Amplo espaço para cenas binárias |
| **Cadência do loop (`main.cpp`)** | `100 ms` (10 FPS) | `50 ms` (20 FPS) já usado em `THEME_TOMATINHO` | Permite `12–20 FPS` sem alterar o modelo do loop |

---

## 4. O Ponto Crítico: Compatibilidade com o `smalltv-mod`

O `README.md` destaca a proposta de **formato compartilhado de mostradores** com o `smalltv-mod` ([giovi321/smalltv-mod#31](https://github.com/giovi321/smalltv-mod/issues/31)).

### O que NÃO quebra e o que muda de verdade

- **Não quebra:** os mostradores em JSON (`"format": 1` e `"format": 2`) continuam 100% intactos no `facepack.cpp` e compartilháveis com o `smalltv-mod`.
- **O risco:** se o SmallTV Pomodoro introduzir um motor próprio binário (`.pxs`) incompatível com o formato JSON acordado, **os mostradores criados para o novo motor não rodarão no `smalltv-mod`** sem que o `smalltv-mod` também implemente esse decodificador — fragmentando a galeria da comunidade entre dois tipos de pacote.

### Comparativo das 3 arquiteturas possíveis

| Critério | Opção A: Motor próprio `.pxs` acoplado ao Pomodoro | Opção B: Evoluir `facepack.cpp` ("Formato 3" em JSON) | Opção C: `pxscene` aberto com núcleo portável sem dependências *(Recomendada)* |
|---|---|---|---|
| **Compatibilidade JSON v1/v2 (`smalltv-mod#31`)** | Mantém 100% intacta | Mantém 100% intacta | Mantém 100% intacta |
| **Adoção possível pelo `smalltv-mod`** | Difícil (precisa portar código ligado ao Pomodoro/`ui.cpp`) | Média (mas obriga o `smalltv-mod` a implementar um `facepack` muito maior e mais complexo) | **Mais viável:** núcleo `pxscene_core.h` em C/C++11 puro (~500 linhas), zero dependências (`ArduinoJson`/`Adafruit_GFX`/`LittleFS`), só 2 callbacks (`readAt` e `blitRow`) |
| **Pico de RAM na carga** | **~3–6 KB** (sem `ArduinoJson`) | **~15–20 KB** (árvore JSON + base64/RLE ou par `.json` + `.bin`) | **~3–6 KB** (sem `ArduinoJson`) |
| **Tamanho de arquivo / I/O** | 1 arquivo único `.pxs` (~18–35 KB) | Base64 infla +33% no JSON; ou 2 arquivos (risco de dessincronia no upload/delete) | 1 arquivo único `.pxs` (~18–35 KB) |
| **Desempenho de renderização** | **PPU por scanline + `tftPixelsBE`** (15–20 FPS em `120×120 @ 2×`) | Preso a `G->fillRect()` ou exige reescrever o compositor | **PPU por scanline + `blitRow`** (15–20 FPS em `120×120 @ 2×`) |
| **Risco de regressão no `facepack.cpp`** | **Zero** (`facepack.cpp` não é alterado; `sizeof(Layer) == 56` intocado) | **Alto** (1.386 linhas já apertadas; risco de RAM fixa e complexidade de parse) | **Zero** (`facepack.cpp` permanece intocado) |
| **Preview em Web / outros MCUs** | Precisa reimplementar leitor do zero | Já é JSON, mas sem semântica de cena rica | Núcleo `pxscene_core` compila direto em PC, ESP8266, ESP32 e WASM |

**Por que a Opção C responde melhor ao dilema do `smalltv-mod`:**  
Mesmo em texto JSON, o `facepack.cpp` atual já tem **1.386 linhas** fortemente acopladas ao `ui.cpp`, `appdata.h`, `fonts.cpp` e `ui_kit.h`. Para o `smalltv-mod`, adotar um **núcleo binário pequeno, documentado e sem dependências** (`pxscene_core.h`) para cenas artísticas em pixel art é tecnicamente **mais simples** do que acompanhar um "Formato 3" gigante em JSON — e permite rotular claramente na galeria o que é **Mostrador JSON (compatível)** e o que é **Cena Pixel (`PXS1`)**.

---

## 5. Especificação Técnica Proposta — Motor `pxscene` (`PXS1`)

### 5.1 Alvo de Resolução e Escala

- **Modo principal:** `120 × 120` lógico em escala **`2×`** (`240 × 240` físico, pixels perfeitamente nítidos, **14.400 px/quadro** → alvo **15–20 FPS**).
- **Modos adicionais:** `240 × 240` a **`1×`** (**10–15 FPS** com atualização por faixas/regiões) e `80 × 80` a **`3×`** (estilo *Quartinho*).

### 5.2 Estrutura do Arquivo Binário `.pxs` (Little-Endian)

Arquivo único auto-descritivo, validado na abertura por limites rígidos e offsets monotônicos:

1. **Cabeçalho fixo (`Header`):**
   - `magic = "PXS1"` (`4 B`), `version` (`u16`), `flags` (`u16`)
   - `w`, `h` (`u16`: ex. `120×120` ou `240×240`), `scale` (`u8`: `1`, `2` ou `3`), `targetFps` (`u8`: `1..20`)
   - Metadados curtos (`id`, `name`, `desc`, `author`) para geração do `/faces/<id>.txt` usado na lista do painel e rodízio
   - Contagens: `numPalettes`, `numPalOps`, `numLayers`, `numSprites`, `numHud`

2. **Bloco de Paletas:**
   - Paleta base: até **256 cores** em `RGB565 Big-Endian` (`≤ 512 B`). Índice `0` = transparente nas camadas sobrepostas.
   - Variantes opcionais de paleta (ex.: `NIGHT`, `RAIN` — mais `512 B` cada): a mesma cena inteira muda de horário/clima sem duplicar nenhum pixel.

3. **Canais de Animação de Paleta (até 8):**
   - `PAL_CYCLE`: rotaciona uma faixa `[start, count]` a cada `periodMs` (fluxo em circuitos ciano, água corrente, lava/fogo).
   - `PAL_PULSE`: modula por onda inteira uma faixa `[start, count]` entre duas cores `RGB565` (orbes brilhantes, pad do save-point, neon).

4. **Camadas (até 16):**
   - `STATIC_STREAM`: imagem grande codificada em **RLE por linha** com tabela de offsets por linha no arquivo. Lida em streaming direto do LittleFS com **1 único `seek()` por faixa** e buffer pequeno (~1 KB) — **0 B de RAM fixa** para cenários grandes.
   - `SCROLL_PARALLAX`: faixa/tile indexado com velocidade `(vx, vy)` em ponto fixo `8.8 px/s` e wrap modular H/V (nuvens em diagonal, estrelas, névoa).
   - `SPRITE`: referência a sprite RLE multi-quadro (até **64 quadros**, tamanho arbitrário até `w × h`, `fps`, flip H/V, ping-pong, `motion` opcional por keyframes, condição `when`: sempre / dia / noite / chuva / seco / meta / `x.campo`).

5. **HUD / Relógio nativo opcional (até 8 elementos):**
   - Posição `(x, y)`, fonte já embutida no firmware (`outfit`, `bebas`, `righteous`, `pixel`), `size`, `align`, `color`, `overlay` (suavização direto no buffer da faixa), template (`{HH}:{MM}`, `{TEMP}°`, `{WD} {DD}`), condição `when`.
   - *(Observação de portabilidade: mantendo a seção HUD separada no final do arquivo, o `pxscene_core.h` renderiza a cena pura sem depender de fontes, enquanto o firmware do Pomodoro desenha o HUD por cima usando `ui.cpp`/`fonts.cpp`.)*

### 5.3 Pipeline de Renderização (PPU por Scanline)

Em vez de milhares de chamadas `G->fillRect()`:

1. Buffer de 1 linha indexada na pilha (`uint8_t lineIdx[240]` = `240 B`) + `uiRowBuf()` (`480 B` já existente em `ui.cpp`, **0 B extra**).
2. A cada linha lógica `y` da faixa visível:
   - Preenche cor de fundo ou decodifica sequencialmente a linha da camada base em stream.
   - Sobrepõe camadas `SCROLL_PARALLAX`, camadas estáticas recortadas e `SPRITE`s cujo bounding box cruze `y` (índice `0` ignorado).
   - Converte `lineIdx[0..w-1]` pela paleta ativa em RAM (`pal565BE[idx]`), replicando `scale×` no `rowBuf`.
   - Se houver HUD em `overlay` na faixa, mistura as bordas sobre o buffer da faixa antes do envio.
   - Despacha `scale` repetições via `tftPixelsBE` em uma única transação SPI (`startWrite` / `setAddrWindow` / `endWrite`).

### 5.4 Orçamento Estimado (Cena estilo *Cliff Top Save Point* em `120×120 @ 2×`)

- **LittleFS:** ~18–35 KB (um arquivo `.pxs` vs ~800 KB de GIF).
- **RAM fixa:** ~32 B (ponteiros/estado mínimo).
- **RAM dinâmica durante a cena ativa:** ~4–6 KB (paleta `512 B` + descritores `~1 KB` + buffer de stream `1–2 KB` + sprites ativos).
- **IRAM:** `0 B` (100% em flash IROM).
- **IROM (código do motor):** ~10–14 KB (de ~470 KB livres no 4M2M).
- **Custo por quadro completo (`120×120 @ 2×`):** ~25–35 ms (~24 ms de transferência SPI 40 MHz para 240×240 + ~5–10 ms de composição RLE) → **15–20 FPS estáveis** (mais rápido ainda se só faixas sujas forem enviadas quando `px` animado for pequeno).

### 5.5 Integração Mínima no Firmware

- **Carga / Instalação (`/api/faceinstall`, `loadPack`):** detecta os primeiros 4 bytes (`"PXS1"` vs `'{'`), salva `/faces/<id>.pxs` e gera `/faces/<id>.txt` com os metadados — reutiliza `THEME_PACK`, `cfg.facePkg`, `/api/faces`, `/api/facedelete`, prévia de 15 s e rodízio (`/rotation.txt`), com **0 bytes extras na EEPROM**.
- **Despacho (`uiRenderClock` / `main.cpp`):** se cena `.pxs` carregada, chama `pxSceneRender()` e usa `renderMs = 50` (ou `1000 / targetFps`); caso contrário segue o fluxo normal do `facepack.cpp`.
- **Memória compartilhada com o álbum:** libera a cena `.pxs` em `albumMakeRoom()` assim como `facePackUnload()` já faz hoje, e recarrega em `packEnsureLoaded()`.

### 5.6 Ferramenta de PC, Validação e Segurança

- **Empacotador CLI (`scripts/pxs-pack.mjs`):** recebe receita JSON apontando PNGs em camadas, spritesheets ou GIFs, quantiza/unifica a paleta (≤ 256 cores), gera RLE por linha, grava `.pxs` e extrai prévia `.png`.
- **Segurança no loader:** validação rígida de dimensões, limites máximos, offsets dentro do tamanho do arquivo e *bounds check* na decodificação RLE (proteção contra watchdog e arquivos corrompidos).
- **Testes no `sim/`:** renderização da cena no simulador + fuzzer binário nos moldes de `sim/facepack_fuzz.cpp` e `sim/gif_fuzz.cpp`.

---

## 6. Pontos em Aberto para Revisão com o Claude

1. **Estratégia frente ao `smalltv-mod#31`:** vale seguir com a **Opção C** (manter `facepack` JSON v1/v2 como padrão compartilhado e publicar o `pxscene_core.h` + spec `PXS1` abertos como camada opcional de cenas ricas), ou há alguma razão para tentar empurrar isso dentro de um "Formato 3" em JSON?
2. **Núcleo puro vs integrado:** separar `pxscene_core.h` (apenas pixels, paleta, scroll e sprites RLE sem dependências) do wrapper `pxscene_host` (LittleFS + relógio/HUD do Pomodoro) compensa o pequeno desacoplamento extra para facilitar portabilidade futura?
3. **Escopo da v1 do `PXS1`:** faz sentido incluir já na v1 **partículas procedurais leves** (ex.: faíscas/chuva/neve com 16–32 partículas em ~256 B de RAM) ou deixar apenas *palette cycling/pulse* + *scroll parallax* + *sprites RLE* e adicionar partículas na v1.1?
4. **Varredura inteira vs *dirty bands*:** em `120×120 @ 2×` com nuvens em parallax ocupando boa parte da largura, redesenhar a tela toda por scanline (~25–35 ms a 16–20 FPS) é mais simples e previsível do que rastrear caixas sujas — concorda com faixa contínua na v1 e *dirty bands* apenas como otimização opcional quando não houver scroll?
5. **HUD / Relógio por cima da cena:** deixar o relógio desenhado pelo `ui.cpp` apenas nas faixas horizontais que cruzam o texto (reaproveitando `uiOffscreen` / `BufGfx`) ou compor o `vecTextOver` direto sobre o `rowBuf` RGB565 antes do `tftPixelsBE` para evitar duas passadas SPI na mesma linha?
