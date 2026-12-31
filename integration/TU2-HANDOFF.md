# FIFA16 NX TU2: maintainer handoff
## Official build evidence
- Source port: https://github.com/Spawnn-7/FIFA-16-nx
- Manifest: https://github.com/Spawnn-7/FIFA-16-nx/blob/main/app/renut_manifest.toml
- Build notes: https://github.com/Spawnn-7/FIFA-16-nx/blob/main/docs/fifa16-notes.md
- Module linking: https://github.com/Spawnn-7/FIFA-16-nx/blob/main/app/cmake/fifa16_switch_modules.cmake
- The port uses ReXGlue 0.10.0, entrypoint plus three DLL modules (CardsDLLzf, powdllzf, FootballCompEngzf).
- Official app README explicitly excludes generated game code from Git. The public manifest is not a replacement for the generated imports, module registry, objects or proprietary materials.
- The previous SDK partial-link CI passed with 11 integrated and 13 stub exports: https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52928802171
- CMake wiring test passed; not a full port link: https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52928802255

## Minimum integration contribution
In an authorized disposable build environment, with the SDK source pinned and prepared as described in port-link.cmake, the maintainer can use the new Switch portlibs resolver:

```cmake
include("/path/to/ReXGlue-XHTTP-Bridge/integration/switch-curl.cmake")
include("/path/to/ReXGlue-XHTTP-Bridge/integration/port-link.cmake")
if(REX_XHTTP_PORT_LINK)
    rex_xhttp_switch_curl()
    rex_xhttp_link_port(renut rex_xhttp_switch_curl)
endif()
```

Place after rexglue_setup_target(renut ...). Build opt-in only. The helper restricts static dependencies to Switch archives, does not fall back to host curl, and does not change trust policy. A private build-only CI executable checks the transport's final dependency link; never distributed as a launcher.

## Requested maintainer-supplied metadata (no game files or keys)
1. TU2 XHTTP import ordinals used in each of the four modules, call argument counts/types/return conventions, and the callback notification semantics.
2. XHTTP callback ownership, status mask, payload size/lifetime, cancellation and reentry expectations. No callback implementation will be turned on without evidence.
3. SDK lifecycle hooks for attaching/detaching a per-thread experimental binding without changing platform authentication, title entitlement, or certificate checks.
4. A maintainer-run authorized full link using the exact build tree, and whether the platform already supplies a trusted CA store.

No request for copyrighted game code, generated binaries, account credentials, keys, or bypass of authentication.

## Verified static HTTPS transport link
CI run 52929885291 passed: https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52929885291. The transport and actual Switch curl/libnx static dependencies linked into an ELF64 AArch64 build-only executable, using the port's ARM64 compile/link flags. No NRO or game content was generated; no TLS connection, callback, SDK full link or FUT operation was executed. Earlier failed attempts identified missing libnx include and mismatched ARM64 link flags, both corrected.
