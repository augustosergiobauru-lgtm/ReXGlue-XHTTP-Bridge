# Authorized session interoperability lab

This is an original lab API and synthetic guest-memory client. It does not implement EA, Xbox, Nintendo, FIFA or FUT authentication, protocol, or gameplay. It does not use any proprietary code or assets. It does not change an existing NRO or grant access to any external service.

## Run
```bash
bash lab/build-and-run.sh
```
Requires g++ C++17 (or CXX), pkg-config/libcurl, Python 3 and OpenSSL. Binds the ephemeral server only to 127.0.0.1 and uses a fresh TLS certificate and random service-issued bearer tokens in a private temporary directory. Tokens belong only to this lab, expire with the process, are never supplied in CLI arguments or committed, and are not credentials for an external platform. The server stores only token digests, checks identity/scope, and keeps bounded in-memory sessions with a short TTL. No production deployment or production authentication claims.

## Evidence
Local real HTTPS test (GCC 14.2, libcurl 8.14.1, OpenSSL 3.5.10): 13/13 PASS after final build.
- Missing and invalid credentials: 401 (2 tests).
- Read-only create scope: 403.
- Authorized identity can create (201) and read (200).
- Other identity cannot read owner's session (404).
- Read-only cannot delete (403); owner can revoke (204); revoked session unavailable (404).
- Redirect 302 unchanged; unapproved origin rejected before I/O.
- Expired session unavailable (404).
- Untrusted TLS connection fails with no HTTP status.
The C++ client invokes Bridge with explicit synthetic guest registers/memory and uses the existing HTTPS runtime. It asserts HTTP response status preserved and host completion has zero callback address. This test passed on the host; the prior physical Switch tests were separate and did not perform these authorized-session tests.

## Next gate
Actual title integration remains blocked by the missing authorized complete source tree and unverified title-side callback contract (see integration/AUTHORIZED-INTEGRATION-READINESS.md). The generic service can be reviewed and extended independently. No production title authentication, licensing, server integration or FUT functionality is claimed.
