# Physical SDK runtime validation

User-supplied diagnostic result.txt contains 19 explicit PASS lines, zero FAIL lines and final "ALL SDK RUNTIME CHECKS PASSED". The user's supplied NRO SHA-256 matches GitHub Actions artifact 18371537913 exactly: d3df1fc5c53788e9e9c384f0160f3f96b6b8f9150551df4582a32abc46562eec. Source commit 0f9e3ed1a76f7072c906039547f356e264ee215b; run 53066572900.

This establishes physical execution of the public SDK Runtime::Setup, XHostThread, real PPCContext and guest virtual memory, explicit bridge binding, 200 GET and POST, unchanged 401/403, redirect policy, CA/hostname rejection and origin/pointer/base guards. Detach restores fail-closed. Thread joined and SDK shutdown returned. These are synthetic export invocations only: no title code, automatic guest callbacks, online authentication, or title integration was tested.

A blue fatal screen was also reported. The provided crash reports describe qlaunch/hbloader (renut) and megabonk_nx, with filename Unix timestamps in August 2026, and none identifies rex-runtime-probe. They cannot be attributed to the current run without matching fresh telemetry. The completed result log proves networking and SDK shutdown, but not return-to-hbmenu/applet cleanup. Do not repeat the same NRO in Applet Mode until the exit path is audited. Preserve existing game and system files. No personal raw logs are published.
