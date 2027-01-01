# Public SDK socket layer — independent verification (2027-01-01)

Maintainer correction: https://github.com/Spawnn-7/FIFA-16-nx/issues/2#issuecomment-8293953907 — FIFA 16 TU2 does not reference XHttp in the two inspected binaries. Therefore the independent XHTTP bridge is **not established as a title integration route**. Its TLS and generic server laboratory results remain independent only.

Public SDK source at pin 8695245484c6520319bf0694491c223954b60bee: the WinSock-facing socket APIs in xam_net.cpp call XSocket; xsocket.cpp already contains host sockets and address/error translation. The default SDK has a network-disabled configuration and an offline model. Some APIs, including guest getsockopt, remain stubs. We are not switching these title/runtime controls, implementing XNet platform authentication, altering TLS, redirecting destinations, or recreating any original game or game services. The verified SDK helpers can be tested without any title.

## Actual local result
Fetched four exact public blobs and independently checked their Git IDs:
- sdk/include/rex/net/guest_sockaddr.h 8138983ba24dde83cdf26358bee66998dccf2445
- sdk/include/rex/net/socket.h f073d9e31e54085179218c0f94fddbf44dfdb57c
- sdk/include/rex/platform.h 0f0aa6dba0548e45c8e703a4d39b6539a048fc2e
- sdk/src/core/socket_posix.cpp 96baa96184a5e66fa1e15c64dab236b65c744cee

Compiled these actual SDK source/headers unchanged with GCC 14.2 and OpenSSL 3.5.10 in Linux. Ran an original loopback-only lab: 10/10 PASS, IPv4/BSD layout conversion, nonblocking TCP and select, would-block error, bidirectional transfers and partial read/FIONREAD, EOF, refused connection, invalid descriptor, valid TLS over translated socket, untrusted CA and hostname failure. No original game functions or middleware invoked. OpenSSL in the lab is not the game's ProtoSSL; it independently checks that the generic transport can carry verified TLS.

Run in a public SDK checkout with the four pinned files:
`bash integration/socket-lab/build.sh /path/to/public/sdk`

CI also checks the genuine public socket helper translation unit with devkitA64; CI outcome and execution on Switch must be distinguished. The SDK previously built its ARM64 runtime, but the new lab does not run title code or declare a working FUT client.
