# tokensmall: uso de IA no relógio

O SmallTV Pomodoro mostrando os limites de **5 horas e de 7 dias** do Claude e do Codex, no firmware próprio (sem
subir imagem, sem escrever na flash). Um programa pequeno no PC lê os números e empurra para o relógio; o relógio só
recebe percentuais e tempo até reiniciar.

> **Rascunho.** Depende da rota de dados de fora (`POST /api/apps/data`). Os mostradores de mascote ficam em `sim/apps-seeds/` (`tokensmall-trio.json`, `tokensmall-arcade.json`, `tokensmall-clawd-rosto.json`), fora de `faces/` e do catálogo da galeria, e só sobem para lá quando entrarem numa versão.

## Como funciona

```
 Claude Code ── statusLine ──► tokensmall.py statusline ──► limites do Claude (arquivo local, só números)
 Codex ── arquivos de sessão ─► lidos só pelo tokensmall.py (últimas linhas "rate_limits")
                                         │
                tokensmall.py enviar ────┘   POST /api/apps/data   {"ttl":900,"values":{"tk_c5":"42","tk_c5r":"2h13",...}}
                                         ▼
                      relógio: os pacotes leem {x.tk_c5}, {x.tk_c5r}, {x.tk_c7}, {x.tk_x5}, {x.tk_x5r}, {x.tk_x7} (e {x.tk_a5}/{x.tk_a5r} no trio)
```

| Campo | O que é | Exemplo |
|---|---|---|
| `tk_c5` | Claude, 5 h: só o percentual usado (inteiro de 0 a 100, até 3 caracteres) | `42` |
| `tk_c5r` | Claude, 5 h: tempo até reiniciar (até 5 caracteres) | `2h13`, `38m` |
| `tk_c7` | Claude, 7 dias: percentual e tempo até reiniciar | `71% 3d` |
| `tk_x5`, `tk_x5r` | Codex, 5 h: percentual e tempo até reiniciar | `93`, `38m` |
| `tk_x7` | Codex, 7 dias: percentual e tempo até reiniciar | `71% 3d` |
| `tk_a5`, `tk_a5r` | Antigravity, 5 h: percentual e tempo até reiniciar (usados no `tokensmall-trio.json`) | `91`, `1h10` |

O percentual da janela de 5 h vai **separado** do tempo porque a fonte grande da tela só desenha dígitos. A janela de
7 dias continua num texto só (`71% 3d`, até 9 caracteres). Sem leitura de uma janela (sem dado, velha demais ou reinício que
já passou), nunca vai `0`: a de **5 h** vai como texto vazio (`""`) nos dois campos, `tk_?5` e `tk_?5r`, e a tela mostra
sem dados / dormindo; a de **7 dias** vai como `--`. O companheiro manda sempre os 6 campos do Claude/Codex: o relógio
guarda cada campo com a validade do envio que o trouxe, então um campo que simplesmente deixasse de ser enviado
continuaria na tela até vencer. Sem leitura em nenhuma janela, nada é enviado. Se o PC parar de enviar por 15 minutos
(`ttl`), a tela volta ao estado sem dados.

## Regra da K13: credencial não sai da máquina

| O programa faz | O programa NÃO faz |
|---|---|
| Lê o JSON que o Claude Code entrega ao `statusLine` e guarda só `rate_limits` (percentual e horário) | Abrir `auth.json`, `.credentials.json`, Keychain ou cookies |
| Lê só as linhas `rate_limits` das sessões recentes do Codex em `~/.codex/sessions` | Chamar API de assinatura (nem `api.anthropic.com`, nem `chatgpt.com`) |
| Envia 6 textos curtos a um IP da rede local | Guardar ou enviar token de login, caminho de projeto, nome de cliente ou texto de conversa |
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
2. **Pacote (escolha um ou mais):** no painel, *Relógio → Mais mostradores → Instalar de um arquivo*, instale:
   - [`sim/apps-seeds/tokensmall-trio.json`](../../sim/apps-seeds/tokensmall-trio.json) (Claude + Codex + Antigravity juntos),
   - [`sim/apps-seeds/tokensmall-arcade.json`](../../sim/apps-seeds/tokensmall-arcade.json) (dois quartos arcade: Claude + Codex, com 5 h e 7 d), ou
   - [`sim/apps-seeds/tokensmall-clawd-rosto.json`](../../sim/apps-seeds/tokensmall-clawd-rosto.json) (close animado no rosto do Clawd, para Claude).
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

