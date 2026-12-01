# tomatepc: companheiro Windows reativo para o SmallTV Pomodoro

Faz o **Tomate do SmallTV Pomodoro** reagir em tempo real ao que acontece no seu PC Windows, mantendo a filosofia local-first do projeto (sem conta, sem nuvem, sem dependencias externas — apenas a biblioteca padrao do Python 3).

## O que o relogio passa a fazer

1. **Na tela do Pomodoro (`uiRenderPomodoro`) e no mostrador Tomate (`face_tomate`):**
   - **Distracao durante o foco (`DISTR`):** abre site ou launcher fora do foco (YouTube, redes, jogos) por 5 s com o timer rodando -> o Tomate faz cara de bronca com `!` e mostra o aviso no rodape. Na pausa nao da bronca.
   - **Reuniao / Call (`CALL`):** microfone ou camera ativos no Windows (Teams, Zoom, Meet, Discord) ou janela de reuniao -> Tomate com headset e LED vermelho no ar.
   - **Musica (`MUSICA`):** musica tocando no Windows (Spotify, navegador, YouTube Music via SMTC) -> Tomate com fone de ouvido (na pausa, fora de apps de foco, ou por 15 s quando muda de faixa).
   - **Ausente / AFK (`AFK`):** 3 minutos sem teclado/mouse ou tela bloqueada (`Win+L`) -> Tomate dorme e, se configurado, pausa o foco automaticamente.
   - **Carga alta (`QUENTE`):** CPU >= 85% ou GPU >= 90% por 6 s -> Tomate suando.
   - **Agente de IA / Build / Tarefa (`IA` / `FESTA`):** gatilhos instantaneos via hook do Claude Code, scripts ou atalho no teclado -> Tomate atento com brilho ambar (`IA`) ou pulando com confete (`FESTA`).
2. **Miniapp dedicado `pc-tomate.json`:** o Tomatinho canônico no mesmo palco do mostrador Tomatinho, com uma cena animada por estado (fone, notebook, suor, bocejo, chama; dormindo sem dados), título e subtítulo do PC no topo, barra do `pc_pct`, estado colorido e relógio no rodapé. Gerado por `sim/gerar_tomatinho_pc.py`; prévia em [`docs/img/tomatinho/pc-tomate.gif`](../../docs/img/tomatinho/pc-tomate.gif).

## Privacidade e seguranca (regra K13)

| O `tomatepc` faz | O `tomatepc` NAO faz |
|---|---|
| Le a janela ativa, inatividade e carga em memoria local | Gravar historico de janelas, titulos ou teclas em disco |
| Consulta o status de microfone/camera no registro local do Windows | Capturar audio, video ou capturas de tela |
| Envia 4 campos curtos (`pc_st`, `pc_tit`, `pc_sub`, `pc_pct`) ao IP local | Enviar dados para internet, usar proxy ou seguir redirecionamentos 30x |
| Usa `SMALLTV_CHAVE` (32 hex) e opcional `SMALLTV_SENHA` via variaveis de ambiente | Gravar senhas em arquivo de configuracao ou imprimir chaves em logs |

## Instalacao e uso

1. **No painel do relogio:**
   - Em **Ajustes → Home Assistant**, clique em **Criar chave** e copie a chave de 32 caracteres.
   - Em **Relogio → Mais mostradores → Instalar de um arquivo**, instale `sim/apps-seeds/pc-tomate.json`.
2. **No Windows (PowerShell):**
   ```powershell
   $env:SMALLTV_IP    = "192.168.1.50"   # ou smalltv.local
   $env:SMALLTV_CHAVE = "SUA_CHAVE_32_HEX"
   # Opcional (necessario apenas se o painel tiver senha, para ler fase do Pomodoro e auto-pausar AFK):
   $env:SMALLTV_SENHA = "SUA_SENHA_DO_PAINEL"

   # Teste rapido sem rede (mostra os 4 campos lidos do PC agora):
   python miniapps/tomatepc/tomatepc.py ver

   # Iniciar na bandeja do Windows (icone do Tomate + menu + atalhos globais):
   pythonw miniapps/tomatepc/tomatepc.py tray
   ```
   Para iniciar oculto sem console, voce tambem pode rodar `miniapps/tomatepc/iniciar-bandeja.vbs` (ou criar um atalho para ele em `shell:startup`).

## Atalhos globais (quando rodando na bandeja)

- `Ctrl + Alt + P`: iniciar ou pausar Pomodoro
- `Ctrl + Alt + S`: pular fase atual
- `Ctrl + Alt + D`: comemorar tarefa concluida (`FESTA` no relogio)
- `Ctrl + Alt + M`: pausar/retomar o monitoramento do `tomatepc`

## Gatilhos instantaneos (Claude Code e scripts)

Com o `tomatepc` rodando na bandeja (ou `enviar`), qualquer script local pode disparar uma reacao imediata no relogio:

```bash
python miniapps/tomatepc/tomatepc.py evento ia --tit "Claude Code" --sub "Esperando voce" --silencioso
python miniapps/tomatepc/tomatepc.py evento festa --tit "Build OK" --sub "Testes verdes" --silencioso
```

Exemplo em `~/.claude/settings.json`:
```json
{
  "hooks": {
    "Notification": [{
      "hooks": [{ "type": "command", "command": "python \"C:/caminho/miniapps/tomatepc/tomatepc.py\" evento ia --tit \"Claude Code\" --sub \"Sua vez\" --silencioso" }]
    }],
    "Stop": [{
      "hooks": [{ "type": "command", "command": "python \"C:/caminho/miniapps/tomatepc/tomatepc.py\" evento festa --tit \"Claude pronto\" --sub \"Resposta ok\" --silencioso" }]
    }]
  }
}
```

## Personalizacao

Ao iniciar pela primeira vez, o `tomatepc` cria `%LOCALAPPDATA%\tomatepc`. Voce pode colocar um `config.json` nessa pasta sobrescrevendo qualquer campo de `config_padrao.json` (`apps_foco`, `palavras_distracao`, `afk_s`, `cpu_quente_pct`, `nomes_amigaveis`, etc.) ou usar as opcoes direto no menu da bandeja.

## Testes

```bash
python -I miniapps/tomatepc/test_tomatepc.py
```
