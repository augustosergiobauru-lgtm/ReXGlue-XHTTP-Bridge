# SDK integration v0.3 — verified build (2026-12-31)

- SDK source: Spawnn-7/FIFA-16-nx, pinned public revision `8695245484c6520319bf0694491c223954b60bee`.
- Workflow: https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52927875802 (SUCCESS).
- Binding source commit: `448f4b19a12ccd520efb37d22d2f17137501b15b`.
- SDK headers and original networking translation unit compiled with devkitA64.
- Disposable SDK checkout: exact two blob hashes checked before the virtual heap lease and 11 guarded stubs were applied. The original repository is untouched.
- Actual relocatable link of guarded SDK xam_net.cpp, bridge wrapper and HTTPS objects succeeded. 24 XHTTP symbols exactly: 11 experimental implementations and 13 original stubs; callback, credential and authentication-query stubs independently confirmed in the SDK object. No duplicate exported symbols.
- Local artifact verification: ZIP integrity PASS, both objects ELF64/AArch64, 11 bridge functions, rex_exports section present.
- Artifact: rex-xhttp-sdk-binding-arm64, ID 18314227260, ZIP 1420510 bytes.
- SHA-256: 6ae57d6f8c9aea888db3a7e8de3c391321f2d765f96d5d8434bdf0b62e782a34.
- Host: four additional SDK adapter test groups passed (mock memory lease and error mapping); v0.2 transport and bridge tests unchanged.
- First build attempt failed at spdlog tm_gmtoff; corrected compiled spdlog configuration; subsequent builds passed.
- The uploaded objects contain only the new binding and bridge, not the validation-only SDK xam_net object. They are NOT a linked NRO. Actual TU2 call contracts, lifecycle attachment on a licensed title, callback scheduler and complete SDK/client link and execution on Switch remain unverified. The new binding is disabled until explicitly attached by an approved host context. No bypass, fabricated identity, licensing change or EA traffic was implemented.
