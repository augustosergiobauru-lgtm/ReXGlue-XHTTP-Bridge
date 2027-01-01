# Maintainer guide verification — 2027-01-01

## Verified upstream change
- Upstream guide: https://github.com/Spawnn-7/FIFA-16-nx/blob/13051fa1ba4b4d144b3b03f738d5fa0874d1f74d/docs/building-fifa16.md
- Compared previous pinned source 8695245484c6520319bf0694491c223954b60bee with 13051fa1ba4b4d144b3b03f738d5fa0874d1f74d through GitHub API: ahead by one commit, only docs/building-fifa16.md added. The tested public SDK source did not change.
- Inspected current manifest, Switch module linker and runtime registration, build script and SDK networking exports. They corroborate the four-module topology and the existence of networking stubs.
- At the new commit, all four generated source directories and both generated main CMake files still returned HTTP 404 via GitHub Contents. The guide deliberately excludes generated title material. The public repository alone remains insufficient for a complete game application build.
- The documented host toolchain is Windows-oriented; the Switch build script hardcodes local Windows paths. The earlier successful public SDK generator build is not a complete application build.

## Independent regression verification
On 2027-01-01, retrieved the current public bridge source and ran `bash build-host.sh` in an isolated Linux workspace. Exit 0. Host HTTPS, bridge and close-dispatch suites all passed (local test service only). Verified rejected untrusted certificate / wrong hostname, preserved actual HTTP 401/403, explicit redirect behavior, bounded buffers, cancellation, stale handles and no unverified guest callback execution.

Added `integration/test_verify_port_input.py`: five synthetic-fixture regression tests passed. Run with Python 3.11+:
`python3 integration/test_verify_port_input.py -v`
They verify metadata-only trees fail, incomplete module output fails, path escapes fail, and a complete synthetic tree returns presence-only status (not a runtime or entitlement result).

Previous real ARM64 SDK runtime archive link: https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53024294042
This verifies static SDK compilation and symbol coverage, not guest callback semantics or the full executable.

## Safe next gate
Validate an independent synthetic runtime integration with the actual SDK and an explicitly approved HTTPS test endpoint. Keep real certificate/name validation and failures intact. A maintained authorized application build and verified callback contract are prerequisites for any application-level integration claims. Neither game-derived sources nor a full NRO were generated here. No modifications to upstream, no title assets or credentials, no authentication/entitlement changes. The current direct-hook suggestion identifies an integration surface, not a validated callback ABI or a working FUT connection.
