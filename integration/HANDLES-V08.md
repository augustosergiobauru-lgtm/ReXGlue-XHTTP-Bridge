# v0.8: independent handle lifetime and callback registration

Evidence: [v0.7 notification research](XHTTP-NOTIFICATIONS-V07.md), particularly
the two public XeniOS console scenarios (Jasper, kernel/XAM 17559). This is
not independent testing of FIFA 16 TU2.

Implemented:
- Session, connection and request handles close individually. Parent close
  never implicitly deletes descendants. Transport options and User-Agent
  are copied at creation. Closing a session also suppresses its terminal
  mailbox delivery. Shutdown explicitly closes every remaining handle.
  New sends from a disconnected child are rejected because actual network
  semantics after parent closure were not measured. A second session is
  blocked until all existing handles are closed (single polling owner).
- SetStatusCallback (0xCE) is an optional raw SDK export: caller, handle,
  callback, mask, reserved. It supports all three handle types, returns the
  preceding callback address, and inherits callback/mask by value at child
  creation. Tested masks 0x800 and 0xFFFFFFFF are accepted; null unregister
  with mask zero is a conservative additional policy, other masks and
  nonzero reserved are rejected. Address must be aligned and registered in
  the SDK function table. A bad registration handle returns zero and
  LastError 0x2EF2; successful registration clears LastError.
- QueryOption (0xD6), option 1 only, returns the registered pointer as a
  big-endian 4-byte word and updates length. Short buffers report required
  size, overlapping or invalid memory fails closed. No other option accepted.
- Optional SDK registration profile uses a bounded guest-memory arena.
  SystemHeapAlloc reserves 4096 x 32 bytes once at attach; ScopedMemory
  validates and initializes the source-model self pointer at +4. Remaining
  bytes are zero, not a claim of the original guest object layout. Slots
  are never recycled during the attachment, including across Shutdown;
  exhaustion fails closed. Actual guest arena is freed upon owner detach,
  which must precede SDK memory teardown. This avoids allocating guest memory
  while a guest I/O heap lease is held. Without this opt-in the bridge
  retains opaque logical handles. The pool policy is our design, not the
  original Xbox allocator.
- The host-only observed-close helper now verifies that the callback and mask
  exactly match a live pre-send registration in the arena. It retains the
  v0.7 BE memory payload checks and externally verified contract gate.
  Nothing auto-dispatches this helper on CloseHandle. It is not yet the
  game's synchronous closing notification path. No network statuses or
  authentication notifications are synthesized.
- Guest function invocation is still gated, not scheduled from the exports.
  Registration and querying alone do not verify guest code or FUT access.
  The legacy synthetic host-only completion test remains separate. In the
  registration profile, terminal transport mailbox entries always expose
  callback address zero, even with an all-status mask, preventing accidental
  interpretation as verified network callback events.

Scope: profile.status_callback_registration defaults false; SDK attach must
explicitly enable it, own the thread and memory, and choose an exact
permitted HTTPS origin. No credentials, certificate verification, redirect
policy, XAUTH, license, or sign-in logic changed. Only the disposable SDK
copy is guarded when building; upstream project and game remain intact.

Host validation: 54 runtime/bridge test groups (22 transport and 32 bridge),
plus 4 memory adapter, 4 callback gate, and 5 notification/arena groups
(67 total). Local HTTPS fixture verifies unchanged 401/403, certificate
rejection, and no redirect. No guest title code or Switch execution.
CI tests compile against pinned public SDK and check partial relocatable
link of 14 implementations and 10 original stubs; see Actions for result.
Full SDK link, TU2 caller verification, closing callback timing and actual
execution on Switch remain open.
