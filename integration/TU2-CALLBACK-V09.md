# v0.9 — TU2 evidence audit and one-shot closing transaction

## TU2 evidence first (read-only audit)

Audited the four user-supplied XEX2 containers, without decryption, patch
application, extraction of code, or game modification. SHA-256 and header
metadata only. The base main executable matches the public port developer's
documented **disc** hash, not a verified fully patched TU2 executable.

| File | Bytes | Encryption field | Compression field | xam import records |
| --- | ---: | ---: | ---: | ---: |
| default.xex | 31838208 | 1 | 1 | 326 |
| default.xexp | 2983936 | 1 | 3 | no import table |
| CardsDLLzf.xex.dll | 3317760 | 1 | 1 | 8 |
| CardsDLLzf.xex.dllp | 321536 | 1 | 3 | no import table |

SHA-256 of disc default.xex:
be7a0abfd8d35e15b77dcd02deead437fe16631f17e75675464bb8901d18d72a
The public port notes explicitly identify this hash as the disc executable.
The two patches contain differential patch metadata only at the header level,
not a standalone import/caller map. The base executable and DLL header report
title ID 0x454109EE, version 0xA (the developer describes 0.0.0.10 before
TU2). Their XAM import record counts are NOT counts of distinct XHTTP exports.
The public port documentation says the main TU2 patch advances version
0.0.0.10 to 0.0.2.10 and that its full codegen covers four modules. Its public
manifest points to assets_tu2/default.xex, and the generated source and build
maps app/generated/sources.cmake and app/generated/rexglue.cmake are absent
at inspected commit 8695245484c6520319bf0694491c223954b60bee.

References: [port notes](https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/docs/fifa16-notes.md),
[manifest](https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/app/renut_manifest.toml),
[public hardware ABI evidence](XHTTP-NOTIFICATIONS-V07.md).

**Decision: TU2-specific callback contract is NOT verified.** Neither the
specific registered callback address nor its use of context, payload, stack,
execution order or reentry is established from these artifacts. No claim of
TU2 callback execution, no automatic XHTTP export dispatch on the title.

## Integration implemented independently of title code

The public XeniOS source model invalidates a closing handle before delivering
the closing callback, retaining the physical payload until callback return.
This ordering is a source-model observation, not a measured TU2 fact.
Reference: [XeniOS XHTTP source](https://github.com/xenios-jp/XeniOS/blob/HEAD/src/xenia/kernel/xam/xam_xhttp.cc),
blob 2629b00d3e48b3ecf73c03150a4ca623e36f9791 (the original v0.7 reference).

New host-only close_verified_xhttp_pre_send(caller, handle, contract):
- Derives the exact callback and mask from the live arena-backed registration
  rather than an independently supplied notification address or status.
- Accepts only pre-send zero-context closing, with five words and verified
  external contract; checks actual owner, mapped BE payload, function table
  and stack reserve. The guest-memory lease ends before guest execution.
- Rechecks registration and caller at commit, independently closes the
  target exactly once, preserving other handles and pinned payload.
- Executes through FunctionDispatcher::ExecuteTrap, after the commit.
  No false callback return is used as HTTP/authentication success.
- Separates closed state from callback result; if the trap throws after
  commit the handle is not resurrected or retried. Nested dispatch is blocked.
- Ordinary CloseHandle still does not automatically deliver notifications.
  The old pre-close helper is replaced with this transaction API; the
  generic verified callback gate remains available. No caller on the
  original game side exists yet. No network completion dispatch is added.

The arena model still comes from independent source. Maintainer must verify
title identity, exact callback address/arity, payload, owner and stack
requirements, and the closure ordering before using this host-only path in
the port. No default verified contract is included. An explicit external
contract is necessary but cannot by itself prove those facts. This does not
change XAUTH, certificates, licensing, credentials or endpoints.

## Validation

Six new host assertion groups drive actual Bridge registration, close commit
and simulated callback backend (not original game code). Includes rejected
contracts, invalid thread/function/stack, payload and caller rejection,
one-shot close-before-callback with live payload and sibling/child behavior,
reentry, exception and normal export isolation. Reproducible in build-host.sh.
Expected total 73 host groups (54 previous transport/bridge + 6 close
transaction + 4 memory + 4 callback gate + 5 notification/arena). ARM64
partial link against the exact public SDK remains independent of full port
link/runtime execution. No new launcher, no proprietary bytes distributed.

## Specific missing input

For actual TU2 validation, acquire authorized derived metadata from the same
four-module generated build: XHTTP call sites (especially CE/CC/D8),
registration callback targets, compiler ABI for the five arguments,
context/mask semantics and close order. Alternatively a user-owned existing
Switch NRO can be inspected for symbol/import metadata (if present; a stripped
binary will not by itself prove the callback contract). Do not request keys,
account credentials, original EA responses or a fabricated sign-in.
