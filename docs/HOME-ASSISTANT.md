# Home Assistant: valores da casa nos mostradores

O Home Assistant (ou qualquer script na sua rede) pode mandar valores ao relógio, como a temperatura da sala, a umidade
ou o estado da lavadora, e um mostrador instalado os desenha com `{x.campo}`. Não há nuvem nem servidor nosso no meio:
o pedido vai direto do Home Assistant ao relógio, pela rede da casa.

Funciona a partir da 1.26.3 (versão de teste) e, na estável, da 1.26.5. Quem está no layout antigo e atualiza pela ponte fica na 1.26.1, sem este recurso, até migrar.

Para **ler o estado do Pomodoro e mandar comandos** (iniciar, pausar, pular) pelo Home Assistant, veja
[HOME-ASSISTANT-RELOGIO.md](HOME-ASSISTANT-RELOGIO.md).

*English summary at the end.*

## 1. Crie a chave no relógio

No painel do relógio, abra **Ajustes → Home Assistant** e toque em **Criar chave**. Copie a chave (32 letras e
números).

- Ela envia dados, mostra **mensagens curtas** (`/api/notify`) e também pode **trocar a tela do relógio por até 60 s**.
  Quem tem a chave decide o que aparece, mas não abre o painel, não muda ajustes permanentes e não atualiza o firmware.
- Sem chave, o relógio recusa os dados e o “mostrar agora”. **Desligar** apaga a chave e os valores recebidos.
- Ela não vai no backup do painel. Ao restaurar o backup em outro relógio, crie outra.
- O pedido vai sem criptografia pela rede da casa (HTTP), como o resto do painel. Se a chave vazar, toque em
  **Trocar chave** e cole a nova no Home Assistant. Não exponha o relógio fora da sua rede.

## 2. Configure o Home Assistant

No `secrets.yaml` do Home Assistant, guarde o cabeçalho completo, com a palavra `Bearer` e um espaço antes da chave:

```yaml
smalltv_auth: "Bearer COLE_A_CHAVE_AQUI"
```

No `configuration.yaml`, o endereço é `smalltv.local`, o nome que o relógio anuncia na rede (com dois relógios, o
segundo vira `smalltv-2.local`). Se o seu Home Assistant não resolver nomes `.local`, use o IP que aparece em Ajustes →
Sistema. O nome que o roteador dá ao relógio não serve: o relógio responde 403.

```yaml
rest_command:
  smalltv_dados:
    url: "http://smalltv.local/api/apps/data"   # ou o IP do relógio
    method: POST
    content_type: "application/json"
    headers:
      X-SmallTV: "1"
      Authorization: !secret smalltv_auth
    timeout: 5
    payload: "{{ payload }}"

  smalltv_mostrar_agora:
    url: "http://smalltv.local/api/apps/show"  # ou o IP do relógio
    method: POST
    content_type: "application/json"
    headers:
      X-SmallTV: "1"
      Authorization: !secret smalltv_auth
    timeout: 5
    payload: >-
      {"pkg":"{{ pkg }}","s":{{ s | int }}}

automation:
  - alias: "SmallTV: dados da casa"
    mode: queued
    max: 2
    trigger:
      - platform: state
        entity_id: [sensor.sala_temperatura, sensor.sala_umidade, binary_sensor.porta_entrada]
      - platform: time_pattern
        minutes: "/5"
    condition:
      - "{{ has_value('sensor.sala_temperatura') and has_value('sensor.sala_umidade') }}"
    action:
      - service: rest_command.smalltv_dados
        data:
          payload: >-
            {"ttl": 900, "values": {
              "temp": {{ states('sensor.sala_temperatura') | float(0) | round(0) | int }},
              "hum": {{ states('sensor.sala_umidade') | float(0) | round(0) | int }},
              "porta": "{{ 'ABERTA' if is_state('binary_sensor.porta_entrada', 'on') else 'FECHADA' }}"}}
```

