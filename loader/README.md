# Loader experimental do Pomo Desk para SmallTV Ultra

É o instalador de duas etapas com tela e barra de progresso do [PR #109](https://github.com/giovi321/smalltv-mod/pull/109), em um projeto separado do firmware principal. Isso permite construir a variante do Pomo Desk sem depender de um binário antigo do outro projeto. O código de dispositivo está preservado no mesmo estado do commit `2d3b3f10c489f93857386cdde01968d2d5287410`; consulte [NOTICE](NOTICE) para origem e licenças. Esse loader de primeira instalação não é o carregador do painel web, nem o atualizador assinado do Pomo Desk.

**Bancada apenas.** Não substitui a instalação estável do [README](../README.md#install). Ainda falta confirmar o fluxo completo no Ultra físico; não use em ESP32, Pro, SD Pro ou clones. Separe um backup, a imagem original do modelo e um plano de recuperação serial antes de gravar. A troca do firmware pode formatar o armazenamento de fotos.

## Gerar o binário

Em Linux ou WSL com Python 3:

```sh
python3 -m venv /tmp/pomo-loader-venv
. /tmp/pomo-loader-venv/bin/activate
python -m pip install platformio==6.1.19
sh loader/build.sh
(cd loader/dist && sha256sum -c SHA256SUMS.txt)
```

O resultado é `loader/dist/pomo-desk-ultra-loader-experimental.bin`. O build verifica os cabeçalhos, tamanho e CRC do binário do loader e recusa se ultrapassar 320 KiB; esse limite não significa que qualquer firmware de fábrica o aceite. O layout temporário é 4M1M; o firmware final instala seu próprio layout.

## Ensaio no Ultra físico

1. Antes de começar, baixe também o [Pomo Desk v1.26.10 **.bin**](https://github.com/davicorrea0/smalltv-pomodoro/releases/download/v1.26.10/smalltv-pomodoro-v1.26.10.bin) e o [SHA256SUMS do release](https://github.com/davicorrea0/smalltv-pomodoro/releases/download/v1.26.10/SHA256SUMS.txt). Confira o SHA-256 do arquivo baixado e rode `python3 loader/verify_image.py /caminho/smalltv-pomodoro-v1.26.10.bin` antes de enviá-lo.
2. Somente no **GeekMagic SmallTV Ultra com ESP8266**, abra **Firmware Upgrade** na página original do relógio e envie o `pomo-desk-ultra-loader-experimental.bin`. Se o original recusar o arquivo, pare; não tente gravar outra variante.
3. Registre a tela com rede e endereço. No build padrão, entre na rede `SmallTV-Loader` e abra `http://192.168.4.1/`. Use em ambiente controlado: essa rede é aberta; o CRC verifica integridade e **não** autentica o remetente nem o arquivo.
4. Envie o **.bin cru** do Pomo Desk. Não envie `.bin.gz`, `.sig` nem um arquivo de outro modelo. Filme a barra de progresso, o reinício e a primeira tela do Pomo Desk sem interromper a alimentação. Se houver erro, guarde a mensagem e o vídeo; não improvise com outras imagens.

Critério para considerar a troca do loader da instalação estável: observar e registrar os passos 2–4 no Ultra real, incluindo rede/IP corretos, progresso de envio e boot do firmware final. O teste de cabeçalho e CRC não substitui essa validação.
