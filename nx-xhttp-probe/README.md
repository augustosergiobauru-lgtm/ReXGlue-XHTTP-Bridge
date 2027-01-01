# NX XHTTP Probe 0.1
Independent diagnostic using the actual ReXGlue-XHTTP-Bridge v0.12 source pinned at d699124044d438c0ab80f98b61bc41bb34fce30b. No game code, authentication, account, EA endpoints or changes to the installed title. Bounded synthetic guest memory, no guest callbacks. HTTPS is checked against a short-lived, locally generated test CA only; untrusted root and wrong hostname must fail.

## Teste
No Redmi/Termux, mantenha a mesma rede privada do Switch. Instale openssl-tool caso o comando openssl não exista. Execute:
python https_server.py --ip 192.168.1.5 --output ~/storage/downloads/xhttp-probe

Isso gera host.txt, ca.pem e other-ca.pem. Copie os três arquivos públicos para switch/xhttp-probe/ no SD, junto do NRO. Não copie chaves privadas nem instale a CA no sistema. Os certificados são novos a cada execução: caso reinicie o servidor, recopie os dois PEM. Mantenha data e hora corretas no Switch. Execute o NRO pelo hbmenu, aguarde os resultados e envie foto ou result.txt.

Host Linux: 11/11 PASS em loopback, com a ponte real compilada. A compilação NRO e a execução física são etapas separadas. Não é uma integração do SDK com o jogo.

## v0.2 — TLS isolation
Physical v0.1: 10/11, valid HTTPS succeeded after correcting console time, but wrong CA was not rejected. Termux independently rejected wrong CA with error 60. Root cause not yet established. The diagnostic branch now loads explicit CA bytes using CAINFO_BLOB, disables CA cache (where supported), TLS session cache and connection reuse, checks distinct CA files and tests wrong CA both before and after successful HTTPS. Host 13/13. This is a diagnostic-only candidate, not merged into main.

## v0.3 — libnx 7.69.1 fallback
Physical v0.2 reported libcurl 7.69.1/libnx, distinct CA files, and 5/13 pass. Explicit CA blob is unavailable before libcurl 7.77; failure occurred during SendRequest initialization rather than a verified peer failure. The official devkitPro switch-curl patch loads CAINFO by filename and selects native SslSessionCacheMode_None when the SSL session ID cache is disabled. Retain regular mandatory peer and hostname verification; use CAINFO on older curl with SSL session caching, fresh connection and connection reuse disabled. Physical result pending. Do not deploy this lab branch into a title until wrong-CA tests pass.
