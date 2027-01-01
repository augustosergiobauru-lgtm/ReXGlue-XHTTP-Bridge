# Public SDK build preparation — 2027-01-01

## Validated toolchain checkpoints
- Upstream SDK pin 8695245484c6520319bf0694491c223954b60bee. New guide commit 13051fa1ba4b4d144b3b03f738d5fa0874d1f74d adds documentation only.
- Windows public generator [run 53048393383](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53048393383): success. Clang 20.1.8, CMake 3.31.6, Ninja 1.13.2; Windows MSVC ABI. Both original and packaged public host generator started with --help. No title input or recompilation.
- Downloaded artifact 18365085147, size 6047057 bytes, archive SHA256 4f0355d37636674139c3eed2f487212140b2bc913ee87959e1b2f1057ade96ec. Verified all six manifest members, CRC and both Windows x86-64 PE headers. It includes the public compiler executable, runtime DLL, provenance and licensing notices. Preserved the verified archive privately as a checkpoint because Actions retention expires January 7; the Git repository stores build instructions and verifier, not third-party binary duplication.
- Public ARM64 SDK [run 53215612711](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53215612711): success. GNU 15.2.0, switch-curl 7.69.1-5, deko3d 0.5.0-1; full actual SDK archive and build-only ELF link, 24 unique XHTTP exports (16 bridge + 8 SDK stubs). The guide lists GCC 16.1.0; this public SDK result is not proof of exact guide toolchain or title compilation.
- [Documented typed direct hook fixture](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53216260601): success on real SDK headers with loopback HTTPS, independent synthetic caller.

## Repeatable archive integrity check
`python3 integration/verify-sdk-package.py rexglue-public-sdk-windows.zip --sha256 4f0355d37636674139c3eed2f487212140b2bc913ee87959e1b2f1057ade96ec`
Executed successfully on the downloaded artifact. The verifier reads only the expected SDK archive members; title files are neither needed nor accepted.

## Scope and remaining prerequisites
Windows/cloud CI and Switch toolchain results establish a public SDK build environment, not a currently running persistent Windows VM. The current local Linux workspace has no devkitPro or CMake/Ninja. The public repository excludes the generated application tree. A complete original title compilation is not established; no proprietary inputs read, generated code, game NRO, auth or license changes undertaken. The maintainers of an independently authorized application must handle title-specific build and ABI validation. Preserve the verified toolchain checkpoints and do not rerun identical SDK tests needlessly.
