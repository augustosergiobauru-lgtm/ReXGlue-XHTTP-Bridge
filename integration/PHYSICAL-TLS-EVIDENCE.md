# Physical TLS evidence and SDK promotion — 2026-12-31

Independent Switch homebrew tests, not a title run. The phone server is a local synthetic fixture. No EA/Nintendo authentication or service was replaced or contacted by these tests.

- NX Network Probe: 6/6 reported on a physical Switch (socket initialization, IPv4 configuration, TCP echo, UDP echo, local HTTP, DNS).
- XHTTP probe v0.1: 10/11 after clock adjustment; untrusted CA accepted.
- v0.2: 5/13, old native libcurl 7.69.1 did not support the blob option.
- v0.3: photograph of physical Switch screen reports 13/13 PASS. Distinct CA files, disabled-by-default bridge, HTTPS GET/body and streamed POST, unchanged 401/403, redirect not followed, untrusted CA rejected before and after valid HTTPS (code 60, HTTP 0), wrong hostname rejected, different origin rejected, invalid synthetic guest pointer rejected, IPv4 configuration.
- Probe source commit: ae4b410c551376c6a9e2c9626617326a5af32d29, build run 53063516134.
- Tested NRO SHA-256: ca4dd3097227962a6270e048da4dcf12b6373d945921e7cea0c7bc9f99b62800.
- Promote the exact transport implementation into src/runtime_http.cpp. Explicit CA files are bounded, checked for readability and use an isolated TLS connection; verification remains mandatory. Legacy native CA-file loading still depends on the CA path remaining stable while the transfer is active. No claim of general backend isolation outside the tested configurations.
- New host regression checks bad CA before and after valid HTTPS, recovery and missing CA. The legacy host mode forces only the CA-file API; it does not emulate native Switch TLS.
- Re-run the pinned real public SDK archive and strict link-only ELF build. This branch does not build a game, patch the installed NRO or enable the bridge automatically.
- Pending: real SDK binding on hardware with independent synthetic guest calls, verified guest ABI / memory lifetime / callback scheduling, lawful title integration and title build inputs. The photo establishes only the independent probe's results.
