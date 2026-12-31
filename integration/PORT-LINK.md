# Direct port build integration (v0.4)
 
The public port uses `add_executable(renut ...)` and
`rexglue_setup_target(renut GPU_PLUGINS xenos)` in app/CMakeLists.txt
(lines 694–728 of the inspected revision). The SDK creates the static
`rexruntime` target on Switch (sdk/src/system/CMakeLists.txt) and adds
XAM networking in sdk/src/kernel/CMakeLists.txt. These are the actual
port/SDK targets, not a separate executable.

In a **disposable, developer-authorized** source build, after preparing the
pinned SDK copy with prepare-sdk.py, a maintainer can include port-link.cmake
after rexglue_setup_target and call rex_xhttp_link_port(renut <curl-target>).
The curl target must be a Switch-target imported or built library with its
static dependency chain and certificate support configured by the maintainer.
Configure with -DREX_XHTTP_PORT_LINK=ON to include the experimental code; OFF
is the default. Linking does not call attach(), change authentication or
activate a community URL. The maintainer must explicitly attach a verified
profile on the appropriate guest thread and detach before teardown.

The integrated module adds all three bridge sources to rexruntime, together
with the SDK stub guard, excludes the SDK PCH for those files, and links curl
through the runtime. It does not modify the original repository or NRO.

## What is missing
 
The checked public commit 8695245484c6520319bf0694491c223954b60bee does not
contain app/generated/rexglue.cmake or app/generated/sources.cmake (both API
requests returned 404). The public README explains that game-derived files
are generated locally by the owner of the game. This module can only link
into a complete, authorized build tree. The uploaded XEX/TU2 patch files do
not by themselves provide verified generated caller contracts.

## Original callbacks
 
The public SDK has FunctionDispatcher::GetFunction and ExecuteTrap; the
latter is specifically for reentrant guest execution and context restoration.
XThread::DeliverAPCs already uses the combination on the owning guest thread
in sdk/src/system/xthread.cpp, checking the guest address before calling
ExecuteTrap. This establishes a legitimate runtime dispatch path, not
verification of the XHTTP callback contract. The public xbox360-sys 0.2.0
binding gives a candidate registration signature for ordinal 0xCE only.
Notification flags, callback arguments, payload storage/lifetime, dispatch
thread, cancellation and reentry remain unverified for TU2. SetStatusCallback
therefore remains an original stub. No guest callback is executed by this
module and no WinHTTP callback constants are assumed equivalent to XHTTP.

To finish through the authorized port maintainers, request only derived ABI
metadata: TU2 guest XHTTP caller argument/return traces from static analysis,
registration/callback signatures and status semantics, the generated
import mapping, and complete-build link target/dependency metadata. No game
data, credentials, keys or proprietary source needs public distribution.

Validation: the separate v0.3 ARM64 relocatable link passed against the
actual SDK networking translation unit with all 24 export names, 11 bridge
implementations and 13 original stubs. Full port link, activation and TU2
callback execution have not been demonstrated. The v0.4 CMake integration
requires independent build validation.

CI result: [run 52928802255](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52928802255) completed successfully. The configure-only test used the pinned SDK files in a sparse disposable checkout and verified OFF, ON, and duplicate rejection. It does not compile or link the complete port.
