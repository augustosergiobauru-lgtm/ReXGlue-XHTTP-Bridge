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

## Independent public middleware study — 2027-01-02

- Primary source: [EA Open Source](https://gpl.ea.com/) and [EAWebKit release index](https://gpl.ea.com/eawebkit.html). EA lists EAWebKit 13.4.1.0.0 for FIFA 16 on PC, Xbox One and PS4, not Xbox 360. This listing does not identify the title's DirtySDK/Blaze version or authorize an external service.
- The [standalone DirtySDK mirror](https://github.com/kitsilanosoftware/DirtySDK/blob/master/version.txt) identifies itself as 7.5.3 (June 2009).
- The [EAWebKit mirror](https://github.com/ychin/EAWebKit) at f8b5c9ba619eb80a2a06a073e2aaa08f039a2954 also declares DIRTYVERS 0x07050300 in its bundled DirtySDKEAWebKit header. Therefore these are not evidence of two distinct SDK versions. The three inspected public headers carry BSD-style redistribution notices; the mirrors are not proof of provenance for any unreviewed files.

| Public header (relative to EAWebKitSupportPackages/DirtySDKEAWebKit/local/core/include/) | Git blob SHA | Role |
| --- | --- | --- |
| dirtyvers.h | 600e2bc7fefc93240d96e97a93292c0892bd6477 | Version identity |
| protohttp.h | 4f37e1ce6a70a9fa29d06bc471965ec37a1f6c17 | Generic HTTP client API, state updates and lifecycle |
| protossl.h | 2bf733abbf962274830851ee88cb5cbe3c366dfc | Generic encrypted transport API and connection lifecycle |

The public EAWebKit transport handler provides examples of generic HTTP/SSL use. A search for BlazeSDK in that mirror returned no files. No evidence was found of an authorized Blaze service contract for FIFA 16 Xbox 360. The official [FC Community API announcement](https://www.ea.com/pt-br/games/ea-sports-fc/news/pitch-notes-fc26-community-api-update) describes limited account-data access for approved FC 26 partners, not a legacy game-server integration API.

Engineering decision: retain the validated NetDll runtime; do not replace its encryption with an unverified 2009 TLS stack or assume those public headers match the Xbox 360 title ABI. The public headers are a research reference for generic middleware behavior only. No source code from the mirrors is vendored, no title code or service is reconstructed, and no test or runtime behavior is changed. Actual middleware/service integration still requires a compatible authorized interface and test fixture.

## Official archive verification — 2027-01-02

Downloaded the original [EAWebKit 13.4.1.0.0 ZIP](https://gpl.ea.com/packages/EAWebKit_13.4.1.0.0.zip) from the official release index. Verified locally, without executing any binaries or extracting unrelated packages:
- 40,576,998 bytes; SHA-256 `bf9ce1f181ef5b6bc4393b61eb3b023443709cc49e529f28ebe3ab4abed83411`.
- ZIP CRC check passed. 11,450 entries; 80 entries with DirtySDK in their paths; zero path names containing Blaze (not an exhaustive content search).
- DirtySDKEAWebKit/local/version.txt declares version 7.5.3; dirtyvers.h declares 0x07050300.
- The official archive's protohttp.h, protossl.h and dirtyvers.h have identical Git blob hashes to the inspected ychin/EAWebKit mirror after converting CRLF to LF. This independently verifies the provenance of those three headers.
- [EA's published EAWebKit 16.3.1.1.0 credits](https://gpl.ea.com/packages/licenses/16.3.1.1.0/3RDPARTYLICENSES.HTML) separately include a BSD-style notice for DirtySDKEAWebKit. This does not imply the availability of Blaze or of the game service.
- Conclusion: the package officially associated with FIFA 16 on PC/Xbox One/PS4 still bundles the old general-purpose library. It does not establish the Xbox 360 title's ABI, supported service contract or service authorization. No proprietary program or archive is committed and no runtime modification is made.
