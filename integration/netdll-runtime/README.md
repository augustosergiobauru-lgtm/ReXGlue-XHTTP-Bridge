# Independent NetDll guest ABI runtime test (Linux)
The validated Switch probe directly invoked XSocket. This follow-up intentionally
uses real SDK exported wrappers with PPC registers and allocated SDK memory, a
real XHostThread and real guest object table. The peer is loopback only, an
original fixed eight-byte message exchange. No title data, title loading,
game protocol, service endpoint rewriting, certificates, account or licensing.
The network disabled default is tested first; networking is allowed only in this
isolated test process for an ephemeral loopback peer and restored afterward.
XNetStartup and WSAStartup are startup bookkeeping tests, not authentication.

A passing host test is not proof of Switch guest ABI execution or FIFA use.
No physical Switch test is requested until host runtime passes. The fixture
is an experimental build until CI confirms execution; runtime setup and
thread lifecycle may expose additional SDK dependencies.

The CI job has an outer 45-second timeout for the test and only checks the pinned public SDK source. The real runtime is never loaded with a title image.

## Verified TLS transport follow-up
The netdll-tls executable sends and receives encrypted TLS records via the
actual SDK guest socket exports, not native SSL_set_fd. OpenSSL memory BIOs
connect the independent TLS engine to NetDll send/recv/select. The local
test server uses disposable certificates and a generic HTTPS /health response.
The three cases are valid trusted certificate and localhost identity, wrong
hostname, and unrelated trust anchor. Verification is always required,
no certificate overrides. This is not EA ProtoSSL, DirtySDK or Blaze;
no game protocol, credentials, destinations or game code are used.
