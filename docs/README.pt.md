<p align="center">
  <img src="logo.svg" alt="Smalltv Pomo Desk" width="96" />
</p>

<h1 align="center">Smalltv Pomo Desk</h1>

<p align="center">
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/actions/workflows/firmware.yml"><img src="https://github.com/davicorrea0/smalltv-pomodoro/actions/workflows/firmware.yml/badge.svg?branch=main&amp;event=push" alt="Build"></a>
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/releases/latest"><img src="https://img.shields.io/github/v/release/davicorrea0/smalltv-pomodoro?label=vers%C3%A3o&amp;color=ff5a47" alt="versão"></a>
  <a href="../LICENSE"><img src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0-blue.svg" alt="GPL-3.0"></a>
  <img src="https://img.shields.io/badge/plataforma-ESP8266%20%7C%20SmallTV%20Ultra-informational" alt="ESP8266, SmallTV Ultra">
</p>

<p align="center">
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/releases/latest"><img src="https://img.shields.io/badge/Baixar-ff5a47?style=for-the-badge&amp;logo=github&amp;logoColor=white" alt="Baixar"></a>
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/docs.html"><img src="https://img.shields.io/badge/Ler_a_documenta%C3%A7%C3%A3o-161a20?style=for-the-badge&amp;logo=readthedocs&amp;logoColor=white" alt="Ler a documentação"></a>
</p>

**Firmware de código aberto para o GeekMagic SmallTV Ultra (ESP8266), que não para de crescer.** Timer de foco, muitos mostradores animados, clima, álbum de fotos e GIFs e miniapps do Home Assistant, em nove idiomas (incluindo pacotes baixáveis) e com atualizações assinadas. Sem conta, sem nuvem e sem cabo para instalar. O tomate em pixel art é o mascote.

<!-- GIF gerado pelo simulador do firmware (mesmo código de desenho do relógio, ampliado 2x sem suavizar). Quando houver o vídeo do relógio real, troque docs/hero-pt.gif (mesmo nome) e ponha o link do vídeo abaixo. -->
<p align="center"><img src="hero-pt.gif" width="327" alt="Simulação do SmallTV Ultra com o SmallTV Pomodoro, em sequência: um foco termina e começa a pausa curta; o Mundo rola para o Flip (virando o minuto); depois os mostradores animados da 1.26.0: Globo, Quartinho, Koi e duas cenas de naves"></p>

<p align="center"><sub>Gerado pelo simulador do firmware: o mesmo código de desenho do relógio, pixel por pixel.</sub></p>

<p align="center">
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/galeria.html"><img src="https://img.shields.io/badge/Ver_os_mostradores-ff5a47?style=for-the-badge&amp;logo=probot&amp;logoColor=white" alt="Ver os mostradores"></a>
</p>

<p align="center"><sub>
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/docs.html#primeiros-passos">Guia de instalação</a> ·
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/versoes.html">Versões</a> ·
  <a href="../README.md">In English</a>
</sub></p>

## Por quê

