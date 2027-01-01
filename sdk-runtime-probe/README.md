# ReXGlue physical runtime probe
Independent diagnostic, no title input. Builds against the exact public SDK
and experimental bridge; doesn't call a mock Bridge or create guest images.
It starts Runtime::Setup in tool mode (no graphics, input or audio backend)
and an actual XHostThread with a real guest PPCContext and SDK guest memory.
The original synthetic calls are delivered to the native SDK XHTTP exports.
Only a private IPv4 lab fixture is allowed, no external EA/Nintendo service.
The test checks 19 observations including thread creation/join and real
transport, CA/hostname rejection, 401/403, redirect and wrong pointer/base.
No title module or actual PowerPC code is loaded. No automatic callbacks,
title authentication, or full port compatibility is established.
The SDK explicitly sets AppletType_Application. Use full-memory hbmenu
(not Album/Applet Mode); startup can fail before main in Applet Mode.
The SDK links whole-archive to preserve the real guest-memory exception
handler and static registrations.
Use only this separate homebrew; do not overwrite any installed game.
Start HTTPS lab server using the existing Termux Python script:
  python https_server.py --ip 192.168.1.5 --output ~/storage/downloads/rex-runtime-probe
Copy the generated ca.pem, other-ca.pem and host.txt alongside the NRO in
sdmc:/switch/rex-runtime-probe. Leave server active during the test.
Certificates expire after two days. Verify console clock if TLS fails.
Expected screen: 19 PASS, 0 FAIL. result.txt records observed stages.
