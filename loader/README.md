# SmallTV Loader

Firmware pequeno, separado do relógio, para instalar outro firmware no **GeekMagic SmallTV Ultra (ESP8266)** em duas etapas, sem cabo. Ele mostra na tela a rede e o endereço, a barra de progresso do envio e o resultado, com as cores, o tomate e a fonte em pixels do Pomo Desk.

![As telas do loader: início em inglês e em português, envio, reinício, falha e envio em alemão](docs/img/folha-telas.png)

Telas tiradas do banco de testes no PC (`teste/`), não do relógio.

**Ainda em teste.** Não substitui a instalação estável do [README](../README.md#install): ela continua igual até o loader passar no Ultra de verdade, do início ao fim, e sair num release. Use só no SmallTV Ultra com ESP8266 (não no Pro, SD Pro, ESP32 ou clones) e tenha um plano de recuperação por cabo antes de gravar. Trocar de firmware pode formatar a memória de fotos.

## Para que serve

- **Primeira instalação:** o atualizador de fábrica de algumas unidades reserva tanto espaço para fotos que recusa um firmware completo (`Not Enough Space`). O loader tem cerca de 290 KB e passa por ele; depois, a página dele aceita o firmware inteiro.
- **Trocar de firmware e voltar:** com o loader é possível instalar o firmware original da GeekMagic ou outro firmware para ESP8266, e depois voltar ao Pomo Desk.

## Como usar

1. Antes de trocar, salve o backup no painel do Pomo Desk (**Fazer backup**, em Segurança): ajustes, histórico e mostradores num arquivo.
2. Envie `smalltv-loader.bin` pela página de atualização do firmware que está no relógio: no original da GeekMagic, **Firmware Upgrade**; no Pomo Desk, pelo [modo de recuperação](../README.md#if-something-goes-wrong), que aceita firmware sem a assinatura do projeto.
3. O relógio reinicia no loader e mostra **SmallTV-Loader** e **192.168.4.1**. Conecte o celular ou o computador à rede aberta `SmallTV-Loader` e abra `http://192.168.4.1`.
4. Escolha o **.bin** do firmware (o `.bin.gz` não é aceito) e envie. A tela mostra "Atualizando", a barra com a porcentagem e "Não desligue"; no fim, "Reiniciando", e o firmware novo abre.
5. De volta ao Pomo Desk, use **Restaurar backup** no painel.

Se o arquivo for recusado (não é um firmware do ESP8266, está cortado, corrompido ou é um `.bin.gz`), a tela mostra o motivo e "Nada mudou": o loader continua no ar e dá para tentar de novo sem desligar. A tela fala o idioma do navegador que abriu a página (pt, en, es ou de); antes disso, inglês.

![Página de envio do loader](docs/img/pagina-envio.png)

A rede `SmallTV-Loader` é aberta e o loader confere a integridade do arquivo (cabeçalho, tamanho e CRC), não quem o enviou. Use num lugar controlado e só pelo tempo da troca.

## O que ele confere antes de gravar

- **Primeiro pedaço, antes do `Update.begin()`:** recusa `.bin.gz` (o gerenciador de boot descompactaria um `.gz` cortado por cima do programa) e imagens de outro chip (precisa de `0xE9` e ponto de entrada em `0x40100000`..`0x4010FFFF`).
- **A cada pedaço e no fim, antes do `Update.end(true)`:** o cabeçalho do programa em `0x1000`, o tamanho e o CRC-32 que o `elf2bin` grava em 4112..4119. Arquivo cortado ou corrompido não chega a ser agendado, e em toda falha o comando do gerenciador de boot é apagado.

Não toca em LittleFS, EEPROM nem na memória RTC.

## Gerar o binário

Com o mesmo `arduino-cli` e o núcleo ESP8266 3.1.2 do firmware (instalação em [docs/TECHNICAL.md](../docs/TECHNICAL.md)):

```sh
sh loader/build.sh
```

O resultado é `loader/dist/smalltv-loader.bin`, com `SHA256SUMS.txt`, a licença e os avisos. O build confere o cabeçalho, o tamanho e o CRC do binário (`verify_image.py`) e falha acima de **315.920 bytes**, o tamanho do loader que já sabemos que o atualizador de fábrica aceita. O binário publicado é sempre compilado sem `LOADER_SSID`.

Banco de testes no PC (Linux ou WSL, g++), com um firmware de verdade:

```sh
sh loader/teste/teste.sh build/smalltv-pomodoro.ino.bin
```

Ele compila o `loader.cpp` contra um núcleo de mentira com a tela emulada, envia o arquivo bom e versões estragadas (`.gz`, cortado, bit trocado, byte a mais, outro chip, envio interrompido) e grava as telas em `loader/build/telas/`. Não substitui o teste no relógio.

## Autoria e licença

Escrito por Davi Mattos ([davicorrea0](https://github.com/davicorrea0)), sob a licença do repositório ([GPL-3.0](../LICENSE)). A mesma tela de envio foi escrita também para o [smalltv-mod](https://github.com/giovi321/smalltv-mod), projeto parceiro de giovi321 ([PR #109](https://github.com/giovi321/smalltv-mod/pull/109)); a base mínima do servidor de envio veio de lá, sob WTFPL ([LICENSE.smalltv-mod](LICENSE.smalltv-mod)). A fonte é a 5x7 da Adafruit GFX (BSD, aviso em `src/loader_font.h`). Detalhes em [NOTICE](NOTICE).
