# DirtySDK / Blaze authorized integration gate

## Working components (verified evidence)
- Standalone XSocket TCP exchange on a physical Switch: user screenshots, both ends PASS.
- Actual public SDK NetDll guest wrappers in Linux: [run 53224230445](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53224230445), ten PASS records.
- Switch NetDll NRO compilation and export verification: [run 53225841816](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53225841816). User chose to defer physical test; not represented as execution.
- Actual guest NetDll encrypted transport with OpenSSL, trusted peer and hostname checked, untrusted peer and wrong hostname refused: [run 53225718536](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53225718536). This is not an execution of EA middleware.

## Maintainer-provided information
[Issue #2, maintainer response](https://github.com/Spawnn-7/FIFA-16-nx/issues/2#issuecomment-8293953907) identifies DirtySDK (ProtoHttp, ProtoSSL) and Blaze over NetDll/XNet. [Build guide](https://github.com/Spawnn-7/FIFA-16-nx/blob/main/docs/building-fifa16.md) identifies SDK source and generic hook support. The named seven imports have independent runtime test coverage. This is a verified integration point on the SDK side; it is not a service-side contract.

Reviewed public files docs/fifa16-notes.md, docs/fifa16-near-exact.md, docs/README.md,
docs/mods.md, app/config/renut_hooks.toml, and app/src/renut_app.h for references to the
middleware and service extension. No additional supported community-service
contract found in these files. No protected binaries or game assets fetched.

## Required inputs for next stage
1. A documented, authorized DirtySDK/Blaze test service or integration interface
   with endpoint configuration supported by the client, not a replacement of an
   official service or redirected title traffic.
2. The supported API and service request/response contract and allowed test
   scenarios. Explicitly confirm whether the incomplete XNet DNS/socket APIs
   identified in the inventory are required.
3. An authorized integration environment in which normal platform authentication,
   certificate identity, entitlement and licensing remain enforced.

Do not implement guessed protocol messages or reproduce title code, modify
authentication, redirect official traffic or declare UT functionality. Once a
supported test interface is available, use its documented smoke test end-to-end
rather than repeating transport tests. No further hardware tests requested
until the user chooses to execute them.
