# tokensmall: uso de IA no relógio

O SmallTV Pomodoro mostrando os limites de **5 horas e de 7 dias** do Claude e do Codex, no firmware próprio (sem
subir imagem, sem escrever na flash). Um programa pequeno no PC lê os números e empurra para o relógio; o relógio só
recebe percentuais, tempo até reiniciar e o ritmo da semana. Com os hooks do Claude Code instalados, o relógio também avisa
quando o Claude Code está esperando por você.

> **Rascunho.** Depende da rota de dados de fora (`POST /api/apps/data`, PRs #110 e #111), que ainda não está numa
> versão publicada. Por isso o pacote fica em [`sim/apps-seeds/tokensmall.json`](../../sim/apps-seeds/tokensmall.json),
> fora de `faces/` e do catálogo da galeria, e só sobe para lá quando a rota estiver numa versão.

## Como funciona

```
 Claude Code ── statusLine ──► tokensmall.py statusline ──► limites do Claude (arquivo local, só números)
 Codex ── arquivos de sessão ─► lidos só pelo tokensmall.py (últimas linhas "rate_limits")
                                         │
                tokensmall.py enviar ────┘   POST /api/apps/data   {"ttl":900,"values":{"tk_c5":"42","tk_c5r":"2h13",...}}
                                         ▼
                      relógio: a tela lê {x.tk_c5}, {x.tk_c5r}, {x.tk_c7}, {x.tk_x5}, {x.tk_x5r}, {x.tk_x7}
                               e o ritmo da semana, tk_c7p e tk_x7p (régua nas barras de 7 dias)

 Claude Code ── hooks (Notification, Stop, UserPromptSubmit) ─► tokensmall.py hook ─► POST /api/apps/data {"values":{"tk_ale":"1"}}
                                                                                        ▼
                                                              relógio: faixa "SUA VEZ" no cartão do Claude
```

| Campo | O que é | Exemplo |
|---|---|---|
| `tk_c5` | Claude, 5 h: só o percentual usado (inteiro de 0 a 100, até 3 caracteres) | `42` |
| `tk_c5r` | Claude, 5 h: tempo até reiniciar (até 5 caracteres) | `2h13`, `38m` |
| `tk_c7` | Claude, 7 dias: percentual e tempo até reiniciar | `71% 3d` |
| `tk_x5`, `tk_x5r` | Codex, 5 h: percentual e tempo até reiniciar | `93`, `38m` |
| `tk_x7` | Codex, 7 dias: percentual e tempo até reiniciar | `71% 3d` |
| `tk_c7p`, `tk_x7p` | Ritmo da semana: quanto da janela de 7 dias já passou, inteiro de 1 a 100 (3 caracteres no máximo) | `57` |
| `tk_ale` | Só dos hooks: `1` = o Claude Code precisa de você, `0` = normal | `1` |

O percentual da janela de 5 h vai **separado** do tempo porque a fonte grande da tela só desenha dígitos. A janela de
7 dias continua num texto só (`71% 3d`, até 9 caracteres). Cada valor tem no máximo 15 bytes e o envio leva até 10 campos (8 na 1.26.x);
8 cabem. Sem leitura de uma janela (sem dado, velha demais ou reinício que já passou), nunca vai `0`: a de **5 h** vai
como texto vazio (`""`) nos dois campos, `tk_?5` e `tk_?5r`, e a tela mostra "SEM DADOS" nessa linha; a de **7 dias**
vai como `--` (e o ritmo dela, vazio). O companheiro manda sempre os 8 campos: o relógio guarda cada campo com a validade do envio que o trouxe,
então um campo que simplesmente deixasse de ser enviado continuaria na tela até vencer. Sem leitura em nenhuma janela,
nada é enviado. Se o PC parar de enviar por 15 minutos (`ttl`), a tela esvazia.

## Regra da K13: credencial não sai da máquina

| O programa faz | O programa NÃO faz |
|---|---|
| Lê o JSON que o Claude Code entrega ao `statusLine` e guarda só `rate_limits` (percentual e horário) | Abrir `auth.json`, `.credentials.json`, Keychain ou cookies |
| Lê só as linhas `rate_limits` das sessões recentes do Codex em `~/.codex/sessions` | Chamar API de assinatura (nem `api.anthropic.com`, nem `chatgpt.com`) |
| Envia até 9 textos curtos (números, ritmo e um aviso `0`/`1`) a um IP da rede local | Guardar ou enviar token de login, caminho de projeto, nome de cliente ou texto de conversa |
| Nos hooks, lê só o nome do evento e o `notification_type` | Ler a mensagem, o caminho do projeto, a transcrição ou qualquer texto da conversa que o Claude Code entrega ao hook |
| Usa a **chave de escrita do relógio** (32 hex, criada por você no painel) da variável `SMALLTV_CHAVE`, em `Authorization: Bearer`, só para o IP local | Gravar ou imprimir essa chave; usar a senha do painel; mandar a chave a algo que não seja o relógio |

A chave de escrita só deixa gravar dados nos campos: não abre o painel nem a atualização do firmware. Ela vive em dois
lugares, no `/apps.key` do relógio e na variável de ambiente do seu PC, e é você quem a coloca lá. Texto que não tem o
formato de uma chave (por exemplo a senha do painel) é recusado antes de abrir a conexão.

Os testes (`test_tokensmall.py`) vigiam isso: um `auth.json` falso ao lado das sessões nunca é aberto, nenhum texto
da conversa ou do `statusLine` chega ao disco ou ao relógio, e o código não contém referência a login ou API de
assinatura. O destino precisa ser IP privado ou nome `.local`, o envio **não usa proxy** (nem o do ambiente nem o do
Windows) e **não segue redirecionamento**: assim a chave só chega ao relógio, e há teste com um proxy e um
redirecionamento de mentira que não podem receber nada.

## Instalar

Precisa de um firmware com `POST /api/apps/data` e da chave de escrita criada.

1. **Chave:** no painel do relógio, *Ajustes → Home Assistant*, crie a chave de escrita. No terminal onde vai rodar o
   companheiro, defina `SMALLTV_CHAVE` com ela (não ponha em arquivo, commit nem script compartilhado).
2. **Pacote:** no painel, *Relógio → Mais mostradores → Instalar de um arquivo*, escolha
   [`sim/apps-seeds/tokensmall.json`](../../sim/apps-seeds/tokensmall.json).
3. **Claude Code:** peça os limites no `statusLine`. Em `~/.claude/settings.json` (você mesmo edita):
   ```json
   { "statusLine": { "type": "command", "command": "python \"C:/caminho/miniapps/tokensmall/tokensmall.py\" statusline" } }
   ```
   O comando imprime `5h 42% · 7d 71%` na barra do Claude Code. Se você já tem um `statusLine`, chame o tokensmall no
   seu script com o mesmo JSON de entrada e sem imprimir: `echo "$entrada" | python tokensmall.py statusline --silencioso`.
   O Claude Code só informa os limites a assinantes Pro/Max e só depois da primeira resposta de cada sessão.
4. **Enviar:** com o IP do relógio (o que aparece na tela dele):
   ```bash
   python miniapps/tokensmall/tokensmall.py ver                      # mostra o que seria enviado, sem rede
   python miniapps/tokensmall/tokensmall.py enviar --relogio 192.168.1.50
   ```
   `--uma-vez` envia uma vez e sai; sem ele o programa fica rodando (lê a cada 60 s e reenvia quando algo muda, em geral a cada minuto, porque o tempo até reiniciar anda).
5. **Hooks (opcional): o relógio avisa quando o Claude Code espera por você.** Veja a próxima seção. É um passo à parte e só acontece se você confirmar.

## Hooks do Claude Code: "SUA VEZ" no relógio

Quando o Claude Code pede permissão, faz uma pergunta ou termina e fica esperando, o cartão do Claude ganha uma faixa
amarela **SUA VEZ** (em inglês `YOUR GO`, em espanhol `TU VEZ`) até você responder.

| Evento do Claude Code | O que o tokensmall faz |
|---|---|
| `Notification` com `notification_type` `permission_prompt`, `idle_prompt`, `elicitation_dialog`, `elicitation_url_dialog` ou `agent_needs_input` | Alerta: `tk_ale=1`, que o relógio mantém por até 1 h (`ttl` 3600). Qualquer outro tipo (`auth_success` e os demais) é ignorado |
| `Stop` (o Claude terminou) e `UserPromptSubmit` (você voltou e escreveu) | Normal: `tk_ale=0` (a faixa some) |

Como o alerta é fixo, ele só sai com um desses dois eventos: aprovar uma permissão não apaga a faixa na hora, ela sai
quando o Claude termina ou quando você manda a próxima mensagem.

**Instalar** (o tokensmall mexe no `~/.claude/settings.json` do seu usuário só se você confirmar):

```bash
python miniapps/tokensmall/tokensmall.py hooks instalar
```

O programa mostra o que vai acrescentar e pede para você digitar `SIM`. Sem terminal (num script), recusa e pede
`--sim`, que você só usa depois de conferir o que vai mudar. Ele **junta** os hooks aos que você já tem (nenhum é apagado
nem alterado), grava um **backup** ao lado (`settings.json.tokensmall-AAAAMMDD-HHMMSS.bak`) antes de escrever e troca o
arquivo de uma vez, para nunca ficar pela metade. Se o `settings.json` não for um JSON válido ou tiver `hooks` num formato
que o tokensmall não reconhece, nada é alterado. Rodar de novo não duplica. Para outro arquivo de settings, use
`--settings CAMINHO`. Cada instalação e cada remoção deixa um backup novo: o `settings.json` pode ter segredos (por exemplo no
bloco `env`), então apague os backups que não quiser guardar.

**Desinstalar** (tira só os hooks do tokensmall; os seus ficam; também faz backup e pede confirmação):

```bash
python miniapps/tokensmall/tokensmall.py hooks remover
```

**Chave e IP do hook.** O comando instalado é só `"<python>" "<caminho>/tokensmall.py" hook`, com timeout de 2 s: não leva
chave nem IP. O hook roda dentro do Claude Code, e uma variável de ambiente dele é visível para o modelo (um `env` na sessão a
mandaria para a conversa). Por isso, ao contrário do `enviar`, **o hook não usa `SMALLTV_CHAVE`**: ele lê a chave de escrita
de um arquivo que **você** cria à mão na pasta de estado (`%LOCALAPPDATA%	okensmall` no Windows, `~/.local/state/tokensmall`
no Linux):

```text
chave.txt     uma linha, só a chave de escrita do relógio (32 caracteres hex)
relogio.txt   opcional: o IP do relógio (senão vale a variável SMALLTV_IP)
```

No Linux e no macOS, use `chmod 600 chave.txt`: o hook recusa o arquivo se outro usuário puder lê-lo. Sem `chave.txt` ou
sem IP, o hook não faz nada (e anota o motivo em `hook.txt`). Essa é a **terceira** cópia da chave (além do `/apps.key` do
relógio e, se você a usa, da variável do `enviar`), sempre só no seu PC.

O hook:

- **nunca escreve nada** (o que sai no stdout de `UserPromptSubmit` entraria na conversa) e **sempre termina com
  código 0** (um 2 em `Stop` faria o Claude continuar trabalhando);
- não lê nenhum arquivo de login do Claude nem do Codex e não envia texto da conversa: só `tk_ale` com `0` ou `1`;
- só manda o estado normal (`0`) depois de um alerta que o relógio aceitou (`hook-estado.txt`): `Stop` e `UserPromptSubmit`
  rodam a cada resposta e a cada mensagem, e sem nada aceso eles saem sem abrir rede;
- com o relógio desligado ou a chave recusada, para de tentar por 30 s (rede) ou 10 min (chave recusada), então um relógio
  fora do ar não atrasa cada mensagem sua (o hook espera a rede por até 1,5 s);
- anota o resultado em `hook.txt`, na mesma pasta de estado do `ultimo.txt` (horário e `enviado tk_ale=1` ou `erro: ...`).

Duas sessões do Claude Code ao mesmo tempo dividem a mesma faixa: o `Stop` de uma apaga o alerta da outra. Versões do Claude
Code que não mandam `notification_type` no evento não acendem o alerta de permissão.

## O que a tela mostra

Um cartão por assistente com duas linhas (5 horas e 7 dias). A linha de 5 horas destaca o percentual **usado** em número grande (`42`, de `tk_?5`) e, ao lado, o tempo até reiniciar (`2h13`, de `tk_?5r`); sem leitura de 5 horas (`tk_?5r` vazio ou ausente), a linha mostra "SEM DADOS". A linha de 7 dias mostra o percentual e o tempo no mesmo texto (`71% 3d`, ou `--` sem leitura). Uma barra enche com o uso e muda de cor pela faixa (clara até 70 %, amarela de 70 a 90 %, vermelha de 90 a 100 %).
**A régua de ritmo** é um traço fino que aparece acima e abaixo da barra de 7 dias, no ponto em que você "deveria estar" agora: o
quanto da semana já passou (`tk_c7p` e `tk_x7p`, de 1 a 100, por exemplo `57` quando faltam 3 dos 7 dias). Uso antes do traço =
você está gastando devagar; uso depois do traço = está gastando mais rápido que o tempo. O traço não muda a cor da barra e
some junto com a janela quando ela fica sem leitura. A janela de 5 horas não tem régua: ela já mostra o tempo até reiniciar
em número grande. A linguagem visual é inspirada no [TokenTV](https://github.com/click6067-ship-it/token-tv) (MIT; nenhum código, fonte ou imagem foi copiado). Quando nada chega há 15 minutos, as duas linhas voltam a "SEM DADOS" (isso inclui o PC ligado e sem uso do Claude e do Codex há mais de 1 ou 12 horas: sem leitura recente, o companheiro não envia nada).

- **Leitura velha vira "sem leitura".** O companheiro só reenvia uma leitura se ela for recente: até 1 hora para a janela de 5 h e até 12 horas para a de 7 dias (o Claude pela hora em que o `statusLine` gravou; o Codex pela hora do arquivo de sessão). Sem isso, um número de horas atrás continuaria na tela com cara de atual (por exemplo se você gastou o limite no claude.ai ou em outro PC).
- **Chave recusada não trava o painel.** Se o relógio responde 401, 403, 404, 429 ou redirecionamento, o companheiro espera 10 minutos antes de tentar de novo (o relógio usa o mesmo limitador de senha errada para a rota de dados e para o painel, então insistir a cada minuto bloquearia o painel aberto neste PC). Erro de rede, como o Wi-Fi ainda subindo, tenta a cada volta.
- **Dá para saber o que aconteceu sem terminal.** `enviar` grava uma linha em `ultimo.txt` na pasta de estado (`%LOCALAPPDATA%\tokensmall` no Windows): horário e `enviado tk_c5,...`, `erro: ...` ou `sem leitura`. Nunca a chave nem os números.

## Limites desta versão

- Só o percentual **usado** (o que o Claude Code e o TokenTV também mostram).
- Dois assistentes (Claude e Codex): o relógio guarda os campos somados entre todos os remetentes e o tokensmall usa **9** (`tk_`: 8 de uso e ritmo, num só envio, e `tk_ale`, dos hooks). Com os três exemplos da casa (12) são 21: cabe exatamente no armazém de 21 campos da 2.0. No armazém de 18 de hoje o envio de uso (8) já não cabe junto com os três exemplos. Mais provedores pediriam mudar a rota de dados.
- O pacote do Uso de IA com a régua precisa do firmware que aceita 9 referências a dados de fora (a 2.0): firmware anterior recusa o pacote na instalação.
- O hook só sabe o que o Claude Code avisa: aprovar uma permissão, sozinho, não apaga a faixa (veja acima). O Codex não tem hooks aqui.
- O Claude só aparece depois de uma sessão com `statusLine` ativo; o Codex depois de uma sessão que já gravou limites.
  Os arquivos de sessão do Codex não são um formato público: conferido em 16/11/2026 neste PC, pode mudar.
- O relógio não guarda nada: religar mostra `--` até o próximo envio.

## Testes

```bash
python -I miniapps/tokensmall/test_tokensmall.py     # companheiro (relógio de mentira em 127.0.0.1)
bash sim/testes.sh                                    # inclui tokensmall_test: o pacote com e sem dados, a régua de ritmo, o alerta, incremental x cheio
```

## Crédito

A ideia de mostrar os limites de uso de IA num relógio de mesa é do [TokenTV](https://github.com/click6067-ship-it/token-tv)
(MIT, click6067-ship-it), que faz isso no firmware de fábrica enviando imagens. Este miniapp usa outro caminho (dados
no firmware próprio, sem ler login) e **nenhum código do TokenTV foi copiado**. TokenTV e este firmware não rodam no
mesmo relógio ao mesmo tempo.
