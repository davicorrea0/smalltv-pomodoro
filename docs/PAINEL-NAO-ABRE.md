> 🇺🇸 **In English:** if the panel shows *"Could not download the panel from the website"* with *"Painel invalido"* below it, the browser did download the panel but the clock could not store it. After trying other firmwares this means the clock's file storage is unreadable, damaged or full. Open `http://CLOCK-IP/api/state` and look at `"fs":`. If `"ok":0`, or `used` is larger than or close to `total`, format the storage with `curl -X POST -H "X-SmallTV: 1" http://CLOCK-IP/api/format` (add `-u admin:PASSWORD` if the panel has a password). With `"ok":1`, first save your focus history from `http://CLOCK-IP/api/stats`. Details below, in Portuguese. Applies to versions up to 1.27.

# O painel não abre: "Não deu para baixar o painel do site"

Ao abrir o endereço do relógio no navegador, aparece:

> Não deu para baixar o painel do site. Ele é baixado uma vez (cerca de 20 KB) e fica guardado no relógio: conecte este aparelho à internet e recarregue a página.
>
> Painel invalido · Atualizar firmware

O que vem depois de "Painel invalido" é o que importa. Essa mensagem quer dizer que o navegador **conseguiu** baixar o painel do site, mas o relógio **não conseguiu guardá-lo**. A internet não é o problema.

Se em vez de "Painel invalido" aparecer um número (como `404`) ou `TypeError`, aí sim o navegador não conseguiu baixar ou enviar o painel: confira a internet do celular ou do computador e recarregue a página.

## Por que acontece

O painel, as fotos, os GIFs, os mostradores baixados e o histórico de focos ficam numa área da memória do relógio chamada "memória de arquivos". Quando você testa outros firmwares, eles podem gravar a própria memória deles no mesmo lugar.

Ao voltar para o SmallTV Pomodoro, essa área pode estar:

- **ilegível:** o relógio não consegue abri-la;
- **corrompida:** ela abre, mas com números sem sentido;
- **cheia:** não sobra espaço para o painel.

Nas versões até a 1.27, o relógio não formata essa área sozinho, para não apagar arquivos por engano. E o botão para formatar fica dentro do painel, que é justamente o que não carrega. A saída é um comando, explicado abaixo.

O **Apagar todos os dados pessoais** do modo de recuperação não resolve: quando a memória de arquivos não abre, ele limpa os ajustes e o Wi-Fi, mas não formata essa área.

## 1. Veja o estado da memória

Abra no navegador `http://IP-DO-RELOGIO/api/state` (troque pelo IP do seu relógio, veja [como achar](#onde-achar-o-ip-do-relógio)). Aparece um texto longo. Procure o trecho que começa com `"fs":`, por exemplo:

```text
"fs":{"ok":1,"l2":1,"mig":0,"used":1302528,"total":2072576}
```

| O que aparece | O que quer dizer | O que fazer |
|---|---|---|
| `"ok":0` | A memória não abre | Formatar (seção 3). Os arquivos já estavam perdidos |
| `"ok":1` e `used` **maior** que `total` | A memória está corrompida | Baixar o histórico e formatar (seções 2 e 3) |
| `"ok":1` e `used` quase igual a `total` | A memória está cheia | Baixar o histórico e formatar (seções 2 e 3) |
| `"ok":1` com bastante espaço livre | A memória está boa | Abra uma [issue](https://github.com/davicorrea0/smalltv-pomodoro/issues) com esse texto |

## 2. Baixe o histórico de focos (só com `"ok":1`)

Se apareceu `"ok":1`, o histórico ainda está lá e a formatação vai apagá-lo. Antes de formatar, abra `http://IP-DO-RELOGIO/api/stats` no navegador e salve a página (Ctrl+S ou Cmd+S) como `historico.json`.

## 3. Formate a memória de arquivos

**Pelo navegador** (mais rápido, direto na página do erro):

1. Na própria tela de erro do relógio, aperte `F12` e abra a aba **Console**.
2. Cole o comando abaixo e aperte Enter (se o Chrome ou Edge bloquear a colagem na primeira vez, digite `allow pasting`, dê Enter e cole de novo):

```js
fetch('/api/format', {method: 'POST', headers: {'X-SmallTV': '1'}}).then(r => r.text()).then(console.log)
```

**Ou pelo terminal (Windows, abra o PowerShell):**

```powershell
curl.exe -X POST -H "X-SmallTV: 1" http://IP-DO-RELOGIO/api/format
```

**Mac ou Linux** (abra o Terminal):

```bash
curl -X POST -H "X-SmallTV: 1" http://IP-DO-RELOGIO/api/format
```

- Troque `IP-DO-RELOGIO` pelo IP do seu relógio (algo como `192.168.0.50`).
- Se o painel tem senha, acrescente `-u admin:SUASENHA` antes do `http://`.
- A resposta deve ser `ok`, e o relógio reinicia sozinho. Se vier `falhou`, abra uma [issue](https://github.com/davicorrea0/smalltv-pomodoro/issues).
- Isso apaga tudo o que estava na memória de arquivos: fotos, GIFs, mostradores baixados, histórico de focos e a lista do rodízio. O Wi-Fi e os ajustes continuam.

Depois que o relógio voltar, abra o painel de novo pelo IP. Ele baixa o painel do site e passa a funcionar normalmente.

## Se o navegador pedir usuário e senha

A senha do painel fica salva nos ajustes e pode continuar lá depois de trocar de firmware. O usuário é **`admin`**, e a senha é a que você definiu antes. Muitas tentativas erradas bloqueiam o acesso por alguns segundos.

Se não lembrar a senha, use o modo de recuperação:

1. Tire o relógio da tomada e ligue de novo **3 vezes seguidas**, deixando ligado menos de 30 segundos em cada vez.
2. Conecte-se à rede `SmallTV-Recuperacao` (a senha aparece na tela do relógio) e abra `http://192.168.4.1`.
3. Toque em **Voltar aos ajustes de fábrica** e depois em **Reiniciar normalmente**. Isso tira a senha e mantém as fotos e o Wi-Fi.

## Onde achar o IP do relógio

- Na lista de aparelhos conectados do seu roteador (o nome começa com `smalltv-`).
- Em muitos computadores, `http://smalltv.local` também funciona. Um nome dado pelo roteador (como `smalltv.lan`) não funciona: o relógio só aceita o IP ou o `.local`.
- No modo de recuperação, o IP aparece no topo da página.

## Pedir ajuda a uma IA

Se preferir que alguém te guie passo a passo (ou rode o comando com você), cole o texto abaixo no Claude, no ChatGPT, no Antigravity ou em outro assistente:

```text
Leia este guia: https://github.com/davicorrea0/smalltv-pomodoro/blob/main/docs/PAINEL-NAO-ABRE.md
Tenho um GeekMagic SmallTV Ultra com o firmware SmallTV Pomodoro, e o painel mostra
"Não deu para baixar o painel do site" com "Painel invalido" embaixo.
Me guie pelo guia um passo de cada vez, como para um iniciante, e espere a minha
resposta antes de seguir. Meu computador é: [Windows / Mac / Linux]
```

## Se nada disso resolver

Abra uma [issue](https://github.com/davicorrea0/smalltv-pomodoro/issues) com o texto que aparece em `http://IP-DO-RELOGIO/api/state` e os firmwares que você testou antes. Se o relógio nem liga ou não entra no modo de recuperação, veja [RECUPERACAO.md](RECUPERACAO.md).
