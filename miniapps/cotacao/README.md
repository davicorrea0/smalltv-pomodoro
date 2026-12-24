# cotacao: dólar, euro e bitcoin no relógio

Mostra o **dólar**, o **euro** e o **bitcoin** em reais, um por vez. O fundo fica verde quando a moeda subiu no dia,
vermelho quando caiu e amarelo quando está estável. A tela é o pacote [`cotacao.json`](cotacao.json) (nenhum código novo no
firmware).

![Os oito estados da tela: sem dados, dólar, euro e bitcoin subindo, caindo e estáveis, falha na leitura e pior caso](cotacao-estados.png)

Precisa do firmware **1.27.0** ou mais novo (o pacote usa 12 condições e a 1.26.x aceita 8).

É informação para acompanhar no dia a dia, não recomendação de compra ou venda. O valor pode chegar atrasado e não é o
mesmo do cartão ou da casa de câmbio.

## Como funciona

```
 AwesomeAPI (HTTPS, a cada 10 min) ──> cotacao.py (no seu PC) ──> relógio (rede local)
```

| Campo | O que é | Exemplo |
| --- | --- | --- |
| `ct_v` | valor de compra em reais, em até 5 caracteres; `--` se a leitura falhou | `5,65`, `280K` |
| `ct_m` | moeda e sentido do dia: `+` subiu, `-` caiu, `=` variou menos de 0,05 % | `USD+` |

- Se a consulta falhar, a última leitura vale por 1 hora e só então vira `--`. Uma moeda sem valor bom sai do rodízio.
- Se o PC parar de enviar, em 15 minutos a tela mostra SEM DADOS.
- No fim de semana, o dólar e o euro ficam no último valor de sexta-feira.

## Instalar

1. No painel do relógio, em *Miniapps → Instalar miniapp de um arquivo*, envie [`cotacao.json`](cotacao.json) e crie a
   **chave de escrita** em *Ajustes → Home Assistant*.
2. Confira, sem enviar nada ao relógio (Python 3, só biblioteca padrão):
   ```powershell
   python miniapps/cotacao/cotacao.py ver
   ```
3. Envie:
   ```powershell
   $env:SMALLTV_CHAVE = "sua_chave_de_32_hex"
   python miniapps/cotacao/cotacao.py enviar --relogio 192.168.0.50
   ```
   `--moedas usd,btc` escolhe quais e em que ordem, `--trocar 30` diz os segundos de cada uma e `--uma-vez` envia e sai.

A chave do relógio vem da variável `SMALLTV_CHAVE` e vai só ao relógio, na rede local.

## Nem todos os miniapps cabem juntos

O relógio guarda **30 campos, somados entre todos os miniapps**. Casa, Música e Uso de IA usam até 28; a Cotação usa 2 e
fecha a conta. Com mais algum, o relógio recusa o envio e o script avisa o que fazer.

## Dados

[AwesomeAPI](https://docs.awesomeapi.com.br/api-de-moedas), sem chave e sem conta. Sem chave, ela guarda a resposta por 1
minuto; aqui são 6 consultas por hora. A tela mostra o crédito.

## Testes

```powershell
python -I miniapps/cotacao/test_cotacao.py
```
