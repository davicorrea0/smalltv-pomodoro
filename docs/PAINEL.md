# O painel do relógio

O painel abre no navegador, pelo endereço do relógio (por exemplo `http://smalltv.local`). No computador as abas ficam
numa barra à esquerda; no celular, embaixo. São cinco: **Relógio**, **Miniapps**, **Foco**, **Fotos** e **Ajustes**. Tudo
o que você muda é salvo na hora, sem botão de salvar.

As imagens abaixo são do painel da versão em desenvolvimento, com dados de exemplo.

## Relógio

Escolha o que aparece na tela do relógio.

| Computador | Celular |
| --- | --- |
| ![Aba Relógio no computador: mostrador atual à esquerda, filtros e mostradores à direita](img/painel/relogio-desktop.png) | <img src="img/painel/relogio-celular.png" width="300" alt="Aba Relógio no celular"> |

- **Mostrador atual**: a prévia do que está na tela agora, com o nome e a descrição. Nos mostradores LCD aparece a chave
  do tom verde.
- **Aparência**: cor dos números, formato 12 h, o que mostrar (só o relógio, o álbum de fotos ou os dois alternando),
  segundos por foto, de quanto em quanto tempo trocar de mostrador e o **rodízio** (quais mostradores entram na troca).
- **Filtros**: todos, nativos, baixados, animados e por estilo (digital, pixel art, analógico, retrô, esportivo).
- **Nativos** e **Baixados**: toque num mostrador para ver no relógio por 15 s, usar, pôr no rodízio ou remover.
- **Mais mostradores**: a galeria online, o editor (**Criar mostrador**) e a instalação de um arquivo `.json`.

## Miniapps

Miniapps são telas que mostram dados de fora, como a lavadora, as luzes ou o uso de IA. Quem manda os dados é o Home
Assistant (ou um programa seu). A aba segue o mesmo desenho da aba Relógio.

| Computador | Celular |
| --- | --- |
| ![Aba Miniapps no computador: miniapp na tela, Home Assistant e rodízio à esquerda; instalados e exemplos à direita](img/painel/miniapps-desktop.png) | <img src="img/painel/miniapps-celular.png" width="300" alt="Aba Miniapps no celular"> |

- **Miniapp na tela**: o que está no relógio agora. Fora da tela, mostra o último que esteve lá (lembrado neste
  navegador) ou o primeiro instalado. Diz quais campos ele lê e se há dados chegando ("recebendo dados" ou "sem dados
  agora"). Toque para abrir os detalhes.
- **Home Assistant**: a chave de escrita (criar, trocar, copiar, desligar) e o que chegou, campo por campo, com quanto
  tempo cada valor ainda vale. Receita completa em [HOME-ASSISTANT.md](HOME-ASSISTANT.md).
- **Rodízio**: o mesmo intervalo e a mesma lista dos mostradores; o cartão diz quais miniapps estão nela.
- **Filtros**: todos, com dados e sem dados (aparecem com dois ou mais miniapps).
- **Instalados**: blocos como os dos mostradores. Toque para ver no relógio, usar, pôr no rodízio ou remover; a folha
  mostra também os estados do miniapp (pronta, erro, sem dados...).
- **Exemplos**: lavadora, luzes, tomadas e uso de IA, prontos para instalar com um toque (o painel baixa o `.json` e a
  capa do GitHub). As receitas do Home Assistant de cada um estão em [exemplos/](exemplos/README.md).
- **Mais miniapps**: instalar de um arquivo e o [guia de design dos miniapps](DESIGN-MINIAPPS.md).

| Sem nenhum miniapp | Detalhes de um exemplo |
| --- | --- |
| <img src="img/painel/miniapps-vazio-celular.png" width="300" alt="Aba Miniapps vazia no celular, com os exemplos"> | <img src="img/painel/miniapps-exemplo-celular.png" width="300" alt="Folha do exemplo Lavadora com os estados e o botão de instalar"> |

## Foco

O Pomodoro: começar, pausar, pular e acompanhar o dia.

| Computador | Celular |
| --- | --- |
| ![Aba Foco no computador: timer e sessões à esquerda, números do dia, horta e conquistas à direita](img/painel/foco-desktop.png) | <img src="img/painel/foco-celular.png" width="300" alt="Aba Foco no celular, nas sessões"> |

- **Timer**: foco, pausa e pausa longa, com zerar, tocar/pausar e pular. Os pontos mostram os focos até a pausa longa.
- **Sessões**: conjuntos de tempos prontos (por exemplo, 3 focos de 50 min). Tocar numa sessão troca os tempos e já
  começa. **Editar sessões** cria até 8, cada uma com nome, foco, pausas, a cada quantos focos vem a pausa longa e
  quantos focos tem (0 = sem fim).
- **O que vou fazer no foco**: ler, estudar, programar, tarefas ou desenhar; o ícone aparece no relógio.
- **Números do dia**: focos hoje, meta, minutos focados e dias seguidos na meta.
- **Horta**: um quadrado por dia do último ano; vermelho é meta batida. **Compartilhar meu dia** gera um cartão em pixel
  art.
- **Conquistas** e **Tempos** (foco, pausas, pausa longa a cada, focos por sessão, meta diária, início automático).

<img src="img/painel/foco-sessoes-celular.png" width="300" alt="Editar sessões: nome e os cinco números de cada sessão">

## Fotos

| Computador | Celular |
| --- | --- |
| ![Aba Fotos no computador](img/painel/fotos-desktop.png) | <img src="img/painel/fotos-celular.png" width="300" alt="Aba Fotos no celular"> |

- A barra mostra o espaço usado. Toque numa foto para mostrar agora ou apagar.
- **Enviar fotos ou GIFs**: fotos são recortadas para 240×240 no navegador; GIFs vão como estão (o painel avisa acima de
  240×240 e recusa acima de 480×480).
- **Ver o que ocupa espaço**: tudo o que está na memória de arquivos, por tipo, com o que dá para apagar.
- Para exibir as fotos, escolha "Álbum" ou "Alternar" em Relógio › Aparência.

## Ajustes

![Aba Ajustes no computador, com todos os cartões em duas colunas](img/painel/ajustes-desktop.png)

| Cartão | O que tem |
| --- | --- |
| **Idioma** | Português, inglês, espanhol, alemão, russo e francês, no painel e no relógio. |
| **Alexa** | Controle pela Alexa (o relógio aparece como três lâmpadas), situação da conexão e os avisos de fim do foco e da pausa (endereços chamados pelo relógio, com teste). |
| **Clima** | Mostrar clima, °F, aviso de chuva e a cidade (busca pelo nome). |
| **Brilho** | Brilho, brilho noturno (pelo sol ou por horário), brilho à noite e cor quente à noite, com prévia. |
| **Tela do aparelho** | Ordem de cor, inverter cores, girar 180°, teste de cores e o ajuste anti-fantasma. |
| **Data e hora** | Fuso horário pela lista ou pela cidade do clima; regra POSIX em Avançado. |
| **Sistema** | Senha do painel, versões de teste, backup e restauração, atualizar firmware e resetar o Wi-Fi. |
| **Memória** | Barras da flash (programa, livre para atualizar, arquivos, sistema) e da RAM. |
| **Diagnóstico** | Há quanto tempo está ligado, motivo do último reinício, Wi-Fi, memória, gráficos dos últimos minutos e **Copiar diagnóstico** (sem dados pessoais). |