- **Quando enviar:** quando o sensor muda, e a cada 5 minutos. O envio a cada 5 minutos também cobre um envio perdido
  (o nome `.local` às vezes falha por um instante) antes de o valor vencer. Não mande a cada poucos segundos: o relógio atende
  um pedido por vez, junto com o painel e a tela.
- **`has_value`** evita que um sensor indisponível vire 0 na tela. Sem envio, o relógio mostra `--` quando o prazo
  vence.
- **`ttl`** é o prazo, em segundos, de cada valor enviado. Passado esse tempo sem um envio novo, o valor some e o
  mostrador mostra `--`, em vez de um número velho. Com envio a cada 5 min, 900 s (15 min) tolera duas falhas
  seguidas.
- Para conferir antes, em Ferramentas de desenvolvedor → Ações, chame `rest_command.smalltv_dados` com
  `payload: '{"ttl": 120, "values": {"temp": 22}}'`.

## 3. Instale um mostrador que use os valores

Num pacote do **formato 2** (ver [PACOTES.md](PACOTES.md)), `{x.campo}` no texto mostra o valor recebido:

```json
{ "type": "text", "x": 120, "y": 150, "font": "pixel", "size": 5, "align": "center",
  "color": "#ffffff", "bg": "#1c1c24", "text": "{x.temp}°" }
```

Instale pelo painel, na página Miniapps → **Instalar miniapp de um arquivo**, e escolha o mostrador como de
costume (ou ponha no rodízio).

Mostradores prontos para lavadora, luzes, tomadas e player de música/Spotify, com a automação de cada um: [exemplos/](exemplos/README.md).

- **Estados, comparações, tempos e barras:** `"when": "x.porta=ABERTA"` (ou `>`, `>=`, `<`, `<=`) escolhe camadas, `"!x.campo"` mostra o estado sem dados, `{t.campo}` formata segundos em `M:SS` / `H:MM:SS`, e `bar`/`arc` aceitam `"value": "x.pos"` com `"max": "x.dur"` (ou inteiro). Detalhes em [PACOTES.md](PACOTES.md).
- **Números:** use a fonte `pixel` ou mande inteiros. As fontes grandes (`outfit`, `bebas`, `righteous`) só têm dígitos: `21.5` vira `21 5`, e `--` e `%` somem.
- Os acentos viram a letra sem acento na fonte do relógio; na fonte `pixel` de pacotes `ä ö ü ß Ä Ö Ü` aparecem como são.

### Exemplo: Spotify / player com capa ao vivo e relógio

O mostrador [`exemplos/musica-player.json`](exemplos/musica-player.json) exibe a capa enviada para `/api/apps/image` por baixo (`$live`), pílulas `PLAY`/`PAUSE` e `{HH}:{MM}` no topo, e uma barra inferior opaca que avança os minutos da faixa sozinha na tela via `"live"`, sem reenviar toda hora:

```yaml
rest_command:
  smalltv_imagem:
    url: http://smalltv.local/api/apps/image
    method: POST
    headers:
      X-SmallTV: "1"
      Authorization: !secret smalltv_chave
    # para apagar a capa sem arquivo, chame POST http://smalltv.local/api/apps/image?clear=1
```

Envie os metadados ao trocar de faixa ou pausar:

```json
{
  "ttl": 900,
  "values": {"mu_st": "PLAY", "mu_tit": "Time", "mu_art": "Pink Floyd", "mu_pos": 142, "mu_dur": 413},
  "live": {"mu_pos": [1, 0, 413]}
}
```

Se enviar a imagem por script/curl (redimensione antes para 240×240 JPEG, <= 64 KB):

```bash
curl -i -H "X-SmallTV: 1" -H "Authorization: Bearer SUA_CHAVE" -F "file=@capa240.jpg" http://smalltv.local/api/apps/image
```

## Contrato

`POST /api/apps/data`

```json
{"ttl": 900, "values": {"temp": 22, "hum": 58, "porta": "FECHADA"}}
```

