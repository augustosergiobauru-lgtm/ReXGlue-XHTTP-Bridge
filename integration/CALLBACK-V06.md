# Callback dispatcher preparation v0.6 (no TU2 activation)
## Fresh public ABI evidence
- Xenon Forge current source, blob 3b8688d9db9a0236ed57e97f465ad2c172a231ee:
  https://github.com/landaire/xenon-forge/blob/main/src/crates/xbox360-sys/src/xam.rs
  declares the five registration inputs of XHttpSetStatusCallback but not
  the callback prototype or notification payload. XHttpSetOption likewise
  declares its five inputs, without a verified Xbox 360 option-ID table.
  The current source declares XHttpShutdown as void, unlike Xenia Edge's
  32-bit success stub. Record that conflict rather than claiming a verified
  return convention. Current behavior is left unchanged, experimental only.
- Xenon Forge, xam/net.rs, blob 3c1f86c2a94e2fa8fa1c8c04e0128ffb007a1327:
  https://github.com/landaire/xenon-forge/blob/main/src/crates/xbox360-sys/src/xam/net.rs
  names title caller 1 and system-app caller 2. This supports the existing
  restricted title caller profile, not verification of FIFA's call sites.
- ReXGlue SDK pinned to 8695245484c6520319bf0694491c223954b60bee:
  sdk/src/system/function_dispatcher.cpp shows ExecuteTrap saving/restoring
  PPCContext and guest FPSCR. Execute packs up to eight scalar arguments in
  registers; its stack-argument branch explicitly has ABI limitations.
  XThread::DeliverAPCs uses this trap dispatch path after checking a guest
  function address. Neither provides the original XHTTP callback signature.

## Direct SDK bridge
dispatch_verified_callback() is a host-only function in the existing SDK
binding translation unit, not a new XHTTP export or separate launcher.
It invokes the real SDK FunctionDispatcher::ExecuteTrap only if the embedding
maintainer provides an independently verified contract with exact guest
function, scalar arity (<=8), and sufficient writable guest stack reserve.

Checks: bound guest thread, identical kernel memory, address alignment,
registered function table, guest stack bounds and committed writable pages,
no active raw export and no recursive dispatch. The temporary memory lease
is released before execution; the embedding must maintain title/module/stack
lifetime and must verify the actual callback can use the declared stack
reserve. Registered lookup alone is not a proof of executable provenance.
C++ exceptions restore the saved PPCContext and FPSCR; fatal guest exits are
not recoverable here. This API does not interpret the raw callback return as
HTTP success or authenticate anyone. No callback argument or address is
taken from network data.

The existing 12 experimental XHTTP bindings remain the same.
SetStatusCallback remains an original SDK stub and no code automatically
calls dispatch_verified_callback. No verified TU2 callback contract exists.
No credentials, license or certificate checks are changed.

Validation: four host gate test groups passed with a mock backend; real SDK
translation-unit ARM64 compilation and partial link are checked by CI.
No original callback, game connection or final NRO has been validated.

## Verified CI results
- [ARM64 SDK partial link](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52985904238): successful against pinned actual SDK headers and networking translation unit, 24 distinct exports, 12 experimental raw bindings and 12 original stubs. The callback helper compiles in the binding unit; the actual SDK dispatcher is not executed or fully linked in this test.
- [CMake and host callback gate tests](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52985904240): successful, four host callback gate groups, three CMake cases. No TU2 callback ABI was inferred.
