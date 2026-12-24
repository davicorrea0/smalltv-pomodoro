# ar-sol: índice UV e qualidade do ar no relógio

Mostra o **índice UV** e a **qualidade do ar** da sua cidade. O sol põe óculos quando o UV chega a 6 e a nuvem põe
máscara quando o ar passa de 100. A tela é o pacote [`ar-sol.json`](ar-sol.json) (nenhum código novo no firmware).

![Os oito estados da tela: sem dados, faixas de UV e de ar, noite, falha no ar e pior caso](ar-sol-estados.png)

Precisa do firmware **1.27.0** ou mais novo (o pacote usa 9 condições e a 1.26.x aceita 8).

## Como funciona

```
 Open-Meteo (HTTPS, a cada 15 min) ──> ar_sol.py (no seu PC) ──> relógio (rede local)
```

| Campo | O que é | Exemplo |
| --- | --- | --- |
| `as_uv` | índice UV de agora, arredondado; `--` se a leitura falhou | `7` |
| `as_ar` | qualidade do ar de agora no índice dos Estados Unidos (US AQI); `--` se a leitura falhou | `42` |

| UV | Tela | | Ar (US AQI) | Tela |
| --- | --- | --- | --- | --- |
| 0 a 2 | BAIXO | | 0 a 50 | BOM |
| 3 a 5 | MODERADO | | 51 a 100 | MODERADO |
| 6 e 7 | ALTO | | 101 a 150 | ATENCAO (grupos sensíveis) |
| 8 a 10 | MUITO ALTO | | 151 ou mais | RUIM |
| 11 ou mais | EXTREMO | | | |

- São valores de **modelo de previsão**, não de uma estação na sua rua.
- O UV já considera as nuvens. À noite ele é 0 de verdade, e isso não se confunde com falha.
- Uma falha passageira não muda a tela: a última leitura boa vale por 90 minutos e só então vira `--`.
- Se o PC parar de enviar, em 45 minutos a tela mostra SEM DADOS.

## Privacidade

- Sem conta e sem chave na Open-Meteo.
- A posição é arredondada para uma casa decimal (cerca de 11 km) antes de ser gravada e enviada. O nome da cidade só é
  enviado à busca da Open-Meteo, ao configurar.
- A chave de escrita do relógio vem da variável `SMALLTV_CHAVE` e vai só ao relógio, na rede local.
- A configuração fica fora do repositório: `%LOCALAPPDATA%\smalltv-ar-sol` no Windows, `~/.local/state/smalltv-ar-sol` no
  Linux e no macOS, ou a pasta da variável `AR_SOL_DIR`.

## Instalar

1. No painel do relógio, em *Miniapps → Instalar miniapp de um arquivo*, envie [`ar-sol.json`](ar-sol.json) e crie a
   **chave de escrita** em *Ajustes → Home Assistant*.
2. Escolha a cidade (Python 3, só biblioteca padrão):
   ```powershell
   python miniapps/ar-sol/ar_sol.py configurar --cidade "Campinas"
   ```
   Se vier outra cidade de mesmo nome, repita com `--opcao 2`. Também aceita `--lat` e `--lon`.
3. Confira, sem enviar nada ao relógio:
   ```powershell
   python miniapps/ar-sol/ar_sol.py ver
   ```
4. Envie:
   ```powershell
   $env:SMALLTV_CHAVE = "sua_chave_de_32_hex"
   python miniapps/ar-sol/ar_sol.py enviar --relogio 192.168.0.50
   ```
   Com `--uma-vez`, envia e sai (para o Agendador de Tarefas ou o cron).

## Nem todos os miniapps cabem juntos

O relógio guarda **30 campos, somados entre todos os miniapps**. Casa, Música e Uso de IA usam até 28; o Ar e Sol usa 2 e
fecha a conta. Com mais algum, o relógio recusa o envio e o script avisa o que fazer.

## Dados

[Open-Meteo](https://open-meteo.com/) (CC BY 4.0), gratuita para uso não comercial; veja os
[termos](https://open-meteo.com/en/terms). A tela mostra o crédito. São 8 consultas por hora.

## Testes

```powershell
python -I miniapps/ar-sol/test_ar_sol.py
```
