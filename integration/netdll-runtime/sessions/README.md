# Loopback session integration

Run from integration/netdll-runtime on Linux with Python 3, OpenSSL 3 and C++20.

    g++ -std=c++20 -Wall -Wextra -Werror sessions/native.cpp -lssl -lcrypto -o /tmp/session-client
    python3 sessions/run.py /tmp/session-client

For the guest path, build the existing netdll-tls CMake target with the pinned public SDK and run from the repository root.

    python3 integration/netdll-runtime/sessions/run.py runtime-build/netdll-tls

The runner creates an ephemeral local HTTPS server, a private temporary SQLite database and a short-lived lab principal. Only the session id, subject and expiration enter SQLite. The token is local to the process lifetime and goes to the client via stdin. The same TLS and HTTP code is used for both transports. The checked flow is create, read, delete, confirm absence, and verify database cleanup. The parser accepts the fixed format of this Python server only.

Native Linux execution passed locally. ReXGlue execution of this new flow remains unverified. This service is specific to the lab. It implements no EA authentication, Blaze protocol, FIFA functionality or public listener.
