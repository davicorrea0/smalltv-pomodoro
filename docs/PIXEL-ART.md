# Pixel art para o SmallTV Pomodoro

Técnicas de desenho e animação para sprites e cenas do relógio. As regras dos mostradores (legibilidade da hora, contraste, limites do formato) ficam só nas [diretrizes de design do PACOTES.md](PACOTES.md#diretrizes-de-design); este guia não repete nenhuma delas. Edite com zoom inteiro e vizinho mais próximo, julgue a composição em tamanho real e confira no aparelho.

## Forma, valor e cor

1. **Comece pela silhueta.** Preencha a forma com uma cor e teste no fundo final. Deixe espaço negativo entre partes que precisam ser reconhecidas. Em `tomate_feliz.txt`, a copa, o corpo arredondado e a posição dos olhos sustentam a leitura. Preserve essas relações ao partir para expressões ou acessórios. Combine pixels da mesma função em blocos (clusters). Um ponto sozinho pode ser o brilho do olho, uma estrela ou um floco. Um ponto sem função costuma roubar atenção quando o sprite se move. [Derek Yu — Pixel Art: Basics](https://derekyu.com/makegames/pixelart.html) · [cure — The Pixel Art Tutorial](https://pixeljoint.com/forum/forum_posts.asp?TID=11299)
2. **Trabalhe com rampas curtas.** Comece com 3–5 tons por material importante (sombra, base, luz e, se necessário, transição ou brilho). Reutilize tons entre materiais. Para um sprite pequeno, 4–8 cores visíveis são um bom ponto de partida. Reserve cores adicionais para diferenças que sobrevivem a 1×. Na paleta do tomate, `r/R/h` descrevem sombra, vermelho e brilho. `g/G` separam o volume das folhas, e `k` desenha a expressão. No *hue shifting*, varie o matiz junto com a luminosidade. Sob luz quente e ambiente frio, uma sombra avermelhada pode pender ao violeta e a luz ao coral. Confira os valores em cinza e depois no RGB565. Dois matizes distintos podem empatar em luminosidade ou cair na mesma cor do painel. [Slynyrd — Color Palettes](https://www.slynyrd.com/blog/2018/1/10/pixelblog-1-color-palettes) · [Derek Yu — Common Mistakes](https://derekyu.com/makegames/pixelart2.html)
3. **Ilumine volumes.** Defina fonte principal e direção antes de colocar brilhos. Imagine cada copa ou corpo como massas simples. Mantenha grandes grupos de luz e sombra legíveis e pinte a sombra projetada onde um objeto encosta em outro ou na neve. Na cabana de Inverno, a janela alaranjada funciona como fonte local e contrasta com as sombras frias do ambiente. Evite acompanhar toda a borda do objeto com faixas concêntricas de sombra.
4. **Limpe as linhas antes de suavizar.** Em uma diagonal reta, busque cadência regular, como `2/2/2/2`. Em uma curva, deixe os comprimentos mudarem progressivamente, como `4/3/2/1`. Inspecione quebras como `3/1/3` onde deveria haver continuidade. Com *selout*, escureça a borda onde a forma precisa se separar do fundo e use uma cor da própria rampa do lado iluminado. Com AA manual, coloque poucos pixels intermediários na junção dos degraus que estão duros. Em um sprite que cruza fundos diferentes, prefira AA interno para evitar halo. Confira a linha com fundos dia/noite e em cada quadro. [Derek Yu — Pixel Art: Basics](https://derekyu.com/makegames/pixelart.html) · [Índice de contornos do Lospec](https://lospec.com/pixel-art-tutorials/tags/selectiveoutlining)
5. **Use dithering onde o padrão fizer sentido.** Alterne dois tons próximos em parte de uma região ampla para quebrar uma transição abrupta ou sugerir textura de solo. Confira se o padrão desaparece na distância de uso. Em rosto, texto, borda fina e objetos animados pequenos, prefira massas limpas. Em área animada com textura, mantenha a trama presa ao material de quadro a quadro. Trocar a fase do xadrez a cada quadro produz cintilação. [cure — The Pixel Art Tutorial](https://pixeljoint.com/forum/forum_posts.asp?TID=11299)

## Paisagem e materiais

Separe céu, plano médio e frente com oclusão, escala, detalhe e contraste. Leve os planos distantes na direção da cor do céu e reduza seu contraste. Reserve bordas fortes e detalhes maiores para perto. Confira a profundidade na cena parada. Para sugerir paralaxe no relógio, uma camada de nuvens pode se deslocar pouco e devagar enquanto flocos próximos cruzam mais depressa. Use `motion` em sprites pequenos. Afaste os percursos da hora e esconda a emenda do trajeto fora da tela quando houver reposicionamento. [Slynyrd — Landscape Backgrounds](https://www.slynyrd.com/blog/2026/5/27/pixelblog-62-landscape-backgrounds) · [Slynyrd — Parallax Scrolling](https://www.slynyrd.com/blog/2019/11/12/pixelblog-23-parallax-scrolling)

| Elemento | Como desenhar e animar | Onde conferir no SmallTV |
| --- | --- | --- |
| Céu e faixas | Comece com 3–5 faixas largas de valor próximo. Reserve a região mais calma para os dígitos. Faça as faixas estreitarem perto do horizonte se isso ajudar a sugerir distância. Examine as divisões com brilho baixo. Onde virarem listras chamativas, reduza o salto de valor ou use textura esparsa fora da leitura da hora. | Compare o céu atrás da hora nos mostradores com cena, como `faces/inverno.json`. |
| Nuvens | Una massas arredondadas de tamanhos variados e dê uma base comum. Use uma sombra larga para unir o volume. Nuvens distantes podem ser mais rasas e ter menos contraste. Para derivar, desloque a massa de forma coesa. | Compare a pequena silhueta de `nuvem` em `faces/8bit-verde.json` com o espaço de céu ao redor. |
| Água | Apresente a superfície com reflexos horizontais. Encurte e aproxime as ondulações junto ao horizonte. Faça um reflexo alongar e encurtar enquanto se desloca na direção da corrente. Na água calma, deixe a maior parte do plano fixa. | `faces/koi.json` e `faces/mare.json` servem para estudar reflexos e movimento junto à hora. |
| Neve | Use branco reservado para faces iluminadas e azul ou violeta para sombra, especialmente sob beirais. Dê continuidade à trajetória dos flocos. Use menos contraste nos distantes e varie posição, escala e período entre planos. | `faces/inverno.json` tem o sprite `neve` ao lado da `cabana` e do `pinheiro`. |
| Fogo | Fixe a base, desenhe a massa quente em volta de um núcleo claro e faça as pontas nascerem, afinarem e se romperem para cima. Fagulhas podem se desprender, perder brilho e desaparecer. Faça a luz atingir superfícies vizinhas com amplitude pequena e sem clarear a tela inteira. | `faces/fogueira.json` tem chama em seis quadros e camada própria de fagulhas. |

Referências para os efeitos. [Pedro Medeiros — Pixel Art Tutorials](https://saint11.art/blog/pixel-art-tutorials/) · [Slynyrd — Texture](https://www.slynyrd.com/blog/2018/2/15/pixelblog-2-texture) · [Slynyrd — Water in Motion](https://www.slynyrd.com/blog/2018/10/12/pixelblog-10-water-in-motion)

## Animação para um relógio de mesa

Faça primeiro as poses que contam a ação e marque uma âncora estável. **Antecipação** prepara o gesto, como a leve compressão antes de um pulo. **Squash and stretch** muda a proporção para mostrar peso e velocidade. Preserve a sensação de volume alargando um pouco o corpo quando ele baixar. **Ease** vem do espaçamento entre quadros ou da permanência de uma pose. No pulo, desloque mais pixels no meio da subida e menos no ápice. **Overlap** dá atraso a partes que reagem, como as folhas do Tomatinho assentando um quadro depois do corpo. Olhos e bochechas conservam sua relação com a face. Compare `faces/tomate-pulando.json` para a pose do salto e `assets/tomate_fim.txt` para o confete. [John Lasseter — Principles of Traditional Animation](https://users.cs.northwestern.edu/~animation/Lasseter_1987.pdf) · [Slynyrd — Intro to Animation](https://www.slynyrd.com/blog/2018/8/19/pixelblog-8-intro-to-animation)

| Ciclo | Ponto de partida no SmallTV |
| --- | --- |
| Respiração | 4–8 quadros a 2–4 fps. Faça subir um pequeno bloco no peito ou no contorno, segure o extremo e volte. Preserve olhos, base e sombra de contato quando o movimento se limitar à respiração. |
| Piscada | 2–3 desenhos (aberto, fechado ou meio fechado, aberto). Comece com 8–10 fps na sequência, mantendo o fechado por um quadro e usando poses abertas repetidas para dar intervalo. Por exemplo, um ciclo de 16 quadros a 8 fps dura 2 s. Um intervalo maior exige um ciclo mais lento ou lógica externa de disparo. |
| Caminhada | 6–8 quadros a 6–8 fps. Desenhe contatos, passagem e mudança de peso. Durante o apoio, combine o deslocamento do personagem com o pé plantado para evitar patinar. |
| Água, neve, nuvens e fogo | 4–8 quadros a 2–6 fps para pequenas mudanças de forma. Para deslocamento contínuo, use `motion` com posição inteira e ajuste período e distâncias. Deixe o plano que passa perto dos números especialmente calmo. |

As faixas são pontos de partida para esta tela. A duração de um loop é `quadros / fps` e o `fps` do facepack é fixo por sprite. Para segurar uma pose, repita o quadro e conte a repetição na memória. Teste a cadência no simulador e no aparelho, pois a amostragem pode mostrar alguns quadros por um tique a mais. [Slynyrd — Motion Cycles](https://www.slynyrd.com/blog/2020/1/23/pixelblog-25-motion-cycles) · [Animação de sprites no SmallTV](PACOTES.md#sprites-animados)

**Subpixel animation** é uma técnica de desenho. Redistribua os tons de borda para sugerir um deslocamento menor que um pixel do sprite. Em uma respiração, mova um pequeno grupo de tons médios antes de mover a borda inteira. Use uma cor intermediária que também faça sentido nos quadros vizinhos. Para evitar tremedeira, alinhe os pivôs, compare quadros com *onion skin*, mantenha o caminho coerente e acompanhe o mesmo brilho ou detalhe através do ciclo. Ao revisar a emenda, rode a sequência em velocidade real por pelo menos três voltas e depois avance quadro a quadro. Se um pixel alterna A/B/A em área parada, confira se ele descreve movimento, brilho ou expressão. [Pedro Medeiros — Character Idle, no Lospec](https://lospec.com/pixel-art-tutorials/character-idle-by-pedro-medeiros) · [Pedro Medeiros — Coleção de tutoriais](https://saint11.art/blog/pixel-art-tutorials/)

## Escrever sprites como linhas de texto

No pacote, cada quadro é uma lista de linhas, um caractere por pixel. Para quem escreve o desenho direto no `.json`:

1. **Planeje a grade antes.** Cena inteira: 80 × 80 com `size` 3. Protagonista: de 12 × 12 a 24 × 24. Todas as linhas e todos os quadros com o mesmo comprimento.
2. **Silhueta primeiro, com uma letra só.** Se o objeto não for reconhecido chapado, mais cor não resolve. Curvas descem em passos que mudam aos poucos (larguras 3, 4, 5, 6, 7, 7, 6, 4), nunca em escada irregular.
3. **Depois a luz.** Escolha uma direção. Cada material ganha 3 tons: sombra do lado oposto, base e um filete de luz na borda iluminada. A sombra puxa para o roxo ou azul e a luz para o amarelo, em vez de só escurecer e clarear a mesma cor.
4. **Contorno colorido** (o tom mais escuro do próprio material), e só onde a forma encosta num fundo parecido.
5. **Perspectiva do ar.** O que está longe usa a cor do céu misturada, com menos contraste; o que está perto é mais escuro e mais detalhado.
6. **Animação:** copie o quadro e mude poucos pixels. A base não anda. De 4 a 8 quadros com um quadro de antecipação ou de pausa ficam melhores que 2 que só se alternam.
7. **Espelhar** é inverter cada linha, e corrigir a luz depois.
8. **Confira cada quadro ampliado** sobre o fundo real antes de montar a cena. No MCP: `preview_package` com `view: "sprites"`.

Exemplo, uma xícara 10 × 8 com luz da esquerda (`l` luz, `b` base, `s` sombra, `k` contorno):

```
..........
.kkkkkk...
.klbbbskk.
.klbbbsk.k
.klbbbsk.k
.klbbsskk.
..kbbssk..
...kkkk...
```

## Do arquivo ao simulador

- Em `assets/*.txt`, `.` é transparência. Use `paleta tomate` para importar a paleta, `cor` para ajuste local, `quadro` para separar os desenhos e `ms` para a duração uniforme. `fundo` só afeta a folha de prévia. Veja [o gerador](../assets/gerar.js) e [a paleta do Tomatinho](../assets/paletas/tomate.txt).
- No facepack, use `px` ou `frames`, `pal`, `fps`, `motion` e `when`. Quantidade de sprites, cores, quadros, fps e bytes: só em [Formato 2 e limites](PACOTES.md#formato-2-firmware-1260). Para economizar, reduza a área transparente mantendo a âncora comum, reaproveite sprites nas camadas e use `motion` para deslocar formas estáveis.
- Rode o lint nos sprites e no JSON. Depois, rode `sh sim/build.sh` para gerar as prévias e conferir o redesenho incremental. Veja os estados no aparelho à distância de uso, incluindo brilho baixo. [Simulador e checklist de instalação](PACOTES.md)

## Checklist do sprite

- [ ] Identifico o personagem e o gesto pela silhueta a 1×. O Tomatinho mantém as proporções, a copa e a expressão características.
- [ ] Sombra, base e luz continuam distintas em cinza e em RGB565. A luz tem direção e os contornos se separam dos fundos previstos.
- [ ] Degraus têm cadência. AA, dithering e pixels isolados cumprem uma função. Transparência e símbolos da paleta estão corretos.
- [ ] A âncora permanece estável. Preparação, gesto e assentamento têm duração adequada. Confira A/B/A, a emenda último→primeiro, o avanço quadro a quadro e a velocidade real.
- [ ] O total de cores e o tamanho de quadro cabem nos limites do PACOTES.md.

## Checklist da cena

- [ ] A hora é o primeiro elemento que reconheço a 2 m, à luz do dia e com brilho baixo. Data, clima e timer continuam legíveis.
- [ ] Reconheço o motivo em uma imagem estática. Fundo, plano médio e frente se separam por valor, escala e oclusão.
- [ ] Um movimento domina. O restante tem amplitude, contraste e ritmo menores. Flocos, nuvens e reflexos preservam direção e profundidade.
- [ ] Examinei início, meio, emenda e sobreposição dos ciclos. Avaliei estados de foco, dia, noite, chuva e sem dados quando aplicáveis.
- [ ] Conferi o orçamento de sprites, FPS e memória. Gerei a prévia a 240×240 e comparei o trecho atrás da hora com os movimentos mais claros da cena no aparelho.
