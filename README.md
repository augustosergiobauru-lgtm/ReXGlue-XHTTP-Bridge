# ReXGlue XHTTP experimental bridge v0.12
31/12/2026 — Generic C++17 interoperability code; no proprietary assets or code.

## Current version (v0.12)

[New ReadData callsite evidence, callback timing limitations and full-port build gate](integration/XHTTP-V012.md). The nullable count argument now has an opt-in host buffered implementation retaining the real byte result and copy-time buffer metadata. No async guest callback activation, no integrated NRO: all four generated application trees are absent from the published source.

## Prior version (v0.11)

[Streaming and raw option subset, real HTTPS observations](integration/XHTTP-V011.md). The two remaining directly referenced export names are now covered by restricted experimental bindings: 16/24 total, 14/14 statically referenced names. This is name coverage, not proof of the full ABI or FUT operation. New flags default to off. The original guest callback is not invoked automatically; no full port executable has been built.

## Prior version (v0.10)

[Static evidence from the owner-provided NRO and observed wrapper corrections](integration/NRO-EVIDENCE-V010.md). 14 mapped XHTTP thunks; 12 overlap existing bindings. The registration/flag compatibility profile is opt-in only; no automatic notification dispatch.

Prior v0.9:

See [TU2 evidence and one-shot callback closing transaction](integration/TU2-CALLBACK-V09.md). The new host-only transaction invalidates a registered handle before dispatch and is not activated on the game. The following v0.8 notes describe the existing binding scope.

See [independent handle lifecycle and registration](integration/HANDLES-V08.md)
and [measured callback ABI evidence](integration/XHTTP-NOTIFICATIONS-V07.md).
The v0.8 optional direct SDK path had 14 experimental bindings of 24 exports.
The new status-registration profile is disabled by default. No actual FIFA
callback is automatically invoked, and no complete port NRO is available.
The older baseline notes below describe v0.2 for historical reference.

## What was actually built

A separate static C++ library implementing a **restricted experimental** PPC-to-host XHTTP dispatcher, linked to the existing HTTPS runtime. The new named-register adapter accepts a PPCContext-shaped object (r3..r10) and changes only r3; the guest-memory interface is explicit and bounded. It does not modify any SDK file or register actual XAM exports. It is not a Switch launcher, nor a FUT server.

Historical v0.2 baseline: the 12 initial ordinal paths with experimental support:

| Ordinal | Operation | Limits |
|---|---|---|
| C9 | Startup | reserved zero, one initialization |
| CA | Shutdown | close all local handles |
| CB | Open | direct, single session; preserve supplied agent |
| CC | CloseHandle | recursively invalidates children |
| CD | Connect | exact allowlisted HTTPS origin, no substitution |
| CE | SetStatusCallback | disabled by default; synthetic completion-only profile, request only, no guest invocation |
| CF | OpenRequest | explicit experimental secure flag; method and path copied |
| D1 | SendRequest | full buffered body, copied before async send, no streaming |
| D2 | ReceiveResponse | terminal successful transport only; still retains HTTP 401/403 |
| D3 | QueryHeaders | only numeric status code; no header/auth scheme query implemented |
| D4 | ReadData | completed responses only; writes byte count in big endian |
| D8 | DoWork | owner thread, bounded wait, harvest terminal notifications |

12 of 24 exports remain unsupported: D0, D5, D6, D7, D9, DA, DB, DC, DD, DE, DF, E0. Two of those (D7 and DC) have candidate public signatures but do not have implementations in this bridge. Nothing is marked as ABI validated against TU2.

## Memory and callbacks

Guest addresses are 32-bit and NEVER cast directly to native pointers. The bridge checks overflow, nulls, access ranges and output aliasing. It copies request data before network submission, uses non-reused 32-bit handle IDs and writes scalar output big-endian. The real SDK embedding must implement GuestMemory with a stable/pinned mapping across each call. A check alone is not pinning. In the tests, it is a bounded in-memory array.

