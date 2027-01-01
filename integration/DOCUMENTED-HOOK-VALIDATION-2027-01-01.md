# Documented client extension check — 2027-01-01

Upstream guide: https://github.com/Spawnn-7/FIFA-16-nx/blob/13051fa1ba4b4d144b3b03f738d5fa0874d1f74d/docs/building-fifa16.md

The public SDK implements a typed REX_HOOK macro via HostToGuestFunction and PPCContext. The upstream game's published hook configuration has an empty functions table and the generated four module source trees and two CMake files are intentionally not present. The game-specific direct hook symbol and native ABI are not established by that guide. No original client, generated source, game data, authentication, licensing or service routing is changed.

Independent check: two self-authored C++ translation units compile against pinned real SDK header definitions. The lab hook uses a synthetic scalar signature, calls the existing bridge for an actual HTTP status and returns via real PPCContext. The only host-runtime shim is the diagnostic ExportCounter, not a replacement runtime. All network traffic is localhost HTTPS with ephemeral fixtures, no external service. The test is intended to prove the documented macro's call/link/marshalling route and the transport result, not guest timing, shipped title calls, or full runtime execution. CI outcome must be checked separately.

Read-only preflight expanded from 11 to 19 public file identities. GitHub API confirmed 19/19 matched the published guide commit; all four generated directories and both generated CMake files returned HTTP 404. Seven local synthetic regression cases passed. Presence check never opens generated code, and does not grant title authorization or activate anything.

Next gate for the maintainer: complete independently authorized application build and a verified client-specific extension contract. Do not request game code, keys or credentials. The game is not run or recreated by this fixture; no FUT operation is claimed.