| Item | Regra |
|---|---|
| Cabeçalhos | `X-SmallTV: 1`, `Authorization: Bearer <chave>` e `Content-Type: application/json`. O Host tem de ser o IP do relógio ou o nome `.local` dele |
| Corpo | Até 768 B (**512 na 1.26.x**); chaves `ttl`, `values` e opcional `live`; JSON com no máximo 3 níveis |
| `ttl` | Obrigatório: inteiro de 10 a 86.400 s. Vale para os campos deste envio |
| `values` | 1 a 10 campos por envio (**1 a 8 na 1.26.x**). Nome com 1 a 8 caracteres `a-z`, `0-9` e `_`. Valor: texto de até 24 bytes (**15 na 1.26.x**) ou inteiro de 32 bits. Recusa número com vírgula, `true`/`false`, `null`, lista e objeto |
| `live` | Opcional: até 4 contadores ativos no total; cada chave precisa existir como inteiro em `values` com `[passo, min, max]`, onde `passo` é `-1`, `0` ou `1` por segundo e `min <= max`. Um novo envio para o mesmo campo sem `live` pausa/desliga o contador |
| Armazém | 30 campos no total (**18 na 1.26.x**), **somados todos os remetentes** (Home Assistant, scripts, outros mostradores). Cada envio grava só os seus campos, e os outros ficam como estão até vencerem |
| Cheio | Se não houver lugar para um campo novo (ou exceder 4 contadores `live`), o envio inteiro é recusado e nada muda |
| Atômico | O envio é conferido inteiro antes de gravar: um campo ruim recusa todos |
| Memória | Os valores ficam só na RAM: nada é gravado na memória do relógio, nada vai no backup, e religar apaga tudo |
| Nomes | Use um prefixo por remetente (`casa_`, `mu_`, `tk_`...) para dois remetentes não escreverem no mesmo campo |

`POST /api/apps/image`

- Envio multipart JPEG (máximo **64 KB**) com os mesmos cabeçalhos `X-SmallTV: 1` e `Authorization: Bearer <chave>`. Valida a imagem e grava atomicamente em `/live.jpg` para camadas `"file": "$live"`.
- Com `?clear=1` (sem arquivo), apaga `/live.jpg`. Apagar a chave de escrita ou desligar/reformatar também limpa a imagem ao vivo.

| Resposta | Quando |
|---|---|
| `200 {"ok":true}` | Gravado |
| `400` + motivo | Corpo, `ttl`, nome ou valor fora do contrato, ou armazém cheio |
| `401 chave invalida` | Chave errada ou ausente. Depois de errar, o mesmo IP espera 1, 2, 4... até 32 s (`429` com `Retry-After`) |
| `403` | Sem `X-SmallTV: 1`, Host que não é o IP do relógio, ou chave não criada no painel |
| `413` | Corpo acima de 512 B |

`GET /api/apps/data` (com a senha do painel, se houver) devolve o que está guardado agora, para conferir:
`{"on":1,"f":[["temp","22",840]]}`, em que o último número é quantos segundos o valor ainda vale.

Teste rápido no terminal:

```bash
curl -i -H "X-SmallTV: 1" -H "Authorization: Bearer SUA_CHAVE" -H "Content-Type: application/json" -d '{"ttl":120,"values":{"temp":22}}' http://smalltv.local/api/apps/data
```

`POST /api/apps/show`

```json
{"pkg":"casa-lavadora","s":30}
```

