# v0.10 — supplied Switch NRO: static XHTTP ABI evidence

Read-only inspection of the owner's supplied 127,713,874-byte NRO. No game
bytes, extracted code, audio, or patched binaries are published. SHA-256:
7f2d72362f52589032ffdacdfca1495bd5f49178a7d63e786c8088f86b6c6881.
Build ID: d8a8e5a323c8e4237a97283ca0e8a253790678a4 (20 nonzero bytes).
NRO0/MOD0, text size 114,159,616 bytes (0x6cdf000). The dynamic string table
has size one; there is no useful conventional dynamic symbol name table.
However, the public SDK's Switch ExportRecord section survives intact.

The exact public layout is described by
[export_records.h](https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/sdk/include/rex/ppc/export_records.h)
and the stub macros by
[hook.h](https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/sdk/include/rex/hook.h).
All 24 XHTTP records have RELR-relocated function pointers, each wrapper
loads its own stub name record and branches to the same SDK warning routine
at file-relative 0x380ae0. This is evidence that all 24 are stubs in this
specific NRO, not merely in the public SDK. No external Nintendo/EA service
behavior is inferred. ARM64 offsets below are relative to NRO load base.

## Direct mapped import thunks and caller census

[CSV](NRO-XHTTP-EXPORTS.csv): 14 distinct XHTTP exports have exactly one
direct branch from a candidate mapped guest thunk. Relocation-backed
adjacent guest-address/ARM64-pointer records form a contiguous main-module
import cluster 0x8376fb88..0x8376fcc8. Every candidate is reached by one
or more direct calls. This is strong static evidence for the mapped thunks,
not a trace; zero direct references for other imports does not exclude
indirect execution. Reproduce with nro_xhttp_inventory.py on a privately
owned NRO; requires NumPy. The script emits only addresses/counts/metadata.

Existing 14 bridge implementations overlap 12 of these 14 references.
WriteData (0xd5) and SetOption (0xd7) are the two missing referenced exports.
QueryOption and CrackUrl have no direct mapped thunk in this image. Prioritize
the missing referenced exports over expanding unreferenced API surface, but
do not infer unknown options or suppress actual TLS/authentication failures.

## Actual registration and callback

- SetStatusCallback guest thunk candidate 0x8376fbe8 maps to ARM64
  0x049a6400; direct registration call at 0x056400a4 in mapped guest
  function 0x830e9580. The thunk does **not** insert the caller word.
  Static call-site dataflow using the public
  [PPCContext](https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/sdk/include/rex/ppc/context.h):
  r3 = request result, r4 = callback pointer 0x830e9368, r5 = 0xffffffff,
  r6 = opaque fourth word loaded from guest r31. No five-word registration
  is established for this wrapper. CloseHandle, Open, Connect, Startup,
  OpenRequest, DoWork and SendRequest thunks visibly insert caller 1; do
  not generalize the unshifted convention to every XHTTP export.
- Callback guest pointer 0x830e9368 has an exact relocation-backed mapping
  to ARM64 0x0149ca00 (mapping record pointer location 0x077d7fb8).
  Static callback analysis proves it reads r5 as the status selector, r4
  as a guest context pointer, r6 as a guest payload pointer for some statuses,
  and r7 as the read-completion length. The handle word r3 is not read in
  the inspected main handler body; its full contract remains a public SDK
  candidate rather than an observed use.
- Status comparisons in this body: 0x400000 send-complete, 0x100000
  write-complete (reads a BE word in r6), 0x20000 headers-available,
  0x80000 read-complete (consumes r7), 0x200000 request-error (reads
  the second BE word via r6). Names agree with the independent public
  XeniOS model. No specific branch found for 0x800 closing or 0x4000
  redirect in this body. The caller passes the same guest r31-derived
  value as the SendRequest context; the registration auxiliary word's
  exact semantics and runtime lifetime remain unproven. Never synthesize
  these statuses or assume context zero for the title.
- The callback has a mapped ARM64 function and a concrete status contract,
  but timing, owner thread, actual guest stack reserve, live payload sizes,
  and other caller paths still need authorized runtime validation.
- The raw SetOption thunk also does not shift caller: four direct calls
  with option identifiers 12, 89, 6 and 63 are present. Their meanings
  and effects must be verified before implementing. WriteData thunk inserts
  caller 1; one direct call. No arbitrary options or security exceptions.

## Observed other argument locations

Open static call uses access 1 and async flag 0x10000000. Connect passes
secure flag 0x00800000 conditionally; OpenRequest passes request flags zero
in the inspected path. These differ from the previous laboratory defaults.
An HTTPS-only bridge may accept the secure-connect case but must reject
plaintext, even if the original title uses it.

## Implemented changes (explicit host opt-in only)

The bridge now accepts an alternative four-word SetStatusCallback layout
when unshifted_status_registration is set by the embedding maintainer.
It records the fourth word as opaque auxiliary metadata (no dereference or
authentication interpretation), validates callback mapping, preserves
mask and inheritance, and rejects use of the pre-send closing transaction
for that profile. No callback address is hardcoded in the implementation,
no automatic title activation or game patch.

Configurable open_flags and secure_connect_flag allow the measured flag
placement with secure_request_flag=0, keeping exact-origin HTTPS
verification and refusing insecure connect. All checks on the actual
certificate remain unchanged. Three new host groups verify flag placement,
raw register layout, bad handles/function addresses, context preservation,
and genuine HTTP 401 with zero unverified callback routing. 76 total host
groups including existing tests. ARM64 partial link remains distinct from
a fully linked NRO or Switch runtime test.

Next: verify actual SetOption semantics (including any security-related
options) and WriteData contract, then implement a transport-driven
notification queue for only demonstrably real events, with verified context
lifetime and exact status-specific buffers. This is client-side SDK
interoperability, not an FUT server or an authentication replacement.
