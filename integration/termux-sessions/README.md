# Sessões locais no Switch

Teste independente de HTTPS e sessões SQLite sobre o NetDll do ReXGlue. Não inicia jogos, não usa contas de plataformas e não instala certificados no sistema.

Para gerar o pacote, execute `python3 bundle.py ReXGlue-Sessions.nro SessaoNX.pyz` com o NRO compilado pela ação switch-sessions. O arquivo PYZ é um ZIP com o aplicativo e o script Python.

No Android, salve SessaoNX.pyz em Download. Use uma rede privada de confiança e mantenha o Switch e o celular com data e hora corretas. No Termux, entre em `~/storage/downloads` e execute `python SessaoNX.pyz --bind IP_DO_CELULAR`. Caso falte o comando openssl, instale openssl-tool no Termux. O servidor usa a porta TCP 28617. Não abra portas no roteador.

Deixe o processo rodando. Extraia o novo Sessao-XXXXXX.zip na raiz do cartão SD, mesclando a pasta switch. O ZIP contém um token temporário privado, o certificado público do laboratório, o IPv4 e o aplicativo. Não compartilhe esse ZIP. A chave privada permanece no diretório temporário do Termux. Cada reinício exige uma nova cópia da configuração.

Abra ReXGlue Sessions no hbmenu em modo de memória completa. O sinal de sucesso é RESULT: PASS após o encerramento do runtime. O telefone deve mostrar POST 201, GET 200, DELETE 204, GET 404. O 404 final confirma a remoção da sessão. O relatório fica em switch/ReXGlue-Sessions/result.txt. Não envie lab.txt.

O servidor termina após 15 minutos ou Ctrl+C. O ZIP temporário é removido na saída normal. Para remover o teste do SD, exclua apenas a pasta switch/ReXGlue-Sessions.
