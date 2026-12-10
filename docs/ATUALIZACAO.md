# Atualizar e trocar de firmware

[English](ATUALIZACAO.en.md) · [Español](ATUALIZACAO.es.md)

Como o relógio se atualiza pela rede, o que aparece na tela enquanto isso e como usar o **SmallTV Loader** para instalar outro firmware e voltar ao Smalltv Pomo Desk sem cabo.

> **Situação em dezembro de 2026.** A tela "Atualizando" chega na versão 1.28. O SmallTV Loader está em teste ([#277](https://github.com/davicorrea0/smalltv-pomodoro/pull/277)); até ele sair num release, a primeira instalação continua a do [README](README.pt.md#instalar).

## 1. Atualizar pela rede

Quando há versão nova, o painel avisa e mostra o que mudou. Toque em **Atualizar agora**. Também dá para enviar o arquivo à mão em **Ajustes → Atualizar firmware** (o `.bin` ou o `.bin.gz` com o `.sig` do mesmo release). O canal estável é o padrão; em **Ajustes**, *Receber versões de teste* oferece também as versões de teste.

Enquanto o arquivo chega, a tela do relógio mostra:

| Enviando | No fim | Se falhar |
|---|---|---|
| ![Atualizando, barra em 37 % e Não desligue](img/atualizacao/ota-atualizando.png) | ![Reiniciando com a barra cheia](img/atualizacao/ota-reiniciando.png) | ![Não atualizou, Nada mudou e Tente de novo](img/atualizacao/ota-falha.png) |
| "Atualizando", a barra com a porcentagem e **Não desligue**. | "Reiniciando": a versão nova abre sozinha em seguida. | "Não atualizou / Nada mudou" por 10 s; depois o relógio volta ao mostrador. O motivo aparece no navegador. |

Telas do simulador, no idioma escolhido no painel (português, inglês, espanhol, alemão, russo ou francês). A mesma tela aparece no **modo de recuperação**.

**Não desligue o relógio** enquanto a tela diz "Não desligue". Antes de trocar, o relógio confere o arquivo inteiro: tamanho, CRC, o `.gz` completo e a assinatura do projeto. Se algo não bater, nada muda e a versão atual continua.

## 2. Trocar de firmware com o SmallTV Loader

O SmallTV Loader é um firmware pequeno (cerca de 290 KB) que só serve para receber outro firmware. Ele resolve dois casos:

- **Primeira instalação** em relógios cujo atualizador de fábrica recusa o arquivo completo (`Not Enough Space`).
- **Trocar de firmware e voltar**, por exemplo para experimentar o [smalltv-mod](https://github.com/giovi321/smalltv-mod), outro firmware aberto para o SmallTV, e depois voltar ao Pomo Desk.

### Antes de começar

1. No painel do Pomo Desk, toque em **Fazer backup** (em Segurança). O arquivo `smalltv-backup-….json` leva ajustes, histórico de focos, mostradores, avisos, fotos e GIFs. Não leva senhas nem o Wi-Fi.
2. Baixe o `smalltv-loader.bin` e o `.bin` do firmware que você vai instalar. Use o `.bin` comum: o loader recusa o `.bin.gz`.

Trocar de firmware pode apagar a memória de fotos: é por isso que o backup vem primeiro.

### Passo a passo

1. **Envie o loader.** Saindo do Pomo Desk, abra o [modo de recuperação](README.pt.md#se-algo-der-errado) (desligue e ligue 3 vezes, menos de 30 s ligado em cada uma), entre na rede `SmallTV-Recuperacao`, abra `http://192.168.4.1`, toque em **Atualizar firmware** e envie o `smalltv-loader.bin`. Saindo do firmware de fábrica ou de outro firmware, use a página de atualização dele.
2. **Conecte à rede do loader.** O relógio reinicia e mostra a rede e o endereço. Entre na rede aberta `SmallTV-Loader`.
3. **Abra `http://192.168.4.1`** e escolha o `.bin`. A tela passa a falar o idioma do seu navegador.
4. **Envie e espere.** A tela mostra "Atualizando", a barra e "Não desligue"; no fim, "Reiniciando", e o firmware novo abre.

Se o arquivo for recusado (outro aparelho, `.bin.gz`, cortado ou corrompido), a tela mostra o motivo e "Nada mudou". O loader continua no ar: escolha o arquivo certo e envie de novo, sem desligar.

![As telas do SmallTV Loader: início, envio, reinício e falha](img/atualizacao/loader-telas.png)

*Telas do SmallTV Loader no banco de testes do PC.*

### No relógio de verdade

Fotos do teste de 10/12/2026 com o loader que deu origem ao SmallTV Loader, escrito para o smalltv-mod ([PR #109](https://github.com/giovi321/smalltv-mod/pull/109)). O fluxo é o mesmo; a versão do Pomo Desk muda as cores, o tomate e os textos.

| Rede e endereço | A rede no computador | A página de envio |
|---|---|---|
| ![O loader mostrando a rede SmallTV-Loader e o endereço 192.168.4.1](img/atualizacao/loader-inicio.jpg) | ![A rede aberta SmallTV-Loader na lista de redes do computador](img/atualizacao/loader-wifi.jpg) | ![O relógio na frente da página de envio aberta em 192.168.4.1](img/atualizacao/loader-pagina.jpg) |

| Enviando | O firmware novo no ar |
|---|---|
| ![Updating, barra em 37 % e Do not unplug](img/atualizacao/loader-enviando.jpg) | ![Painel do smalltv-mod 3.15.0 aberto depois da troca](img/atualizacao/smalltv-mod-painel.jpg) |

## 3. Voltar ao Pomo Desk

1. Na página de atualização do firmware que está no relógio, envie o `smalltv-loader.bin` (ou o `.bin` do Pomo Desk direto, se essa página aceitar o tamanho).
2. No loader, envie o `.bin` do Pomo Desk, como no passo a passo acima.
3. O Pomo Desk abre e pede o Wi-Fi pelo QR da tela, se precisar. Abra o painel e toque em **Restaurar backup** com o arquivo salvo antes.

**Firmware original da GeekMagic:** a volta para ele não foi testada num relógio de verdade desde o layout de memória da 1.24. Só tente com um adaptador USB-TTL de 3,3 V à mão para [regravar por cabo](RECUPERACAO.md).

## Crédito

O SmallTV Loader nasceu do loader que o autor do Pomo Desk escreveu para o [smalltv-mod](https://github.com/giovi321/smalltv-mod), projeto parceiro de giovi321 e colaboradores, sob a licença WTFPL. Código e detalhes em [`loader/`](../loader/).
