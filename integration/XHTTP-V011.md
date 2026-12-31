# v0.11 — incremental HTTPS uploads and real transport observations

Independent experimental transport compatibility; no original application,
game data, platform authentication or credentials are distributed or modified.

## Evidence and scope

The previously inventoried owner-supplied NRO (SHA-256 in NRO-EVIDENCE-V010.md)
references WriteData ordinal 0xd5 and SetOption ordinal 0xd7. The WriteData
call at NRO offset 0x046bda44 uses a caller-inserting wrapper and a null
written-count pointer. SetOption calls at 0x056400f8, 0x0564013c,
0x0564019c and 0x05640258 use unshifted r3..r6: handle, ID, pointer, length.
All lengths were four; option IDs 12, 89, 6, 63 observed. Option 63 uses
a big-endian value 8. The other values are runtime-dependent. Static
evidence does not establish original return/error codes or asynchronous timing.

## Implementation

* Explicit opt-ins: streaming_upload, unshifted_set_option, observe_transport.
* SendRequest with initial length below total starts a real libcurl transfer.
  Its read callback pauses when data runs out. WriteData copies bounded guest
  chunks (1 MiB maximum per request), resumes the transfer if paused, and
  writes the accepted byte count if the optional pointer is present. That
  count is **not** confirmation of delivery. Invalid lengths, stale handles,
  aliasing, and writes after completion are rejected.
* SetOption accepts only pre-submission request handles and a BE 32-bit value.
  ID 63 accepts exactly 8, forces fresh/nonreusable connection. ID 89 accepts
  exactly 0; redirects remain disabled. ID 6 accepts 1..120000 ms, applying
  a conservative receive-inactivity policy once curl reports pretransfer
  and the declared upload is sent. This is polling-dependent and bounded by
  the existing total timeout, not an exact Xbox timeout implementation.
  ID 12 and other options fail closed: no invented semantics, no security or
  certificate options. Positive redirect limits are not implemented.
* DoWork now samples real libcurl upload-byte counts and completed response
  headers/terminal status. ReadData records its actual copied byte count,
  including EOF. The opt-in host observation mailbox records the request,
  current registration, context, real HTTP status, and real transport error.
  It is bounded to 256 with explicit overflow, and drops stale closed records.
  SDK code can drain it only outside exports/callbacks on the attached owner.
* The transport observations are NOT XHTTP guest notifications. Upload byte
  progress does not establish XHTTP WRITE_COMPLETE, and terminal response
  headers are later than a native HEADERS_AVAILABLE event might be. A real
  XHTTP SENDREQUEST_COMPLETE point and error payload mapping are still
  unverified, as are guest callback scheduling/reentry and pointer lifetime.
  No synthetic notification, error mapping, credential, or login is emitted.

## Verification

Run `bash build-host.sh`; the ephemeral local TLS fixture checks split upload
echo, BE count, null pointer, rejected invalid memory/unsupported options,
real HTTP 401, idle abort, transport observations and regression tests for
TLS trust, hostname and lifecycle. Host assertions do not establish the
game's behavior.

CI recompiles the separately authored bridge against the pinned public SDK
and partially links 16 bridge exports with 8 untouched original stubs.
See Actions for actual result. This is not the final application link.
The SDK's generated application code remains unavailable in the public
checkout; the NRO alone is not a buildable source tree.

Next gate: obtain authorized buildable app source or maintainer integration,
verify event scheduling and native payload contracts, do full ARM64 link,
then physically test the integrated client against an authorized HTTPS
fixture. No FUT server, sign-in simulation or licensing modification.

References:
- https://curl.se/libcurl/c/CURLOPT_READFUNCTION.html
- https://curl.se/libcurl/c/curl_easy_pause.html
- https://curl.se/libcurl/c/CURLOPT_FORBID_REUSE.html
- https://curl.se/libcurl/c/CURLOPT_XFERINFOFUNCTION.html
