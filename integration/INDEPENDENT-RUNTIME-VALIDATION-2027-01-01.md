# Independent SDK runtime verification (2027-01-01)

## Physical evidence already recorded
The public bridge repository's sdk-runtime-callbacks branch records 32/32 synthetic checks passed on real Nintendo Switch hardware in the prior v0.2/v0.3 diagnostic, including real SDK Runtime::Setup, XHostThread, PPCContext, virtual-memory leases, HTTP GET/POST, actual 401/403, certificate/hostname rejection, and a registered **self-authored** callback through the actual SDK FunctionDispatcher::ExecuteTrap. See:
https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/blob/sdk-runtime-callbacks/integration/SDK-CALLBACK-EXIT-AUDIT.md

The earlier probe had an exit error. v0.4 orderly exit was built, but clean physical exit was not confirmed. This evidence is not a complete title test and no physical run was repeated on January 1.

## Reconciliation with main
Compared integration binding, adapter, guest-memory/callback headers and transport sources between main (0d22e54c66284b51eb54552b5ebec05d45c68d78) and the validated physical v0.2 revision e067e2f48163dcfc70f9c528f6afa9578e90092f. The physical bridge and SDK binding are identical to main; the physical TLS implementation differs. The main transport lacked explicit CA isolation from the physical branch.
This change adopts the exact previously tested TLS source blob 4c381b49ce7051555312f2750533650cb6cb27cb. Explicit CA files are bounded, and supported libcurl versions use per-request copied CA data with connection/session reuse disabled. Older libcurl file-loader fallback does not provide the same in-memory byte snapshot. Peer and hostname checking remain mandatory; no credentials or service destination is substituted.

## New independent regression results (local Linux)
- Host HTTPS/bridge/close-dispatch suites: all pass.
- Added tests: CA rotation at the same path (trusted -> untrusted -> trusted), simultaneous trusted/untrusted connections, missing/empty/oversized CA rejected before transfer: 3/3 pass.
- Additional synthetic SDK boundary suites: 13/13 pass (guest memory/lease, callback validation and notification representation).
- These were genuine loopback TLS requests, not requests to EA or any third-party account service. The forced CA-file fallback also passed all host transport checks on local libcurl 8.14.1; this is not a test of the Switch legacy library version. The boundary models are synthetic and do not prove hardware behavior.

The full SDK archive workflow now also triggers for bridge source/header changes and retains the exact previously validated SDK pin (only documentation changed upstream). The first CI attempt with the documentation-only revision correctly failed the existing strict FFmpeg preparation revision check; the workflow pin was restored, not the guard weakened. Separate automated host regression workflow added. Any CI result is separate from physical execution. No game assets, game code, NRO, or authentication/licensing changes.
