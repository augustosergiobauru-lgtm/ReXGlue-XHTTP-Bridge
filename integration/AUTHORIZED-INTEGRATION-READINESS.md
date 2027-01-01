# Authorized integration readiness — 2026-12-31
## Verified
* Public port's current 11 relevant CMake/config/SDK files have the same Git blob IDs as the pinned public revision 8695245484c6520319bf0694491c223954b60bee. The snapshot is public metadata/source only.
* v0.2 physical diagnostic: 32/32 in both applet and application mode. v0.3: 32/32 in application mode, graphics dequeue issue not present in the new crash entries; the SDK CRT exit hook caused the subsequent fatal report. v0.4 uses the SDK's orderly exit route; no physical confirmation is claimed.
* SDK XHTTP integration CI on v0.4 commit passed. This is a real public SDK link check, not a FIFA executable.
* The original application CMake defines its host executable and invokes rexglue_setup_target. The existing port-link.cmake provides an opt-in static runtime attachment after target setup; the bridge does not activate itself. The existing SDK lab already validated that link dependency graph.
## New preflight
Run `python3 integration/verify-port-readiness.py /path/to/authorized-private-port-source` only on an independently authorized local tree. SHA-1 here is Git blob identity for known public files, not an authorization or security guarantee. The generated directories are checked only by presence, nonempty .cpp file metadata, and lack of symlinks; no generated source, game binary, assets, private paths, or keys are read or uploaded. A changed public baseline requires review, including authorized modifications; the probe is intended to run before applying the experimental SDK changes.
`python3 integration/test_port_readiness.py -v` passed 7/7 synthetic tests locally: missing generated input, valid synthetic tree with activation still disabled, empty generated CPP, modified public file, symlink in generated tree, public-file symlink, no generated file reads.
Live public snapshot result: 11/11 matched, four generated directories and two generated CMake files missing. CLI exit 2 as expected. Only public source files were staged. This does not replace full compile validation.
## Handoff gates
1. Independently authorized complete private source/build tree, available to its maintainer. Do not transmit proprietary generated code or game assets.
2. Baseline preflight passes or differences are reviewed; real build logs establish the unmodified authorized target links. Static SDK attachment remains opt-in and disabled.
3. Maintainer confirms supported extension, lifecycle/thread ownership and verified native notification ordering, callback ABI, error codes and buffer lifetimes. Synthetic callback tests alone are not proof of a title's contracts.
4. Only then may an explicitly permitted service origin and trust policy be configured. Preserve authentication, licensing and TLS verification. No credential substitution or service impersonation.
5. A new authorized integration test must be performed by the maintainer on the actual runtime. No existing compiled NRO modified and no gameplay or FUT function claimed.
