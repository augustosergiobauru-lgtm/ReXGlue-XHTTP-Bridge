# Public SDK NetDll contract inventory — 2027-01-01

## Physical validation checkpoint

User-provided Nintendo Switch and Android Termux screenshots show successful
execution of the separate v1 socket probe and matching application response:
8/8 probe stages PASS, RESULT PASS, server PASS with nonce. The probe uses
actual XSocket in the linked pinned runtime archive and a private TCP lab.
This is user-reported hardware evidence; timestamps, private LAN addresses,
nonce and screenshots are not published here. Individual nonce cross-check
against the Switch result.txt remains optional evidence to obtain.
The test did not exercise guest NetDll exports, title code, original middleware,
account services, licensing, or TLS on hardware.

## Public SDK audit

At 8695245484c6520319bf0694491c223954b60bee, audit.py checks
three exact public Git blobs. Results concern 25 selected generic network
exports: 19 registrations with entry functions, 6 stubs. A registration is
not equivalent to a functional implementation or title usage.

Concrete gaps/constraints from xam_net.cpp:
- XNetDnsLookup produces a nonzero failure status, no DNS resolution. A caller
  using it would not get an address from this implementation.
- getsockopt, getpeername, WSARecv and WSASend are stubs, as are XNetConnect
  and XNetGetConnectStatus. Whether a particular client needs these is unknown.
- WSARecvFrom overlapped path is limited to offline sockets; host async
  semantics are not proven.
- XNetStartup records startup data but initialization is commented out.
  WSAStartup is a limited POSIX implementation. Neither proves platform
  authentication or service connectivity.
- Guest socket permission is disabled by default. Do not change it in a title
  to infer authorization, and do not enable offline simulations as proof of
  real networking.
- Native getsockopt(SO_ERROR) and native select in the socket probe are not
  guest export validation.
- No original title code was inspected; the public maintainer described only
  a subset of network imports. No title protocol or service was reconstructed.

## Helper tests (host)

13/13 independent cases against unchanged public select_set.h and
wsa_wait_rule.h: set bound of 64, invalid and sentinel handles, empty select,
wait mode, finite/infinite wait slices, index, APC and error mapping. These are
pure helper tests; actual guest memory and object-table calls remain untested.
Local GCC with ASan/UBSan passed (LeakSanitizer disabled because this execution
environment traces processes). CI can run its default settings.

## Next integration acceptance gate

Before writing title-facing changes, obtain a maintainer-confirmed list of
actual required NetDll/XNet imports and supported, authorized service
extension interface. Specifically distinguish whether the client uses XNet
DNS versus another resolver, synchronous versus overlapped I/O, and which
socket options it requires. Obtain a documented test contract without
proprietary artifacts or credentials. Test generic SDK functionality separately
and use only legitimate service endpoints, certificate validation and platform
authentication. No DNS override, service impersonation, game recreation or
auth/license modification is part of this branch.