Callback address registration is disabled unless the embedding installs a specifically verified completion mask and executable address validator. The tests use a deliberately synthetic mask and fake executable ranges. The bridge returns completion information (request, session, context, address and unchanged transport/HTTP status) in a mailbox; it does NOT call guest functions or assert that the original callback flags, calling convention, ordering, scheduling or return values are correct. The test verifies queue delivery, unregister/replace semantics within the lab profile, and removal of stale notifications. An actual scheduler wrapper requires verified guest callback contracts.

The real SDK has public integration points matching this design:
- sdk/include/rex/hook.h: REX_EXPORT and REX_HOOK_RAW / HostToGuestFunction.
- sdk/include/rex/ppc/context.h: PPCContext members r3 through r10, u64.
- sdk/include/rex/system/xmemory.h: Memory::LookupHeap, BaseHeap::QueryRegionInfo and QueryProtect, Memory::TranslateVirtual. These identify the route to integration, not proof that memory stays mapped or safe for concurrent access; write-watch/store-card invalidation must be respected. Raw base + offset is deliberately not used.
- sdk/src/kernel/xam/xam_net.cpp: 24 XHTTP stub registrations.

The host-facing Error enum is NOT Xbox LastError; a verified per-thread mapping is still needed. Synthetic profile constants (direct_access, secure_request_flag, numeric_status_query, completion_mask) require confirmation against the actual client. The bridge is disabled by default; the embedding must supply a permitted exact HTTPS origin and trust policy, rather than changing game destinations. No code touches Xbox Live sign-in, tokens, XAUTH, DRM/licensing, or EA services. No credentials are fabricated. The HTTP backend retains actual error statuses and TLS certificate and hostname checks. Arbitrary certificates, plaintext, redirects, implicit proxies and unverified options are not accepted.

## Reproduce host

    bash build-host.sh

Requires g++ C++17, pkg-config, libcurl with TLS, Python 3 and OpenSSL. Tests create a temporary localhost HTTPS service with an ephemeral fixture CA, no EA/Microsoft endpoints. Test results in tests/RESULTS.txt and tests/SANITIZERS.txt. No credentials or generated certificates are distributed. ASan+UBSan tested; leak checking disabled (not validated).

## Nintendo Switch build

    bash build-switch.sh

Requires full devkitPro, devkitA64, libnx and switch-curl (libcurl >=7.69). In a devkitPro environment install needed packages using dkp-pacman. Target output is a STATIC archive build-switch/librex_xhttp_bridge.a, not an NRO; the full port must link this archive and curl/TLS dependencies, initialize its approved network backend and trust store, and adopt the real memory/callback interfaces. The local cross-build preflight exited 2 because devkitA64 is absent (see tests/SWITCH-BUILD.txt). A separate public repository then ran the supplied GitHub Actions workflow successfully with devkitA64: both objects are ELF64 AArch64, packaged as librex_xhttp_bridge.a. The downloaded artifact digest and local readelf verification are documented in tests/REMOTE-SWITCH-BUILD.txt. This is a compiled Switch-target static archive, not a linked runtime/NRO; it still cannot be installed on a Switch. Host archive is not compatible with Switch and is intentionally not included.

## Next implementation in an authorized SDK fork

1. Bind the provided PPCContext adapter to original ReXGlue exports only after validating actual argument flags, return/error semantics and guest memory mapping/pinning.
2. Add a proper SDK scheduler callback dispatcher and header/option handling; verify permissions and unchanged auth/licensing.
3. Use the verified devkitA64 static archive, link a runtime that the port can use, then test with an authorized service on real Switch. Do not claim FUT works on the basis of HTTPS transport alone.

Public sources (checked against the live SDK):
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/src/kernel/xam/xam_net.cpp#L1378-L1401
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/hook.h
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/ppc/context.h
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/system/xmemory.h
- https://docs.rs/xbox360-sys/0.2.0/src/xbox360_sys/xam.rs.html#1357-1503

The code is published only in the new independent repository https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge. No original game files or pre-existing remote repositories were modified.
