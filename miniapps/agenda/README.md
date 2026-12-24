# agenda: o próximo compromisso no relógio

Mostra o **próximo compromisso de hoje** do Google Agenda, do Outlook ou do iCloud. Nos últimos 15 minutos conta quanto
falta; na hora, o sino toca na tela. A tela é o pacote [`agenda.json`](agenda.json) (nenhum código novo no firmware).

![Os oito estados da tela: sem dados, às 15:00, faltam 12 minutos, agora, livre, dia inteiro, falha na leitura e pior caso](agenda-estados.png)

Precisa do firmware **1.27.0** ou mais novo.

## Como funciona

```
 endereço secreto iCal (HTTPS, a cada 10 min) ──> agenda.py (no seu PC) ──> relógio (rede local)
```

| Campo | O que vai | Tela |
| --- | --- | --- |
| `ag_h` | `15:00` | horário do próximo, fundo turquesa |
| | `12` | minutos que faltam, fundo âmbar |
| | `AGORA` | está acontecendo, fundo coral e sino |
| | `DIA` | só há evento de dia inteiro, fundo lilás |
| | `LIVRE` | nada mais hoje, fundo verde |
| | `--` | não deu para ler o calendário |
| `ag_t` | o título, em até 18 letras | `Reunião de equipe` |

- Com um bloco longo acontecendo, a reunião que está para começar ganha a tela 15 minutos antes.
- Só aparecem os compromissos de hoje, no fuso deste PC.
- Se o calendário não responder, a última leitura vale por 2 horas e só então vira `--`.

## O endereço do calendário é um segredo

Quem tem esse endereço lê a sua agenda inteira. Por isso:

- ele é pedido **sem aparecer na tela** e fica só neste PC, em `calendario.json`, fora do repositório:
  `%LOCALAPPDATA%\smalltv-agenda` no Windows, `~/.local/state/smalltv-agenda` no Linux e no macOS, ou a pasta da variável
  `AGENDA_DIR`;
- nunca aparece em mensagem, em `ultimo.txt` nem vai ao relógio, e redirecionamento não é seguido;
- ao relógio vão **só o horário e o título**. Local, descrição e convidados ficam no PC;
- evento marcado como particular aparece como `Compromisso`. Para esconder todos os títulos, configure com `--sem-titulo`;
- se ele vazar, gere outro nas configurações do seu calendário.

O título vai pela rede local sem criptografia, como todo dado que o relógio recebe.

## Instalar

1. No painel do relógio, em *Miniapps → Instalar miniapp de um arquivo*, envie [`agenda.json`](agenda.json) e crie a
   **chave de escrita** em *Ajustes → Home Assistant*.
2. Copie o endereço iCal:
   - **Google Agenda:** no computador, *Configurações → (o seu calendário) → Integrar agenda → Endereço secreto no formato iCal*.
   - **Outlook:** *Configurações → Calendário → Calendários compartilhados → Publicar um calendário*, e copie o link ICS.
   - **iCloud:** compartilhe o calendário como *Calendário Público* e copie o link (`webcal://`). Ele fica legível para quem
     tiver o link.
3. Configure (Python 3, só biblioteca padrão) e cole o endereço:
   ```powershell
   python miniapps/agenda/agenda.py configurar
   ```
4. Confira, sem enviar nada ao relógio:
   ```powershell
   python miniapps/agenda/agenda.py ver
   ```
5. Envie:
   ```powershell
   $env:SMALLTV_CHAVE = "sua_chave_de_32_hex"
   python miniapps/agenda/agenda.py enviar --relogio 192.168.0.50
   ```

## O que ele entende do calendário

Fuso do próprio arquivo e horário de verão, dia inteiro, eventos que se repetem (por dia, semana, mês e ano), datas
puladas, uma ocorrência mudada de horário e cancelamentos. Uma regra que ele não entende **não é adivinhada**: o evento fica
de fora e o script diz quantos ficaram.

O Google e o Outlook podem levar algum tempo para refletir uma mudança nesse endereço. Um compromisso marcado para daqui a
pouco pode não aparecer.

## Nem todos os miniapps cabem juntos

O relógio guarda **30 campos, somados entre todos os miniapps**. Casa, Música e Uso de IA usam até 28; a Agenda usa 2 e
fecha a conta. Com mais algum, o relógio recusa o envio e o script avisa o que fazer.

## Testes

```powershell
python -I miniapps/agenda/test_agenda.py
```

Só biblioteca padrão, sem rede, com calendários inventados.
