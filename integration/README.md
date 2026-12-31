# Direct ReXGlue SDK binding experiment

Current v0.10: [actual NRO static ABI evidence](NRO-EVIDENCE-V010.md).
Previous v0.9: [TU2 evidence and closing transaction](TU2-CALLBACK-V09.md).
Previous v0.8: [handle lifetime and callback registration](HANDLES-V08.md).
The v0.5 baseline below is historical.

The SDK reference is pinned to the public source commit
8695245484c6520319bf0694491c223954b60bee of Spawnn-7/FIFA-16-nx.
No game files, generated game code, or original project modifications are used.
The HTTPS transport is unchanged. The URL parser is a restricted new bridge operation.

## Integration contract
- **12** of 24 XHTTP exports have optional direct SDK raw bindings, including
  CrackUrl under a separate opt-in candidate profile. SetStatusCallback remains the original SDK stub
  because the guest callback ABI remains unverified. No replacement of XAUTH,
  sign-in, licensing, credentials, TLS trust, or authorization services.
- prepare-sdk.py validates the exact two public SDK Git blob hashes and adds
  a virtual heap lease plus conditional guards around the 12 stubs in a
  DISPOSABLE checkout only. With no build flag the SDK retains original stubs.
- ScopedMemory holds one ordinary guest virtual heap's recursive mapping mutex
  from first valid range to end of dispatch, checks every range via
  QueryRangeAccess, committed page state, and SDK host permission query, and calls MarkExportWrite after copying bytes. It does not
  expose physical or XEX heaps, cross-heap access, or guest callback execution.
  Guest-owned buffers must remain stable by the guest caller's contract; the
  title lifecycle must quiesce memory resets/teardown. No SDK-wide lifecycle
  guarantee has yet been demonstrated. DoWork does not acquire a memory lease.
- The binding requires an explicitly attached current SDK guest thread and
  exact same kernel memory instance. Default state is DISABLED, never silently
  fabricates successful sign-in or redirects an original service.
- Failures go through the SDK's XThread::SetLastError using conservative
  standard Win32 error codes; their precise XHTTP/TU2 equivalence remains
  unverified. Successful calls preserve the prior error. No credentials or
  TLS exceptions are introduced.
- The SDK embedding must explicitly attach a verified permitted profile on
  the owning guest thread, and detach on title shutdown before memory teardown.
  No automatic activation, no patch to the original game binary.

## Build and validation
Public SDK code references:
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/system/xmemory.h
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/src/system/xmemory.cpp
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/system/xthread.h
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/include/rex/hook.h
- https://github.com/Spawnn-7/FIFA-16-nx/blob/main/sdk/src/kernel/xam/xam_net.cpp
- https://learn.microsoft.com/en-us/windows/win32/debug/system-error-codes--0-499-
- https://learn.microsoft.com/en-us/windows/win32/debug/system-error-codes--500-999-

Four host test groups cover real mutual exclusion in a mock heap, invalid
ranges, copy and write notification, and fail-closed error mapping. These are
not real SDK execution tests. The integration build workflow checks out only
public SDK code/headers and compiles against the actual pinned SDK headers;
it attempts a relocatable partial link of the SDK object and HTTPS archive.
A full SDK/game link, real guest threading, callbacks, original TU2 ABI
validation and physical Switch test are separate future milestones.