| Item | Regra |
|---|---|
| Cabeçalhos | Os mesmos de `/api/apps/data`, com a mesma chave de escrita |
| Corpo | Até 64 B; somente `pkg` e `s`, ambos obrigatórios, sem repetição nem outras chaves |
| `pkg` | Identificador de um pacote instalado: 1 a 23 caracteres `a-z`, `0-9`, `_` ou `-`, sem escapes e sem começar por `_` (reservado aos temporários do envio) |
| `s` | Inteiro de 5 a 60 s, sem sinal, sem zero à esquerda, sem decimal nem expoente |
| Ocupado | Recusa durante Pomodoro, outra prévia ou “mostrar agora”, teste de tela/cor, início, alerta, portal/recuperação ou tela apagada. Um álbum em andamento é interrompido |
| Intervalo | No máximo um “mostrar agora” a cada 60 s: depois que o último termina, pedidos novos ainda são recusados por 60 s |
| Sem fila | Um pedido recusado se perde. O envio de dados já faz o papel de fila: o miniapp continua no rodízio enquanto o dado ainda vale |
| Memória | A troca é temporária: não entra em backup nem EEPROM e só aparece no `/api/state` como `pv` (segundos restantes da prévia); ao terminar, volta ao mostrador salvo |

| Resposta | Quando |
|---|---|
| `200 {"ok":true,"s":N}` | Pacote carregado e mostrado por `N` segundos |
| `400` + motivo | Corpo fora do contrato |
| `401 chave invalida` | Chave errada ou ausente |
| `403` | Host/cabeçalho recusado ou chave não criada no painel |
| `404 pacote nao instalado` | O pacote não existe na memória de arquivos |
| `409 ocupado` | A tela não está livre ou ainda está no intervalo de 60 s |
| `413 corpo grande demais` | Corpo acima de 64 B |
| `429` + `Retry-After` | O IP ainda está na espera progressiva após errar a chave |
| `503 sem memoria` | O pacote existe, mas não pôde ser carregado |

Música e Uso de IA têm vários estilos, cada um com o seu `pkg`, e o painel deixa um instalado por vez. Se trocar de estilo,
atualize o `pkg` das automações que abrem o antigo pelo nome.

Teste rápido do “mostrar agora”:

```bash
curl -i -H "X-SmallTV: 1" -H "Authorization: Bearer SUA_CHAVE" -H "Content-Type: application/json" -d '{"pkg":"casa-lavadora","s":30}' http://smalltv.local/api/apps/show
```

No Home Assistant, chame `rest_command.smalltv_mostrar_agora` com `pkg: casa-lavadora` e `s: 30`. A chave continua
somente em `secrets.yaml`; não a copie para a automação.

### Mensagem temporária na tela

`POST /api/notify` usa os mesmos cabeçalhos e a mesma chave de escrita de `/api/apps/data`. Corpo:

```json
{"text":"Porta aberta","s":10,"pause":1}
```

| Campo | Regra |
|---|---|
| `text` | Obrigatório. 1 a 48 bytes de UTF-8 válido, sem aspas, sem barra invertida (\) e sem quebra de linha. Acentos latinos e cirílico aparecem; o que a fonte da tela não tem vira `?`. Sem título. |
| `s` | Opcional. De 3 a 30 segundos (padrão 10). |
| `pause` | Opcional. `1` permite mostrar durante a pausa do Pomodoro; o padrão `0` não permite. Durante o foco nunca aparece. |

Outros campos, campos repetidos e corpos acima de 128 B são recusados (`400`/`413`).

| Situação | Resposta |
|---|---|
| Mostrou | `200 {"ok":true,"s":10}` |
| Sem chave ou chave errada | `403` / `401` (a chave errada entra na espera por IP, `429`) |
| Tela ocupada: prévia, “mostrar agora”, alerta de fim de ciclo, foco, recuperação, portal (o álbum é interrompido, não bloqueia) | `409 ocupado` |
| Tela apagada pelo brilho noturno 0 | `409 ocupado` (a mensagem **não acende** a tela) |
| Mais de um pedido aceito em 3 s | `429 devagar`, com `Retry-After: 3` |

O texto nunca é cortado: se não couber em 3 linhas grandes, usa letras menores (até 6 linhas). Uma mensagem nova **substitui** a atual, e o “mostrar agora” (`/api/apps/show`) também a substitui (vale o pedido mais novo); já com um “mostrar agora” ativo, `/api/notify` responde `409`. Ao terminar, o relógio volta à tela anterior. O texto fica só num buffer
de 49 B na RAM: nunca vai para `/api/state`, diagnóstico, log, backup ou arquivos, e é apagado no fim. Reiniciar
o relógio também o apaga.

