# Mostrador Tomatinho animado (`faces/tomatinho.json`)

Mostrador declarativo no [formato 2](PACOTES.md#formato-2-firmware-1260) (firmware `1.26.0` ou superior, sem mudanças no firmware) que combina o **Tomatinho canônico `16 × 15`** do projeto com o palco fosco, linha de chão, barra de progresso e relógio inspirados nos mascotes da issue #178 (`feat/tokensmall-mascotes` → `sim/gerar_tokensmall_grande.py`).

- Pacote pronto: [`faces/tomatinho.json`](../faces/tomatinho.json)
- Gerador fonte: [`sim/gerar_tomatinho.py`](../sim/gerar_tomatinho.py)
- Prévia estática: [`faces/tomatinho.png`](../faces/tomatinho.png)
- Prévia animada dos 4 estados: [`img/tomatinho/tomatinho.gif`](img/tomatinho/tomatinho.gif) e a tira [`img/tomatinho/tomatinho-estados.png`](img/tomatinho/tomatinho-estados.png)

![Tomatinho: dia, chuva, meta e noite](img/tomatinho/tomatinho.gif)

## Regras visuais do personagem canônico

O desenho do Tomatinho segue rigorosamente a grade e as cores originais de [`assets/paletas/tomate.txt`](../assets/paletas/tomate.txt) e dos sprites `assets/tomate_*.txt` em **`size: 4`** (`16 × 15` células → **64 × 60 px** na tela, mesma escala usada em [`docs/tomato-scene.png`](tomato-scene.png)):

| Símbolo | Cor | Papel |
|---|---|---|
| `R` | `#e8402f` | corpo do tomate |
| `r` | `#a8261e` | contorno e sombra inferior |
| `h` | `#ff9178` | brilho superior esquerdo |
| `G` | `#60c454` | folhas do cálice |
| `g` | `#2e8034` | contorno das folhas |
| `k` | `#280e0c` | olhos e boca |
| `p` | `#ffa0a0` | bochechas |
| `w` | `#ffffff` | brilho nos olhos, óculos e respingos |
| `m` | `#7a1010` | interior da boca aberta |

Para preservar a identidade do personagem ao animar:

- **Formas elásticas sobre o corpo `16 × 15`:** a animação usa variações manuais com a mesma paleta e cálice embutido — `TOMATE_BASE` (`16 × 15`), `SQUISH_18x14` (`18 × 14`), `STRETCH_16x16` (`16 × 16`), `SQUASH_20x12` (`20 × 12`) e `STRETCH_14x17` (`14 × 17`).
- **O que evitar:** não inventar pernas/botas, braços pontudos, coroa solta ou degradês extras fora da paleta; na variação das folhas (`_abanar_folhas`), evitar pixels soltos acima da curva da cabeça que lembrem "orelhas"; nos bracinhos de comemoração (`_bracinhos_festa`), conectar o ombro diretamente com pixel `R` sem fresta de 1 célula.

## Layout, prioridade e estados ativos

### Palco e informações

- **Fundo e chão:** parede fosca `#24201f`, linha do chão `#3a3936` em `y = 148` e sombra `#151514` (`x = 88, y = 150, w = 64, h = 3, r = 1`).
- **Topo:** `{WD} {DD} {MON}` (`pixel` 2, `#8A8A82`, `x = 12, y = 12`) e `{STREAK}d` (`pixel` 2, `align: "right"`, `#E8964A`, `x = 228, y = 12`, `when: "streak"`).
- **Rodapé:** barra `value: "focos"` (`x = 12, y = 160, w = 216, h = 6, r = 3`, `#E8402F` sobre trilho `#3a3936`, sobreposta em verde `#60C454` quando `when: "goal"`), hora `{HH}:{MM}` (`bebas` 50, `#F2EFE6`, `x = 12, y = 174`, `bg: "#24201f"`), rótulo `FOCOS` / `FOCUS` / `FOCOS` (`when: "nogoal"`, `#8A8A82`) ou `META!` / `GOAL!` / `META!` (`when: "goal"`, `#60C454`) em `pixel` 2 e contador `{FOCOS}/{META}` em `pixel` 3 (`x = 228, y = 198`).

### Prioridade dos estados (`night > rain > goal > day`)

Como cada camada no formato 2 aceita apenas uma condição `"when"`, os estados mutuamente exclusivos usam camadas empilhadas em ordem de prioridade separadas por um retângulo opaco de cobertura `COV` (`x = 46, y = 28, w = 148, h = 120`, cor `#24201f`). O gerador garante por `assert` que todos os sprites e todos os *keyframes* de `motion` permanecem estritamente dentro de `COV`.

| Ordem / `when` | Sprites | Grade / Quadros / FPS | Comportamento |
|---|---|---|---|
| 1. `day` | `trab`, `rosto` | `18 × 16` (8q @ 8 fps) + `12 × 7` (16q @ 4 fps) | Pulinho elástico de 6 px (`period: 1000`) com ciclo de 16 expressões (`"cccBcRRcLLfffWrB"`: feliz, piscada, olhando para os lados, focado, piscadinha e relax) acompanhado por `motion` de 6 chaves. |
| 2. `goal` | `COV`, `confete`, `festa` | `24 × 8` (4q @ 6 fps) + `22 × 19` (8q @ 8 fps) | *Squash* (`20 × 12`) → *stretch* (`14 × 17`) com bracinhos curtos e pulo alto de 22 px sob confete colorido. |
| 3. `rain` | `COV`, `gotas`, `chuva_tom`, `gc` | `26 × 14` (4q @ 8 fps) + `20 × 16` (4q @ 4 fps) + `22 × 9` (2q @ 4 fps) | Tomate com cabo e gancho J alinhado à cúpula amarela em sincronia no mesmo `balanco` (`period: 1200`). As gotas no centro (`GOTAS_MEIO`) param acima de `y = 8` atrás da cúpula, enquanto as laterais (`GOTAS_LADO`) caem até embaixo. |
| 4. `night` | `COV`, `dorme`, `zz` | `18 × 15` (2q @ 1 fps) + `5 × 5` (1q em `size: 3` e `size: 2`) | Tomate dormindo (`tomate_dormindo.txt` + `SQUISH_18x14`) com `respira` (`period: 2400`) e dois `Z` subindo em diagonal. |

## Orçamento no formato 2

| Recurso | Usado em `tomatinho.json` | Limite no `facepack.cpp` |
|---|---|---|
| Camadas | 23 | 48 |
| Sprites distintos | 9 | 12 |
| Tamanho cru de sprites (`4 + 30 + nf × ⌈w·h/2⌉`) | 6.035 B | 8.192 B |
| Memória compactada na RAM (`facePackSpriteBytes()`) | 3.537 B | — |
| Camadas com `motion` | 10 | 12 |
| Tamanho do arquivo `.json` | 18.279 B | 24.576 B |
| `desc` em português | <= 63 B UTF-8 | 63 B |

## Como regerar e validar

1. Regerar o pacote declarativo (executa verificações de limites e caixa envolvente de `COV`):

```sh
python sim/gerar_tomatinho.py
```

2. Validar o redesenho incremental, gerar a prévia [`faces/tomatinho.png`](../faces/tomatinho.png) e atualizar [`faces/catalog.json`](../faces/catalog.json):

```sh
sh sim/build.sh
```

> **Nota no Windows:** se o Git Bash retornar `./sim.exe: Permission denied` logo após o link pelo `zig c++`, execute `.\sim.exe` e `node catalog.js` diretamente no PowerShell dentro de `sim/`.

## Variante reativa ao PC (`sim/apps-seeds/pc-tomate.json`)

O miniapp do [tomate reativo](../miniapps/tomatepc/README.md) usa o mesmo Tomatinho e o mesmo palco. Ele é gerado por [`sim/gerar_tomatinho_pc.py`](../sim/gerar_tomatinho_pc.py), que reaproveita as formas deste gerador. Os estados vêm do `when` em `x.pc_st`. Os valores são exclusivos entre si, então cada estado tem as próprias camadas, sem retângulo de cobertura. Precisa do firmware 1.27 (dados `x.*`) e fica fora de `faces/` e do catálogo.

| `pc_st` | Cena | Rótulo (pt) |
|---|---|---|
| sem dados | dormindo, respirando | `PC OFF` (e a data no topo) |
| `OK` | o dia deste mostrador (pulinho e 16 expressões) | `PC OK` |
| `FOCO` | concentrado (`tomate_focado`) com o notebook rolando código, respirando | `FOCO` |
| `CALL` | a mesma cena, parada | `CALL` |
| `DISTR` | ofegante, tremendo, com gota de suor | `VOLTA!` |
| `QUENTE` | ofegante com gota de suor, respirando | `QUENTE` |
| `AFK` | bocejo | `AUSENTE` |
| `MUSICA` | fone com arco fino (as folhas aparecem), balanço no compasso, notas subindo | `MUSICA` |
| `IA` | determinado ao lado da chama | `IA` |
| `FESTA` | pulando ao lado da chama | `FEITO!` |

No topo ficam `{x.pc_tit}` e `{x.pc_sub}`. No rodapé ficam a barra de `x.pc_pct`, a hora, o rótulo do estado na cor dele e `{FOCOS}/{META}`. Orçamento: 37 de 48 camadas, 12 de 12 sprites, 7.086 de 8.192 B crus, 12 de 12 `motion`, 11 de 12 referências `x.`, 23.685 de 24.576 B.

![Tomatinho reagindo ao PC: os 10 estados](img/tomatinho/pc-tomate-estados.png)

## Novos estados prototipados (catálogo para expansão)

Em `sim/out/` (fora do git), foram prototipados e renderizados pelo motor real `facepack.cpp` 8 novos estados em pacotes independentes (`sim/out/gerar_estados_preview.py` → `sim/out/tom_estados/*.json`), todos validados em 24 quadros com 0 divergências entre renderização incremental e quadro cheio:

| Prévia | Estado | Descrição | Assets reutilizados | Sprites / Crus / RAM |
|---|---|---|---|---|
| `01_musica` | `MUSICA` | Fone com arco fino mantendo as folhas visíveis, *squish* no compasso e notas musicais subindo | — | 2 sprites / 744 B / 521 B |
| `02_foco` | `FOCO` | Expressão concentrada com código rolando no notebook (apoiado no chão em `y = 106`) | `assets/notebook.txt`, `assets/tomate_focado.txt` | 2 sprites / 1.508 B / 894 B |
| `03_cafe` | `CAFE` | Expressão relaxada respirando ao lado da xícara com vapor | `assets/cafe.txt`, `assets/tomate_relax.txt` | 2 sprites / 818 B / 518 B |
| `04_bocejo` | `SONO` | Sequência de bocejo esticando e voltando a cochilar | `assets/tomate_dormindo.txt` | 1 sprite / 1.186 B / 670 B |
| `05_suor` | `SUOR` | Expressão ofegante tremendo lateralmente com gota de suor | — | 2 sprites / 632 B / 316 B |
| `06_oculos` | `SOL` | Reflexo diagonal varrendo as lentes + estrela piscando | `assets/tomate_oculos.txt` | 2 sprites / 814 B / 682 B |
| `07_cachecol` | `FRIO` | Tomate tremendo no frio com ponta do cachecol balançando e neve | `assets/tomate_cachecol.txt` | 2 sprites / 1.156 B / 835 B |
| `08_chama` | `SEQ 5d` | Tomate determinado pulando ao lado da chama da sequência | `assets/chama.txt` | 2 sprites / 820 B / 624 B |

### Caminhos possíveis de integração

Como os `when` nativos do formato 2 reagem apenas a `day`, `night`, `rain`, `dry`, `weather`, `noweather`, `goal`, `nogoal`, `streak` (além de campos `x.*`), há três caminhos principais para levar esses estados ao relógio:

1. **Rotina automática no `day`:** alternar estados em laço usando *keyframes* temporizados de `motion` (até `60.000 ms`) dentro do orçamento de 12 sprites / 8.192 B crus.
2. **Pacotes variantes temáticos:** derivados enxutos a partir do mesmo palco (por exemplo, focado em música/lofi, estudo/dev ou clima/frio).
3. **Miniapp interativo (`x.estado`):** enviar o estado atual (`MUSICA`, `FOCO`, `CAFE`, etc.) via `POST /api/apps/data` a partir do PC ou do Home Assistant (ver [HOME-ASSISTANT.md](HOME-ASSISTANT.md)).
