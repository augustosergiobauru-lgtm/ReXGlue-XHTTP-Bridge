# v0.12 — source/build gate and read-completion evidence

## New static finding

Read-only inspection of the same owner-supplied NRO (SHA-256
7f2d72362f52589032ffdacdfca1495bd5f49178a7d63e786c8088f86b6c6881)
identified ReadData's sole direct call at 0x0335da9c to mapped thunk
0x039df4b0; guest thunk 0x8376fc80. Register stores immediately before
the call put the request in r3, buffer in r4, length in r5, and zero in r6.
The wrapper shifts those words and inserts caller 1. The resulting adapter
contract is caller, request, buffer, length, nullable count pointer.
The receiving path is thus not compatible with v0.11's mandatory count pointer.
DoWork has two direct calls at 0x0335d674 and 0x0335d894; the first explicitly
passes 1 as the guest wait value. ReceiveResponse has a direct call at
0x0335d6cc with a zero reserved parameter, following a DoWork and conditional
state checks. These are static facts, not evidence of runtime notification times.

## Reference model vs actual title

Independent XeniOS source, blob 2629b00d3e48b3ecf73c03150a4ca623e36f9791:
[src/xenia/kernel/xam/xam_xhttp.cc](https://github.com/xenios-jp/XeniOS/blob/xenios/src/xenia/kernel/xam/xam_xhttp.cc).
Its dispatcher collects worker results per session and delivers them during
DoWork on the current guest thread, checking handle and send serial before
dispatch. Callback arguments are handle, context, status, info, info length.
The model's order is:
- successful host Send (initial body, not all future writes), then send-complete;
- one pending host Write after send-complete, then write-complete with BE count;
- explicit ReceiveResponse followed by response-header availability;
- explicit ReadData followed by writing guest bytes at delivery; length in
  the last callback argument, zero pointer/length for EOF;
- failed operations yield an operation-specific error; BE API and error words.

This agrees with the status branches already documented in V010 but is
NOT hardware verification. XeniOS's hardware test corpus (blob
c3a95e1065bd5a482720b7b57b3aec7536814f37) intentionally never sends a
network request. No observed send/receive/write/read/error timing from real
Xbox hardware or the original title was found there. The supplied NRO
contains stub exports, so static analysis cannot establish timing of their
missing behavior. Do not equate transport completion with send-complete:
doing so can deadlock a caller waiting before issuing WriteData.

## New restricted implementation

A separate opt-in nullable_read_count accepts a null count pointer only
with enabled observation collection, active read-complete registration,
live session and queue space. Reads still require an actual completed
HTTPS response and valid guest buffer. The host record includes the
actual number of bytes and the copy-time guest address (zero at EOF).
The address is metadata only, not permission to use it later. The
existing synchronous buffered read remains **different** from the
original asynchronous contract. No guest callback is invoked, no
native error numbers are fabricated, and no TLS or authentication policy
changes. This fixes the observed nullable argument in the host bridge,
not the outstanding native scheduling/payload validation.

## Complete build gate

Official [Spawnn-7/FIFA-16-nx](https://github.com/Spawnn-7/FIFA-16-nx)
main revision 8695245484c6520319bf0694491c223954b60bee:
- app/CMakeLists.txt line 530 includes generated/rexglue.cmake; line 728
  sets up renut; line 823 includes the static DLL module link.
- app/renut_manifest.toml and app/config/dll_{cards,powdll,footballcompeng}.toml
  identify four locally generated trees. GitHub Contents returned 404 for
  app/generated, generated_cards, generated_powdll, generated_footballcompeng
  and generated/rexglue.cmake and generated/sources.cmake.
- The public README and ignore rules explicitly exclude game-derived files.
  docs/fifa16-notes.md documents a completed build by the maintainer, not
  a complete build tree available to this project. The published release
  is a compiled package, not generated translation units.
- verify-port-input.py checks a privately prepared, authorized build tree
  read-only and rejects missing generated CMake/source prerequisites. It
  is not a generator or proof of a working build. Running it against a
  temporary metadata/source-file snapshot retrieved from the pinned public
  revision exited 2 and identified exactly both missing main CMake files
  and all four missing generated C++ directories. This was a prerequisite
  presence test, not a full SDK checkout or compile.

The next external dependency is maintainer-supported integration into an
authorized complete local build and a verified callback delivery contract.
Do not distribute generated game code, keys, credentials or assets.
Physical Switch testing requires a genuine integrated NRO and a console
operator; neither is available to the current executor.