## Mostradores com mascotes animados

Todos os humores reagem ao limite de 5 h sem precisar mudar o firmware (`motion`, sprites compactados e comparações exatas):

| Pacote | O que mostra | Campos lidos | Prévias |
|---|---|---|---|
| **Trio** ([`tokensmall-trio.json`](../../sim/apps-seeds/tokensmall-trio.json)) | Claude, Codex e Antigravity ao mesmo tempo: um cartão por assistente com mascote animado, percentual de 5 h, tempo até zerar e barra (gota de suor em 90 %+) | `tk_c5`, `tk_c5r`, `tk_x5`, `tk_x5r`, `tk_a5`, `tk_a5r` | [`tokensmall-trio.png`](../../sim/apps-seeds/tokensmall-trio.png), [`-estados`](../../sim/apps-seeds/tokensmall-trio-estados.png), [`.gif`](../../sim/apps-seeds/tokensmall-trio.gif) |
| **Arcade** ([`tokensmall-arcade.json`](../../sim/apps-seeds/tokensmall-arcade.json)) | Dois quartos no estilo Clawd Quest (Claude de boné + nuvem do Codex), monitor com código rolando, percentual em destaque, `5H` e `7D`, e 5 humores por assistente | `tk_c5`, `tk_c5r`, `tk_c7`, `tk_x5`, `tk_x5r`, `tk_x7` | [`tokensmall-arcade.png`](../../sim/apps-seeds/tokensmall-arcade.png), [`-estados`](../../sim/apps-seeds/tokensmall-arcade-estados.png), [`claude.gif`](../../sim/apps-seeds/tokensmall-arcade-claude.gif), [`codex.gif`](../../sim/apps-seeds/tokensmall-arcade-codex.gif) |
| **Rosto do Clawd** ([`tokensmall-clawd-rosto.json`](../../sim/apps-seeds/tokensmall-clawd-rosto.json)) | Close no rosto do Clawd: olhos grandes (`144 × 48 px`) olham, piscam concentrados, viram X no limite (100 %), `^ ^` descansado (0 %) ou dormem sem dados | `tk_c5`, `tk_c5r`, `tk_c7` | [`tokensmall-clawd-rosto.png`](../../sim/apps-seeds/tokensmall-clawd-rosto.png), [`-estados`](../../sim/apps-seeds/tokensmall-clawd-rosto-estados.png), [`.gif`](../../sim/apps-seeds/tokensmall-clawd-rosto.gif) |

| Humor | Quando (`when` exato) | Reação |
|---|---|---|
| **Trabalhando** | leitura de 1 a 99 % | balança, digita e pisca |
| **Perto do limite** | 90 % ou mais | o mesmo, com gota de suor |
| **Limite atingido** | `100` | vermelho / alerta, olhos X (Clawd/Trio/Arcade) |
| **Descansado** | `0` (janela zerou) | comemora com olhos `^ ^` e bochechas (Trio compartilha o humor dormindo entre `--` e `0` por orçamento de referências, diferenciando pelo texto) |
| **Sem dados** | `!x.tk_?5r` | dorme com Z subindo e mostra sem dados / `--` |

> **Sobre o Trio (Claude + Codex + Antigravity):** `tokensmall.py` envia os 8 campos dos três assistentes (`tk_c*`, `tk_x*` e `tk_a5`/`tk_a5r`). O Antigravity lê o `statusLine` em `~/.gemini/antigravity-cli/settings.json` ou consulta oficialmente `agy -p /usage`.