- **Fácil de usar, direto no navegador.** Não precisa ser técnico nem saber programar. Abra o painel no celular ou no computador para experimentar um mostrador no relógio antes de trocar, iniciar uma sessão de foco ou adicionar um miniapp. As mudanças são salvas na hora, e Wi-Fi e diagnóstico ficam em Ajustes. [Veja o painel no computador e no celular](PAINEL.md).
- **Um timer de foco que não é o celular.** Um anel de progresso, o horário de término e um tomate que reage: focado no trabalho, com um café na pausa, dormindo quando pausado e pulando quando a fase acaba. O relógio guarda um ano de focos por dia, e uma planta cresce com a sua sequência até o tomate dourado.
- **Instala sem cabo.** Você envia o arquivo pela própria página de fábrica do relógio, como uma atualização comum. Algumas unidades precisam antes de um carregador pequeno ([detalhes](#instalar)).
- **Atualizações confiáveis.** As atualizações pela rede são assinadas (RSA-2048) e o relógio confere o arquivo inteiro antes de trocar. Se algo ainda der errado, o **modo de recuperação sem botão** (ligar e desligar 3 vezes) deixa regravar.
- **Muitos mostradores, cada um num arquivo pequeno.** Um conjunto já vem embutido e diversos outros estão na [galeria](https://davicorrea0.github.io/smalltv-pomodoro/galeria.html), que se instalam pelo painel sem atualizar o firmware.
- **No seu idioma.** Português, inglês e espanhol já vêm embutidos, com francês, alemão e russo em teste — além de pacotes baixáveis para a tela em chinês (中文), coreano (한국어) e turco (Türkçe) em teste. Dias, meses e mensagens são traduzidos, e a tela mostra letras acentuadas. Fala outro idioma? Venha ajudar a revisar as traduções ou adicionar o seu idioma na [issue #152](https://github.com/davicorrea0/smalltv-pomodoro/issues/152) (ou veja [Como contribuir](#como-contribuir)). O painel funciona no celular e no computador, com um pequeno [jogo do foco](https://davicorrea0.github.io/smalltv-pomodoro/jogo.html) (sequência, horta, conquistas, cartão do dia) e um álbum de fotos e GIFs.

## É o meu aparelho?

| Aparelho | Chip | Funciona? |
|---|---|---|
| **GeekMagic SmallTV Ultra** | ESP8266 | ✅ Sim. É o aparelho para o qual o firmware é feito e testado. |
| GeekMagic SmallTV (o original, não Ultra) | ESP8266 | ❔ Não testado. Não grave se você não souber regravar pela serial. |
| GeekMagic SmallTV Pro e outros relógios ESP32 / ESP32-C2 | ESP32 | ❌ Não. Outro chip; não grave. |

Na dúvida: no Ultra o firmware de fábrica tem a marca *Ultra* (a página dele mostra uma versão como `Ultra-V9.0.x`), e enviar um firmware grande ali dá `Not Enough Space` (o carregador do passo 2 resolve). A [tabela do smalltv-mod](https://github.com/giovi321/smalltv-mod#which-one-do-i-have) tem fotos de cada modelo.

## Instalar

Você precisa do relógio, de um celular ou computador no mesmo Wi-Fi e de uma rede de **2,4 GHz** (o ESP8266 não tem 5 GHz).

1. **Baixe** o `.bin` mais recente em [Releases](https://github.com/davicorrea0/smalltv-pomodoro/releases/latest).
2. **Envie** pela página de fábrica do relógio (abra o IP que aparece na tela), em **Firmware Upgrade**. O relógio reinicia sozinho.
   - Apareceu `ERROR[4]: Not Enough Space`? O espaço de atualização de fábrica varia entre unidades. Envie antes o carregador [`smalltv-mod-loader.bin`](https://github.com/giovi321/smalltv-mod/releases/tag/v2.8.2) (do giovi321/smalltv-mod v2.8.2), conecte-se à rede aberta `SmallTV-Loader` e envie este firmware em `http://192.168.4.1/update`.
     - **A tela fica preta com o carregador, e isso é normal.** O relógio está ligado, esperando o próximo passo.
     - **Não desligue o relógio até aparecer a tela do Pomodoro (o QR do Wi-Fi).** Ele reinicia sozinho depois do envio.
3. **Conecte ao Wi-Fi.** Se ele não entrar sozinho na sua rede, leia o QR da tela com o celular e escolha a rede. Se não conectar, não tire da tomada para tentar de novo: 3 reinícios seguidos, com menos de 30 s ligado em cada um, abrem o modo de recuperação (seguro, mas confunde).
4. **Abra o painel** no IP que aparece na tela (ou em `http://smalltv.local/`). As próximas atualizações são um toque no painel.

> Instalar formata a memória de arquivos do relógio: as fotos do firmware de fábrica não ficam. O Wi-Fi salvo continua; os ajustes começam do zero.

O [guia passo a passo](https://davicorrea0.github.io/smalltv-pomodoro/docs.html#primeiros-passos) tem imagens, como achar o painel e o que fazer se algo falhar.

### Se algo der errado

Se o relógio travar ou ficar reiniciando, **tire da tomada e ligue de novo 3 vezes seguidas, deixando ligado menos de 30 segundos em cada vez**. Ele abre o **modo de recuperação**: conecte-se à rede `SmallTV-Recuperacao` (a senha aparece na tela) e abra `http://192.168.4.1` para enviar um firmware, voltar aos ajustes de fábrica ou baixar o histórico de focos. Ele também aceita o [firmware original da GeekMagic](https://github.com/GeekMagicClock/smalltv-ultra), mas essa volta não foi testada num relógio de verdade desde o layout de memória da 1.24: faça um backup no painel antes e esteja pronto para regravar pela serial se a tela ficar preta. Se nem o modo de recuperação abrir, veja [RECUPERACAO.md](RECUPERACAO.md) para regravar pela serial.

Se o painel mostrar *"Não deu para baixar o painel do site"* com *"Painel invalido"* embaixo (comum depois de testar outros firmwares), veja [PAINEL-NAO-ABRE.md](PAINEL-NAO-ABRE.md).

O que a tela mostra durante uma atualização, e como trocar de firmware com o SmallTV Loader: [ATUALIZACAO.md](ATUALIZACAO.md).

## Recursos

- **Pomodoro** com foco, pausa curta e longa, meta do dia, a atividade que você está fazendo (ler, estudar, programar, tarefas, desenhar) e o horário de término na tela.
- **Histórico de focos:** um ano de focos por dia, sequência, horta do ano, 10 conquistas e um cartão do dia em pixel art para compartilhar.
- **Mostradores animados**, alguns embutidos (Tomate, Flip, Neon, LCD retrô, Palavras, Previsão, Mundo e outros) e diversos para instalar. Escolha os favoritos e o relógio alterna entre eles.
- **Clima** pelo [Open-Meteo](https://open-meteo.com/), sem chave de API: previsão de 5 dias, °C ou °F e aviso quando a chuva começa na próxima hora (o tomate abre o guarda-chuva).
- **Fotos e GIFs.** O navegador recorta as fotos para 240×240 e envia os GIFs como estão.
- **Brilho noturno** que segue o pôr e o nascer do sol, ou um horário fixo.
- **Alexa**, sem conta nem skill: começa, pausa e encerra o timer pela voz, na rede local.
- **Painel** com senha opcional, backup e restauração, diagnóstico e versões de teste para quem quiser antes.

<p align="center"><img src="img/painel/miniapps-desktop.png" width="640" alt="Painel no computador, aba Miniapps"> <img src="img/painel/foco-celular.png" width="180" alt="Painel no celular, aba Foco"></p>

Cada aba e cada cartão do painel, com imagens: [PAINEL.md](PAINEL.md).

Veja todos os mostradores na [galeria](https://davicorrea0.github.io/smalltv-pomodoro/galeria.html), o que mudou em cada [versão](https://davicorrea0.github.io/smalltv-pomodoro/versoes.html) e como usar tudo na [documentação](https://davicorrea0.github.io/smalltv-pomodoro/docs.html). A lista completa e os detalhes técnicos estão em [TECHNICAL.md](TECHNICAL.md) (em inglês).

Veja o que está planejado no [roteiro](ROADMAP.md) (em inglês).

## Novidades da 1.27.0

- **Loja de miniapps.** Casa, Música (a faixa que toca no PC com Windows, com capa) e Uso de IA, um app cada, instalados pelo painel.
- **Seu PC e sua casa no relógio.** Aviso quando o Claude Code está esperando por você e mensagens curtas do Home Assistant ou de um script (`POST /api/notify`).
- **Ícones do clima animados** em Clima, Matriz, Previsão, Previsão em cartões, Previsão LCD e Flip, com chaves em Aparência para deixar tudo parado e esconder a contagem de focos.
- **Pomodoro que sobrevive ao reinício.** O foco ou a pausa continua de onde parou depois de uma atualização ou de um reinício.
- **Redes salvas.** O relógio lembra até três outras redes de Wi-Fi e entra na conhecida mais forte se a atual sumir.

## O que melhorou da 1.26.6 à 1.26.10

- **Wi-Fi.** A conexão do Wi-Fi ao ligar foi refeita. Se a rede salva sumir, a página de configuração fica aberta em vez de reiniciar a cada 5 minutos, e o relógio volta sozinho quando a rede voltar.
- **Trocar de Wi-Fi pelo painel.** Procure e troque de rede em Ajustes; a nova só é gravada se conectar.
- **Painel mais simples.** Ajustes agrupados e recolhidos, com o cartão Estado do relógio (com *Copiar diagnóstico*), o mapa da memória e o sinal do Wi-Fi, além da aba Miniapps nova.

## O que melhorou da 1.26.2 à 1.26.5

- **Segurança.** O relógio interrompe envios de arquivo lentos demais. O painel avisa quando está sem senha, e a chave do Home Assistant tem seu próprio limite de tentativas inválidas. Veja a [política de segurança](../SECURITY.md).
- **Clima.** Se o serviço parar de responder, o relógio continua mostrando a última leitura por até uma hora.
- **Fotos e GIFs.** Usam menos memória, as cores da tela estão mais fiéis e os GIFs tocam na velocidade definida no arquivo.
- **Sessões de foco e miniapps.** Crie e salve suas próprias sessões de foco no painel. Os miniapps podem mostrar dados do Home Assistant no relógio.

## Perguntas frequentes

<details>
<summary><b>Dá para voltar ao firmware original?</b></summary>

O modo de recuperação aceita qualquer firmware, inclusive o `.bin` da GeekMagic. As fotos e o histórico de focos ficam para trás, então faça um backup no painel antes. Desde o layout de memória da 1.24, essa volta ainda não foi testada num relógio de verdade.

</details>
<details>
<summary><b>Precisa de internet ou de conta?</b></summary>

De conta, não. Com internet ele pega a hora, o clima (Open-Meteo) e as atualizações do site do projeto. O timer e os mostradores funcionam sem internet depois que a hora está certa, desde que o relógio continue na tomada.

</details>
<details>
<summary><b>Dá para usar só como relógio, sem o Pomodoro?</b></summary>

Sim. A tela do Pomodoro só aparece quando alguém inicia um foco pelo painel (aba Foco), pela Alexa ou pelo Home Assistant; sem isso, o relógio fica nos mostradores e nas fotos. Para não ver nem a contagem de focos do dia, escolha mostradores sem ela: Clima, Previsão, Previsão em cartões, Previsão LCD, Analógico, Palavras, Mundo e Mundo relógio, além de vários da galeria. Matriz, Flip, Neon, LCD retrô e Tomate mostram os focos do dia.

</details>
<details>
<summary><b>As fotos do relógio continuam depois da instalação?</b></summary>

Não: instalar formata a memória de arquivos. O Wi-Fi salvo continua; os ajustes começam do zero. Envie as fotos de novo pelo painel.

</details>
<details>
<summary><b>É seguro?</b></summary>

O relógio confere cada atualização (tamanho, CRC, descompressão completa e a assinatura do projeto) antes de trocar, e o firmware atual continua se algo falhar. Gravar qualquer firmware de terceiros continua sendo por sua conta e risco.

</details>
<details>
<summary><b>Onde aviso de um problema?</b></summary>

Em [Issues](https://github.com/davicorrea0/smalltv-pomodoro/issues), em português ou inglês. O cartão *Diagnóstico* do painel (por que reiniciou, memória, sinal do Wi-Fi) ajuda muito.

</details>

## Como contribuir

**Vai usar uma IA?** Peça para ela ler o [`AGENTS.md`](../AGENTS.md) primeiro. Ele aponta as regras de mostradores, pixel art, animação, miniapps e código, com os testes de cada contribuição.

**Quer pedir a uma IA pra montar uma tela sem editar o firmware?** O [MCP do Pomo Desk](../tools/pomo-desk-mcp/README.md) transforma a descrição em um mostrador ou miniapp instalável, com prévia pra conferir antes de importar.

Relatos de problemas, ideias e "funcionou na minha unidade" são bem-vindos em [Issues](https://github.com/davicorrea0/smalltv-pomodoro/issues).

- **Mostrador novo sem compilar:** um pacote `.json` pequeno; veja [PACOTES.md](PACOTES.md) e a pasta [`faces/`](../faces). Antes de criar, leia as [diretrizes de design](PACOTES.md#diretrizes-de-design): área segura, legibilidade, cores RGB565, noite âmbar, animação calma, o que não usar e como compartilhar na issue #84 (`.json` mais imagem). Para telas de miniapp (dados de fora), siga também a [diretriz de design dos miniapps](DESIGN-MINIAPPS.md).
- **Mostrador embutido ou código:** o [simulador](TECHNICAL.md#screen-simulator) desenha todas as telas no PC, sem gravar o relógio; como compilar e testar está em [TECHNICAL.md](TECHNICAL.md#building). Guia de mostrador embutido: [CRIAR_MOSTRADOR.md](CRIAR_MOSTRADOR.md).
- **Pixel art:** cada sprite é um arquivo de texto em [`assets/`](../assets) ([como](TECHNICAL.md#asset-library)).
- **Traduções (todos os idiomas são bem-vindos!).** Já temos português, inglês, espanhol, francês, alemão, russo e pacotes baixáveis para chinês (中文), coreano (한국어) e turco (Türkçe) — e queremos chegar a ainda mais pessoas! Falantes de qualquer idioma estão convidados a revisar as traduções atuais ou contribuir com um novo idioma e pacote de tela (`scripts/idiomas/` e `web/i18n*.json`) na [issue #152](https://github.com/davicorrea0/smalltv-pomodoro/issues/152) ou por pull request.

PRs pequenos, um assunto cada, são os mais fáceis de revisar. Toda mudança no firmware passa pelo simulador e pela compilação no GitHub Actions.

⭐ Se você gostou, uma estrela ajuda outros donos deste relógio a achar o projeto.

## Créditos e licença

Créditos completos no [README em inglês](../README.md#credits). Código, pixel art e mostradores sob a [GNU GPL v3](../LICENSE) (GPL-3.0-or-later): pode usar, estudar, mudar e compartilhar; versões modificadas que você distribuir também precisam ser GPL, com o código aberto. As partes de terceiros mantêm as licenças delas (cópias em [`licenses/`](../licenses)).

GeekMagic e SmallTV são marcas dos seus donos. Este é um projeto independente, sem ligação com a GeekMagic.
