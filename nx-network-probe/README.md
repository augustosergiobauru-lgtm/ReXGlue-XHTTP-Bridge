# NX Network Probe — 0.1
Diagnóstico independente, não é FIFA, não usa serviços EA/Microsoft, não altera o jogo, a conta, a autenticação ou licenciamento.

## Teste físico
1. No Redmi, instale Python no Termux (se necessário: pkg install python).
2. No Termux, vá à pasta onde está server.py. Execute: python server.py --bind 0.0.0.0
3. Nas configurações Wi-Fi do Redmi, consulte o IP local. Switch e Redmi devem estar na mesma rede Wi-Fi, sem isolamento de clientes.
4. Extraia a pasta switch do pacote SD na raiz do cartão.
5. Edite switch/nx-net-probe/host.txt para conter apenas o IP local do Redmi. Exemplo fictício: 192.168.1.100.
6. Abra nx-net-probe.nro via hbmenu. Aguarde os resultados e pressione + para sair. Envie result.txt (na mesma pasta) e a saída do Termux.
7. Pare o servidor no Termux com Ctrl+C. Use apenas na sua LAN confiável. Não encaminhe as portas no roteador.

TCP e UDP usam 8765 e HTTP local usa 8766. A consulta DNS de example.com só resolve o nome em IPv4; não faz conexão com o site. HTTP é um teste sintético sem credenciais, não um substituto de HTTPS.

## Evidência
Host Linux: compilação C e testes TCP/UDP/HTTP reais em 127.0.0.1 aprovados. DNS não executado no host. NRO e execução física são etapas distintas. Mesmo com todos os resultados PASS, isso valida a rede nativa do Switch, não a camada XAM do FIFA ou o FUT.