```bash
curl -i -H "X-SmallTV: 1" -H "Authorization: Bearer SUA_CHAVE" -H "Content-Type: application/json" -d '{"text":"Porta aberta","s":10,"pause":1}' http://smalltv.local/api/notify
```

No Home Assistant, junto do `rest_command` da seção 2 (`smalltv_auth` é o mesmo segredo). O texto vai entre aspas
no `payload`; como o relógio recusa escapes, não use o filtro `tojson` nem textos com aspas ou barra invertida:

```yaml
rest_command:
  smalltv_mensagem:
    url: "http://smalltv.local/api/notify"   # ou o IP do relógio
    method: POST
    content_type: "application/json"
    headers:
      X-SmallTV: "1"
      Authorization: !secret smalltv_auth
    timeout: 5
    payload: >-
      {"text":"{{ text }}","s":{{ s | int(10) }},"pause":{{ pause | int(0) }}}

automation:
  - alias: "SmallTV: porta da frente aberta"
    trigger:
      - platform: state
        entity_id: binary_sensor.porta_entrada
        to: "on"
    action:
      - service: rest_command.smalltv_mensagem
        data:
          text: "Porta aberta"
          s: 10
          pause: 1
```

Não use o aviso para o que muda toda hora (isso é para os valores dos mostradores), e lembre que uma mensagem
aceita pode ser lida por quem estiver diante do relógio: não mande nada sigiloso. Em Tasker ou MacroDroid no
Android, crie uma ação **HTTP POST** para `http://smalltv.local/api/notify`, tipo `application/json`, com o corpo
acima e os cabeçalhos `X-SmallTV: 1` e `Authorization: Bearer SUA_CHAVE`.

## English summary

Home Assistant (or any script on your network) can push values to the clock with `POST /api/apps/data`, and an
installed format-2 face draws them with `{x.field}`.

1. In the clock panel, open **Settings → Home Assistant** and tap **Create key**. The key writes data, shows short messages and can also
   choose an installed face to show for up to 60 seconds; it does not open the panel or change permanent settings.
2. Use the `rest_command` and automation above. Put `Bearer <key>` in `secrets.yaml`, use `smalltv.local`
   (or the clock's IP address if your Home Assistant does not resolve `.local` names), and send the header
   `X-SmallTV: 1`.
3. Body: `{"ttl": 10..86400, "values": {...}, "live": {...}}`, 1 to 10 fields per request (1 to 8 on 1.26.x), names `[a-z0-9_]{1,8}`, values text up to
   24 bytes (15 on 1.26.x) or a 32-bit integer, optional `live` (`[step, min, max]` with `step` `-1|0|1` on up to 4 active fields), 768 bytes max (512 on 1.26.x).
   The clock keeps 30 fields in RAM (18 on 1.26.x), shared by all senders. Each field expires after its `ttl` and then shows `--`.
4. `POST /api/apps/image` uploads a JPEG (<= 64 KB multipart, or `?clear=1` to remove) to `/live.jpg` for `"$live"` image layers.
5. Send on state change and every 5 minutes, not every few seconds.

`POST /api/apps/show` accepts only `{"pkg":"installed-id","s":5..60}` and temporarily shows that package; busy
requests are rejected without a queue, and the same write key authorizes the screen change.

`POST /api/notify` shows a short message: `{"text":"...","s":3..30,"pause":0|1}` with `text` 1 to 48 bytes of valid UTF-8
(no quotes, backslashes or newlines), `s` defaulting to 10 and `pause` allowing it during a Pomodoro break. It uses
the same write key, replaces the current message, is accepted at most once every 3 seconds (`429`), never lights a
screen turned off at night and is rejected with `409` when the screen is busy. The text lives only in a 49-byte RAM
buffer: never in `/api/state`, diagnostics, logs, backups or files.
