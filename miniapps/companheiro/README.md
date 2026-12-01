# SmallTV Companheiro

O Companheiro roda na bandeja do Windows 10 ou 11 e envia ao relógio a faixa em reprodução e os limites de uso que o TokenSmall encontra. O Música envia título, artista e progresso, sem capa.

1. Instale o Python 3 para Windows. Mantenha as pastas do projeto juntas e abra o PowerShell na pasta `miniapps\companheiro`. Execute `.\setup.ps1`.
2. No arquivo que abrir, troque `"relogio": ""` por algo como `"relogio": "192.168.1.50"`, usando o IP do seu relógio. Salve. Os dois módulos vêm ligados. Use `false` para desligar algum e ajuste `intervalo` entre 5 e 60 segundos, se quiser.
3. No painel do relógio, crie a chave de escrita em **Ajustes → Home Assistant**. No Windows, abra **Gerenciador de Credenciais → Credenciais do Windows → Adicionar uma credencial genérica**. Use `SmallTV Companheiro` como endereço, `smalltv` como usuário e a chave de escrita como senha. Para um teste na sessão atual, também dá para usar a variável `SMALLTV_CHAVE` no PowerShell que inicia o app.
4. Clique com o botão direito no ícone **SmallTV Companheiro** perto do relógio do Windows e escolha **Sair**. Rode `.\setup.ps1` novamente para aplicar a configuração. O atalho também abre o programa quando você entra no Windows.

Se o ícone estiver oculto, clique na seta perto do relógio do Windows. Para ajustar a configuração depois, abra `%LOCALAPPDATA%\smalltv-companheiro` no Explorador de Arquivos, edite `config.json` e reinicie o Companheiro. A pausa deixa terminar um envio em andamento.

O TokenSmall usa os registros locais descritos no [guia do TokenSmall](../tokensmall/README.md). Para permitir também consultas aos comandos oficiais do Codex e do Antigravity, altere `tokensmall_cli` para `true`.

Para tirar o início automático, escolha **Sair** na bandeja e rode `.\setup.ps1 -Remover`.

Se o PowerShell bloquear scripts locais, execute `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\setup.ps1`. Para remover, acrescente `-Remover` ao final.
