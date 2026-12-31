# XHTTP v0.5: public URL-components candidate
## Independent references
- https://github.com/has207/xenia-edge/blob/edge/src/xenia/kernel/xam/xam_net.cc (Git blob 59e93dd2e0319030d8edda06ceecbf1a3f9c4dc5, X_URL_COMPONENTS and NetDll_XHttpCrackUrl_entry)
- https://github.com/xenia-project/xenia/blob/master/src/xenia/kernel/xam/xam_table.inc (ordinal 0xDC)
- https://docs.rs/xbox360-sys/0.2.0/src/xbox360_sys/xam.rs.html (candidate declarations)
The Xenia Edge implemented export is evidence of a community contract, not
official Xbox SDK documentation or confirmation that FIFA 16 TU2 uses it.
The other searched references list export ordinals, not stable contracts for
the unknown functions. The Edge source accepts but does not apply URL flags.

## Original conservative implementation
- 5 guest arguments (caller, URL address, length, flags, output address);
  60-byte big-endian URL components, offsets verified from public candidate.
- Bounded ASCII URL parsing, explicit HTTP/HTTPS scheme and port reporting;
  HTTP parsing is not HTTP transport. No destination change or networking.
- Null output pointer with nonzero length produces a bounded guest slice.
  Caller-owned output buffers receive terminated copies only after validation.
- Refuse credentials, unsupported flags, invalid ranges, aliasing and too
  large input; on insufficient buffer report required size without partial
  output. Error mapping is a conservative generic Win32 convention (122),
  not verified TU2. This policy differs from Edge in some failure cases.
- Enabled only by explicit Profile.url_components, itself after Startup of
  an allowed profile. Real SDK stays disabled until a maintainer attaches a
  verified profile. No changes to TLS, authentication, licensing or callbacks.
- IPv6 handling is a syntactic subset, not a full IP-address validator;
  this function cannot permit connections to arbitrary origins.

The host build passed 22 transport groups and 25 bridge groups (five new).
The actual Switch SDK cross-compile workflow is required for validation of
the 12th raw binding. Full port linkage, original guest callbacks, TU2
call-site verification and physical Switch TLS remain separate milestones.

## Verified build results
- [ARM64 SDK partial link](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52930508030): success, pinned real SDK networking unit, 24 distinct XHTTP export definitions (12 optional bridge bindings, 12 original stubs).
- [CMake target wiring](https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/52930508065): success.
- Host 25 bridge groups also passed AddressSanitizer/UndefinedBehaviorSanitizer with leak detection disabled; four SDK helper groups passed separately. This is not physical console testing or TU2 verification.
