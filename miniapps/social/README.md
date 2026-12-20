# social: inscritos e seguidores no relógio

Mostra no relógio, em número grande, os **inscritos de um canal do YouTube** ou os **seguidores de um usuário do GitHub**.
Com as duas redes configuradas, a tela mostra uma de cada vez e troca a cada 30 s. A tela é o pacote
[`social-contador.json`](social-contador.json) (nenhum código novo no firmware).

![Os seis estados da tela: sem dados, YouTube 12,4K, GitHub 987, falha na leitura, zero de verdade e o pior caso, 1,23M](social-contador-estados.png)

Inspirado nos contadores de redes sociais do [AWTRIX](https://github.com/Blueforcer/awtrix3). Nenhum código, ícone ou logo
foi copiado: a TV de tubo e o `</>` são desenhos nossos, genéricos, e os nomes das redes aparecem só como texto, para dizer
de onde vem o número.

## Como funciona

```
 YouTube Data API v3 ──┐   (HTTPS, a cada 5 min)
 GitHub REST API ──────┤
                       ▼
              social.py (no seu PC)
                       │  POST /api/apps/data  {"ttl":900,"values":{"so_n":"12,4K","so_r":"yt"}}
                       ▼  (rede local, chave de escrita do relógio)
              relógio: pacote social-contador
```

O relógio recebe só **2 campos de texto**:

| Campo | O que é | Exemplo |
| --- | --- | --- |
| `so_n` | o número, já curto: até 9999 vai inteiro; daí em diante, 3 algarismos significativos e sempre para baixo (nunca exagera); `--` quando a leitura falhou | `987`, `12,4K`, `1,23M` |
| `so_r` | a rede que está na tela | `yt` ou `gh` |

Por que 2 e não 3: o armazém do relógio tem **30 campos somados entre todos os miniapps** (24 bytes cada, só na RAM). Os
exemplos da casa usam 12, a Música 5 e o Uso de IA até 11 (8 + 2 do Antigravity + o alerta dos hooks): 28. O Social cabe
nos 2 que sobram, e por isso não manda a hora da leitura. A idade é tratada pelo próprio script (abaixo). No relógio
1.26.x o armazém tem 18 campos: lá o Social não cabe junto com a casa, a Música e o Uso de IA, e o relógio recusa o envio
(o script avisa "armazém cheio").

| Situação | O que vai | O que a tela mostra |
| --- | --- | --- |
| leitura boa nos últimos 15 min | o número | faixa da rede (coral para o YouTube, violeta para o GitHub) e o número |
| a API falhou, ou a última leitura boa tem mais de 15 min | `so_n` = `--` | faixa âmbar, `--` e SEM LEITURA |
| o PC parou de enviar (o `ttl` de 15 min venceu) | nada | `?`, SEM DADOS e `--` |
| a conta tem mesmo 0 | `0` | `0` (zero de verdade nunca se confunde com falha) |

Uma falha passageira não muda a tela: o último número bom continua valendo por 15 minutos, e só então vira `--`.

### YouTube

- `GET https://www.googleapis.com/youtube/v3/channels?part=statistics&forHandle=@canal` (ou `&id=UC...`), campo
  `statistics.subscriberCount`.
- **O número vem arredondado para baixo, em 3 algarismos significativos**: é o que a API pública entrega (um canal com
  12.487 inscritos aparece como 12.400, e a tela mostra `12,4K`). Não há como obter o número exato sem ser o dono do
  canal pelo OAuth, o que este miniapp não faz.
- Canal que esconde o número de inscritos (`hiddenSubscriberCount`) mostra `--`, nunca 0.
- Cada consulta custa **1 unidade** da cota padrão de **10.000 por dia** do seu projeto (reinicia à meia-noite do horário
  do Pacífico). Consultando a cada 5 minutos, são 288 unidades por dia.

### GitHub

- `GET https://api.github.com/users/{usuario}`, campo `followers`, **sem token**.
- Sem token, o GitHub aceita **60 consultas por hora por IP** (o limite é de todos os programas do seu IP, não só deste).
  A cada 5 minutos são 12. Se o limite estourar, o script espera o horário de reinício que o GitHub informa.
- Perfil **privado** devolve `followers` = 0 para quem não é o dono. Nesse caso a tela mostra `0`, que é o que a API
  diz; use um perfil público. O `social.py ver` avisa quando o GitHub devolve 0.

Fontes oficiais (lidas em 20/12/2026):
[channels.list](https://developers.google.com/youtube/v3/docs/channels/list),
[recurso channels](https://developers.google.com/youtube/v3/docs/channels),
[custo de cota](https://developers.google.com/youtube/data/determine_quota_cost),
[chave no cabeçalho x-goog-api-key](https://docs.cloud.google.com/docs/authentication/api-keys-use),
[GET /users/{username}](https://docs.github.com/en/rest/users/users#get-a-user),
[limites da API do GitHub](https://docs.github.com/en/rest/using-the-rest-api/rate-limits-for-the-rest-api).

## Regra da K13: credencial não sai da máquina

- A **chave da YouTube Data API** é sua (criada no seu projeto do Google Cloud). Fica só em `social.json`, na pasta de
  estado deste PC, **fora do repositório**:
  - Windows: `%LOCALAPPDATA%\smalltv-social\social.json`
  - Linux/macOS: `~/.local/state/smalltv-social/social.json` (criado só para o dono, 0600)
  - ou a pasta da variável `SOCIAL_DIR`.
- O arquivo é gravado de forma **atômica** (temporário na mesma pasta e troca de uma vez): uma queda no meio deixa o
  arquivo antigo intacto.
- A chave é pedida **sem eco** (`configurar` não a aceita na linha de comando, que ficaria no histórico do terminal).
- Ela vai **somente** a `www.googleapis.com`, por HTTPS, no cabeçalho `x-goog-api-key` (nunca na URL). O script confere
  o host antes de mandar o cabeçalho e não segue redirecionamento.
- Nunca é impressa, registrada em `ultimo.txt` nem enviada ao relógio. O teste
  `test_chave_do_youtube_nao_sai_em_lugar_nenhum` garante isso com uma chave falsa.
- A **chave de escrita do relógio** (32 hex, criada no painel em Ajustes → Home Assistant) vem da variável
  `SMALLTV_CHAVE`, como na Música e no Uso de IA, e vai só ao relógio da rede local (IP privado ou nome `.local`, sem
  proxy). A senha do painel não é usada.
- Restrinja a chave do YouTube no Google Cloud (API restrita à YouTube Data API v3). Se ela vazar, apague-a no console e
  crie outra (`social.py configurar --trocar-chave`).
- O Google pede **um projeto de API por pessoa**: não compartilhe a sua chave nem a ponha em código.

## Instalar

1. **No painel do relógio:** em *Miniapps → Instalar miniapp de um arquivo*, envie
   [`social-contador.json`](social-contador.json) e crie/copie a **chave de escrita** em *Ajustes → Home Assistant*.
2. **Chave do YouTube** (só se for usar o YouTube): no [Google Cloud Console](https://console.cloud.google.com/), crie um
   projeto, ative a *YouTube Data API v3* e crie uma *chave de API* restrita a ela.
3. **Configurar** (Python 3, só biblioteca padrão):
   ```powershell
   python miniapps/social/social.py configurar --youtube @seucanal --github seuusuario
   ```
   A chave do YouTube é pedida em seguida, sem aparecer na tela. Use `--sem-youtube` ou `--sem-github` para tirar uma
   rede e `--decimal .` para `12.4K` em vez de `12,4K`.
4. **Conferir** (consulta as redes e mostra o que seria enviado; nada vai ao relógio):
   ```powershell
   python miniapps/social/social.py ver
   ```
5. **Enviar:**
   ```powershell
   $env:SMALLTV_CHAVE = "sua_chave_de_32_hex"
   python miniapps/social/social.py enviar --relogio 192.168.0.50
   ```
   - `--rede youtube` ou `--rede github`: só uma rede na tela.
   - `--trocar 30`: segundos de cada rede na tela, com as duas configuradas (10 a 600).
   - `--uma-vez`: consulta, envia uma vez e sai (para agendar no Agendador de Tarefas ou no cron).

## Limites desta versão

- Só YouTube (inscritos) e GitHub (seguidores). Sem transmissão ao vivo, espectadores, ganho do dia ou outras redes.
- Uma rede por vez na tela.
- O número do YouTube é o público, com 3 algarismos significativos.

## Testes

```powershell
python -I miniapps/social/test_social.py
```

Só biblioteca padrão, sem rede: as respostas das APIs vêm de [`respostas/`](respostas/) (no formato das respostas
oficiais, com contas de exemplo) e o relógio é um servidor HTTP em `127.0.0.1`. A tela é conferida pelo
`sim/appdata_test.cpp` (campos `so_n,so_r`, desenho incremental igual ao quadro cheio, e a conta do armazém: 28 + 2 = 30)
e pela prévia em `sim/previas_miniapps.js`.
