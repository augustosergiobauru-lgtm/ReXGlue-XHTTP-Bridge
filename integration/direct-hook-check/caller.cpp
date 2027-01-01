#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <cstdint>

// Independently authored caller, not generated title code.
REX_EXTERN(rex_lab_client_status);
bool call_lab_status(std::uint32_t handle, std::uint32_t tag,
                     std::uint32_t expected, std::uint8_t* base) {
    PPCContext ctx{};
    ctx.r3.u64=handle;ctx.r4.u64=tag;
    ctx.r12.u64=0x123456789abcdef0ULL;
    rex_lab_client_status(ctx,base);
    return ctx.r3.u64==expected&&ctx.r4.u64==tag&&ctx.r12.u64==0x123456789abcdef0ULL;
}
