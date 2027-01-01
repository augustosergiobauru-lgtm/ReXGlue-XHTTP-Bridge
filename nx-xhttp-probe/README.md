# NX XHTTP Probe 0.1
Independent diagnostic using the actual ReXGlue-XHTTP-Bridge v0.12 source pinned at d699124044d438c0ab80f98b61bc41bb34fce30b. No game code, authentication, account, EA endpoints or changes to the installed title. Bounded synthetic guest memory, no guest callbacks. HTTPS is checked against a short-lived, locally generated test CA only; untrusted root and wrong hostname must fail.

## Teste
No Redmi/Termux, mantenha a mesma rede privada do Switch. Instale openssl-tool caso o comando openssl não exista. Execute:
python https_server.py --ip 192.168.1.5 --output ~/storage/downloads/xhttp-probe

Isso gera host.txt, ca.pem e other-ca.pem. Copie os três arquivos públicos para switch/xhttp-probe/ no SD, junto do NRO. Não copie chaves privadas nem instale a CA no sistema. Os certificados são novos a cada execução: caso reinicie o servidor, recopie os dois PEM. Mantenha data e hora corretas no Switch. Execute o NRO pelo hbmenu, aguarde os resultados e envie foto ou result.txt.

Host Linux: 11/11 PASS em loopback, com a ponte real compilada. A compilação NRO e a execução física são etapas separadas. Não é uma integração do SDK com o jogo.

## v0.2 — TLS isolation
Physical v0.1: 10/11, valid HTTPS succeeded after correcting console time, but wrong CA was not rejected. Termux independently rejected wrong CA with error 60. Root cause not yet established. The diagnostic branch now loads explicit CA bytes using CAINFO_BLOB, disables CA cache (where supported), TLS session cache and connection reuse, checks distinct CA files and tests wrong CA both before and after successful HTTPS. Host 13/13. This is a diagnostic-only candidate, not merged into main.
