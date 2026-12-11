# Avisos sobre o mostrador (experimental)

O Smalltv Pomo Desk aceita avisos da rede local em dois tamanhos:

- **Faixa compacta (padrão):** aparece na parte inferior, com fonte 2×. O tamanho depende do texto, de uma a cinco linhas; o restante do mostrador continua visível.
- **Cartão grande:** ocupa 224 × 212 px da tela de 240 × 240 px, com letras adaptáveis de 2× a 4×. Use para um aviso que precisa chamar mais atenção. Uma borda do mostrador continua visível.

Ao expirar, o mostrador volta. O timer segue rodando nos dois formatos; não há fila, som, histórico nem envio à nuvem. Um aviso novo substitui o anterior.

## Prévia no simulador

Da esquerda para a direita: antes do envio, faixa compacta, cartão grande e mostrador restaurado ao expirar. O primeiro e o último quadro são idênticos.
Capturas produzidas pelo renderizador do firmware, não por um aparelho físico.

![Mostrador Tomate antes do aviso, com faixa compacta, com cartão grande e após expirar](img/avisos/aviso-tomato.png)

![Mostrador Analógico antes do aviso, com faixa compacta, com cartão grande e após expirar](img/avisos/aviso-analog.png)

## Enviar um aviso

No painel, abra **Mini apps** e crie a **chave de escrita** usada nas integrações.
Sem essa chave, o endpoint fica desligado. Use a chave como Bearer (a senha do
painel não a substitui). Use somente na sua LAN de confiança, nunca encaminhe
a porta do relógio para a internet, e não cole a chave em issues ou prints.

Envie um POST para /api/notify com Content-Type: application/json,
X-SmallTV: 1 e Authorization: Bearer <chave>:

    curl -X POST 'http://IP_DO_ULTRA/api/notify' \
      -H 'X-SmallTV: 1' \
      -H "Authorization: Bearer $SMALLTV_KEY" \
      -H 'Content-Type: application/json' \
      --data '{"text":"Máquina pronta","s":10}'

Para usar o cartão grande, acrescente `"large":1` ao JSON. Se omitir ou usar `"large":0`, aparece a faixa compacta.

text é uma linha de 1 a 80 bytes UTF-8, sem aspas, barras invertidas ou escapes. Acentos e cirílico seguem a fonte
já usada na tela; glifos que ela não tem aparecem como ?. O texto pode ocupar
até seis linhas no cartão. s é a duração, em segundos inteiros de 3 a 30 (padrão 10). O campo opcional pause aceita 0 (padrão) ou 1 para permitir o cartão nos intervalos curtos/longos, sem alterar a contagem. Nunca aparece durante o foco, mesmo pausado.

- 200: aceito; retorna ok e s. Só se aceita um envio a cada três segundos.
- 400: texto ou duração inválida. 413: o handler recusa corpos acima de 128 bytes.
  A camada HTTP ainda aplica seu próprio limite antes de entregar o corpo ao handler.
- 401: chave inválida. 403: sem chave ou sem o cabeçalho exigido.
- 409: tela ocupada. Não aparece em fotos/GIFs, no foco (mesmo pausado) ou em intervalos sem pause:1, em prévias/testes, na configuração inicial ou com a tela apagada.
- 429: limite de envio ou de autenticação. Respeite Retry-After.

Se o Pomodoro começar ou a tela apagar enquanto o aviso estiver na tela, ele
é descartado; não volta depois. Mensagens não vão para o estado da API, backup, log
ou flash. Não há mudança de brilho nem de configuração do mostrador.

## Para validar no SmallTV Ultra

1. Com o relógio parado em uma face, confira que sem chave a requisição é recusada.
2. Com chave válida, envie um aviso com acentos e observe a faixa e o cartão grande sem
   trocar de mostrador. Confira a volta limpa ao expirar e repita em uma face animada.
3. Envie duas vezes em menos de 3 s (a segunda dá 429); reenvie após 3 s, antes da
   expiração, e confirme que trocar de tamanho restaura a área descoberta sem resíduos.
4. Inicie o foco com um aviso em exibição. Confirme que o novo envio dá 409 e o
   aviso antigo não volta ao encerrar o foco. Repita com o brilho noturno em zero.
5. Envie pause:1 durante um intervalo e confira que a contagem continua; envie durante o foco e confira 409.
6. Repita com uma face importada e com rotação de tela de 180°, e compare memória
   livre e o comportamento da animação com e sem o cartão.