### Comportamento do companheiro

- **Leitura velha vira "sem leitura".** O companheiro só reenvia uma leitura se ela for recente: até 1 hora para a janela de 5 h e até 12 horas para a de 7 dias (o Claude pela hora em que o `statusLine` gravou; o Codex pela hora do arquivo de sessão). Sem isso, um número de horas atrás continuaria na tela com cara de atual (por exemplo se você gastou o limite no claude.ai ou em outro PC).
- **Chave recusada não trava o painel.** Se o relógio responde 401, 403, 404, 429 ou redirecionamento, o companheiro espera 10 minutos antes de tentar de novo (o relógio usa o mesmo limitador de senha errada para a rota de dados e para o painel, então insistir a cada minuto bloquearia o painel aberto neste PC). Erro de rede, como o Wi-Fi ainda subindo, tenta a cada volta.
- **Dá para saber o que aconteceu sem terminal.** `enviar` grava uma linha em `ultimo.txt` na pasta de estado (`%LOCALAPPDATA%\tokensmall` no Windows): horário e `enviado tk_c5,...`, `erro: ...` ou `sem leitura`. Nunca a chave nem os números.

## Limites desta versão

- Só o percentual **usado** (o que o Claude Code e o TokenTV também mostram).
- `tokensmall.py` envia os 8 campos de Claude, Codex e Antigravity (`tk_c*`, `tk_x*` e `tk_a5`/`tk_a5r`).
- O Claude Code CLI envia `statusLine` completo (`5h`, `7d` e reset); sem ele no Windows/Desktop, entra a reserva local em `plan-usage-history.json` (só percentuais, então o tempo de 5 h fica `--`).
- O Codex lê sessões recentes (`~/.codex/sessions`) ou consulta localmente `codex app-server --stdio` (`account/rateLimits/read`), sem abrir arquivos de login nem chamar API pelo Python.
- O Antigravity lê o `statusLine` em `~/.gemini/antigravity-cli/settings.json` ou o comando oficial `agy -p /usage`.
- O relógio guarda os valores apenas na RAM (`APPDATA_FIELDS`): religar mostra sem dados / `--` até o próximo envio.

## Testes

```bash
python -I miniapps/tokensmall/test_tokensmall.py     # companheiro (relógio de mentira em 127.0.0.1)
bash sim/testes.sh                                    # inclui tokensmall_arcade_test e tokensmall_grande_test (trio e clawd-rosto): humores, campos por assistente, incremental x cheio
```

## Créditos e licenças

- **Clawd** (caranguejo do Claude), boné, coroa de festa, olhos e poses: baseados no [Clawd Quest](https://github.com/ImTBY/clawd-quest) (MIT, © 2026 ImTBY; licença em [`sim/apps-seeds/LICENSE-clawd-quest.txt`](../../sim/apps-seeds/LICENSE-clawd-quest.txt)).
- **Nuvem do Codex**, **Antigravity** e a ideia dos mascotes reagindo ao uso de IA no SmallTV: baseados no [TokenTV](https://github.com/click6067-ship-it/token-tv) (MIT, © 2026 click6067-ship-it; licença em [`sim/apps-seeds/LICENSE-token-tv.txt`](../../sim/apps-seeds/LICENSE-token-tv.txt)).
- Os geradores ficam em [`sim/gerar_tokensmall_arcade.py`](../../sim/gerar_tokensmall_arcade.py) e [`sim/gerar_tokensmall_variacoes.py`](../../sim/gerar_tokensmall_variacoes.py). Este miniapp é não oficial: não tem afiliação, patrocínio nem aprovação da Anthropic, da OpenAI, do Google ou dos autores do Clawd Quest e do TokenTV; nenhum código do TokenTV foi copiado.
