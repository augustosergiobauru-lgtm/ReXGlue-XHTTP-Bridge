#pragma once
#include "xhttp_bridge.hpp"

namespace rex_xhttp {
// Structural adapter for the public ReXGlue PPCContext named-register layout.
// This does not assume that the SDK's raw 'base' pointer is a valid mapping.
// The caller must supply a pinned GuestMemory and map Result::error to the
// verified per-thread Xbox error contract before registering a real export.
template<class PPCContext>
Result dispatch_rex_context(Bridge& bridge, Word ordinal, PPCContext& ctx, GuestMemory& memory) noexcept {
    Registers r{};
    r[3]=ctx.r3.u64;r[4]=ctx.r4.u64;r[5]=ctx.r5.u64;r[6]=ctx.r6.u64;
    r[7]=ctx.r7.u64;r[8]=ctx.r8.u64;r[9]=ctx.r9.u64;r[10]=ctx.r10.u64;
    auto result=bridge.dispatch(ordinal,r,memory);
    ctx.r3.u64=r[3];
    return result;
}
}
