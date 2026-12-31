// Optional integration TU for the public ReXGlue SDK, not an original game.
#include "rex_sdk_binding.hpp"
#include "sdk_memory_adapter.hpp"
#include "guest_handle_arena.hpp"
#include "last_error.hpp"
#include "rex_context_adapter.hpp"
#include <rex/hook.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <memory>
#include <limits>
#include <rex/system/function_dispatcher.h>

#if !defined(REX_XHTTP_EXPERIMENTAL_BINDING)
#error Build this file only with the opt-in integration flag.
#endif

namespace rex_xhttp::sdk {
namespace {
struct Api {
    using Heap=rex::memory::BaseHeap;
    rex::memory::Memory& memory;
    Heap* heap(Word a){return memory.LookupHeap(a);}
    bool ordinary_virtual(Heap& h){return h.heap_type()==rex::memory::HeapType::kGuestVirtual;}
    std::unique_lock<std::recursive_mutex> lease(Heap& h){return h.AcquireExperimentalVirtualIoLease();}
    bool accessible(Heap& h,Word a,Word end,bool write){
        // QueryRangeAccess checks guest protection bits. It is insufficient
        // alone: also check commitment and actual host mapping permissions.
        using namespace rex::memory;
        const auto permitted=[&](PageAccess access){
            return access==PageAccess::kReadWrite||(!write&&access==PageAccess::kReadOnly);
        };
        if(!permitted(h.QueryRangeAccess(a,end)))return false;
        const auto page=h.page_size();
        if(!page||(page&(page-1)))return false;
        std::uint64_t cursor=a&~(page-1u);
        while(cursor<=end){
            HeapAllocationInfo info{};
            if(!h.QueryRegionInfo(Word(cursor),&info)||!(info.state&kMemoryAllocationCommit))return false;
            // Switch maps guest pages through RexGm; independently check the
            // actual host access for the requested page, not just guest bits.
            // Do not accept mismatched/MMIO/no-access host pages.
            const std::uint64_t begin=cursor<a?a:cursor;
            const std::uint64_t stop=cursor+page-1<end?cursor+page-1:end;
            std::size_t length=std::size_t(stop-begin+1),actual=length;
            PageAccess host_access=PageAccess::kNoAccess;
            if(!rex::memory::QueryProtect(memory.TranslateVirtual(Word(begin)),actual,host_access)
               ||actual<length||!permitted(host_access))return false;
            cursor+=page;
        }
        return true;
    }
    std::uint8_t* translate(Word a){return memory.TranslateVirtual(a);}
    void mark_write(const void* p,std::size_t n){rex::memory::MarkExportWrite(p,n);}
};
// Host thread-local ownership is limited to a single explicitly attached
// guest thread. SDK title shutdown must call detach before disposing memory.
thread_local std::unique_ptr<Bridge> binding;
thread_local rex::system::XThread* owner=nullptr;
thread_local rex::runtime::ThreadState* thread_state=nullptr;
thread_local rex::memory::Memory* owner_memory=nullptr;
thread_local bool in_export=false;
thread_local bool in_callback=false;
thread_local bool registration_enabled=false;
thread_local Word arena_base=0;
constexpr Word arena_slots=4096;
bool registered_callback(Word address) noexcept {
    try {
        auto* ks=rex::system::kernel_state();
        return address&&!(address&3u)&&ks&&owner_memory&&ks->memory()==owner_memory&&
            ks->function_dispatcher()&&ks->function_dispatcher()->memory()==owner_memory&&
            ks->function_dispatcher()->GetFunction(address)!=nullptr;
    }catch(...){return false;}
}
thread_local CallbackGate callback_gate;
void fail(PPCContext& ctx,Word code) noexcept {
    ctx.r3.u64=0;
    if(rex::system::XThread::Current())rex::system::XThread::SetLastError(code);
}
void call(Word ordinal,PPCContext& ctx,std::uint8_t* base) noexcept {
    auto* current=rex::system::XThread::Current();
    auto* ts=rex::runtime::ThreadState::Get();
    if(!current||!ts||!binding||current!=owner||ts!=thread_state){fail(ctx,50);return;}
    auto* ks=rex::system::kernel_state();
    if(!ks||!ks->memory()||ks->memory()!=owner_memory||base!=owner_memory->virtual_membase()){fail(ctx,998);return;}
    if(in_export){fail(ctx,50);return;}
    struct ExportGuard { ~ExportGuard(){in_export=false;} } export_guard;
    in_export=true;
    Api api{*owner_memory};
    // The lease is destroyed before updating the thread's last error.
    Result result;
    {ScopedMemory<Api> memory(api,registration_enabled?registered_callback:nullptr);result=dispatch_rex_context(*binding,ordinal,ctx,memory);}
    // A real error is not replaced with a fabricated success; normal successful
    // calls leave the pre-existing thread-local LastError untouched.
    if(result.error!=Error::none)rex::system::XThread::SetLastError(last_error(result.error));
    else if(registration_enabled&&(ordinal==0xce||ordinal==0xd6))
        rex::system::XThread::SetLastError(0); // measured successful registration/query
}
}
bool attach(Profile profile) noexcept {
    if(!profile.enabled||profile.completion_mask||binding)return false;
    auto* current=rex::system::XThread::Current();
    auto* ts=rex::runtime::ThreadState::Get();
    if(!current||!ts)return false;
    auto* ks=rex::system::kernel_state();
    if(!ks||!ks->memory())return false;
    Word allocated=0;
    try{
        const bool registration=profile.status_callback_registration;
        if(registration){
            // Allocate once outside exports: no cross-heap allocation while
            // guest buffers are leased. Source-model size, +4 BE self word.
            // Slots are not reused before detach, preventing stale handles.
            allocated=ks->memory()->SystemHeapAlloc(arena_slots*guest_slot_bytes,guest_slot_bytes);
            if(!allocated) return false;
            auto initial=initialize_guest_handle_arena(allocated,arena_slots);
            Api api{*ks->memory()};ScopedMemory<Api> mem(api);
            mem.write(allocated,initial.data(),initial.size());
        }
        binding=std::make_unique<Bridge>(std::move(profile),allocated,allocated?arena_slots:0);
        arena_base=allocated;registration_enabled=registration;
        owner=current;thread_state=ts;owner_memory=ks->memory();return true;
    }catch(...){
        if(allocated)ks->memory()->SystemHeapFree(allocated);
        return false;
    }
}
bool take_network_observations(ObservationBatch& out) noexcept {
    auto* ks=rex::system::kernel_state();
    if(!binding||in_export||in_callback||!ks||ks->memory()!=owner_memory||
       rex::system::XThread::Current()!=owner||rex::runtime::ThreadState::Get()!=thread_state)return false;
    try{out=binding->take_network_observations();return true;}catch(...){return false;}
}
void detach() noexcept {
    // Title owner must detach before memory disposal. Do not free another
    // thread's arena or touch a replaced kernel memory object.
    if(binding){
        auto* ks=rex::system::kernel_state();
        if(in_export||in_callback||!ks||ks->memory()!=owner_memory||rex::system::XThread::Current()!=owner||
            rex::runtime::ThreadState::Get()!=thread_state)return;
    }
    binding.reset();
    if(arena_base)owner_memory->SystemHeapFree(arena_base);
    arena_base=0;registration_enabled=false;owner=nullptr;thread_state=nullptr;owner_memory=nullptr;
}
namespace {
struct SdkCallbackBackend {
        bool prepare(const CallbackContract& contract,Word mask,const XhttpNotification& notice,
                     CallbackInvocation& invocation) const {
            Api api{*owner_memory};
            ScopedMemory<Api> memory(api);
            return pack_observed_close(contract,mask,notice,memory,invocation);
        }
        bool owns_current_thread() const {
            auto* ks=rex::system::kernel_state();
            return !in_export&&!in_callback&&binding&&owner&&thread_state&&owner_memory&&ks&&
                   ks->memory()==owner_memory&&rex::system::XThread::Current()==owner&&
                   rex::runtime::ThreadState::Get()==thread_state&&
                   thread_state->context()&&ks->function_dispatcher()&&
                   ks->function_dispatcher()->memory()==owner_memory;
        }
        bool registered_function(Word address) const {
            return rex::system::kernel_state()->function_dispatcher()->GetFunction(address)!=nullptr;
        }
        bool stack_ready(std::size_t count) const {
            // ExecuteTrap's internal call subtracts 176 bytes from guest r1.
            // Only a host-verified reserve is checked; this is not a proof of
            // the guest function's stack depth. The title must pin lifetime.
            auto sp=thread_state->context()->r1.u64;
            if(sp>std::numeric_limits<Word>::max()||sp<count||(sp&15u))return false;
            Api api{*owner_memory};
            ScopedMemory<Api> memory(api);
            auto start=Word(sp-count);
            return memory.writable(start,count);
            // The temporary heap lease ends before entering guest code.
        }
        std::uint64_t execute_trap(Word address,std::uint64_t* args,std::size_t count) const {
            auto* ts=thread_state;
            auto* ctx=ts->context();
            PPCContext saved=*ctx;
            struct CallbackScope { ~CallbackScope(){in_callback=false;} } scope;
            in_callback=true;
            try{
                return rex::system::kernel_state()->function_dispatcher()->ExecuteTrap(ts,address,args,count);
            }catch(...){
                // ExecuteTrap normally restores PPCContext itself. Preserve
                // context on C++ unwinding too; cannot catch guest fatal exits.
                *ctx=saved;ctx->fpscr.restoreGuestBits(saved.fpscr.csr);
                rex::runtime::ThreadState::Bind(ts);
                throw;
            }
        }
};
}
CallbackResult dispatch_verified_callback(const CallbackContract& contract,
                                          const CallbackInvocation& invocation) noexcept {
    SdkCallbackBackend backend;
    return callback_gate.dispatch(contract,invocation,backend);
}
CloseDispatchResult close_verified_xhttp_pre_send(Word caller,Word handle,
                                                  const CallbackContract& contract) noexcept {
    SdkCallbackBackend backend;
    if(!binding||!backend.owns_current_thread())
        return {false,{0,Error::wrong_thread,0},{CallbackStatus::wrong_thread,0}};
    return close_verified_pre_send(*binding,caller,handle,contract,callback_gate,backend);
}

}
// No registration of SetCredentials, QueryAuthSchemes,
// XAUTH, licensing, or sign-in exports. Other original stubs remain unchanged.
#define XHTTP_EXPERIMENTAL_EXPORT(name,ordinal) \
    REX_HOOK_RAW(__imp__NetDll_XHttp##name) { rex_xhttp::sdk::call(ordinal,REX_CTX_NAME,base); } \
    REX_EXPORT_REGISTER(__imp__NetDll_XHttp##name)
XHTTP_EXPERIMENTAL_EXPORT(Startup,0xc9)
XHTTP_EXPERIMENTAL_EXPORT(Shutdown,0xca)
XHTTP_EXPERIMENTAL_EXPORT(Open,0xcb)
XHTTP_EXPERIMENTAL_EXPORT(CloseHandle,0xcc)
XHTTP_EXPERIMENTAL_EXPORT(Connect,0xcd)
XHTTP_EXPERIMENTAL_EXPORT(SetStatusCallback,0xce)
XHTTP_EXPERIMENTAL_EXPORT(OpenRequest,0xcf)
XHTTP_EXPERIMENTAL_EXPORT(SendRequest,0xd1)
XHTTP_EXPERIMENTAL_EXPORT(ReceiveResponse,0xd2)
XHTTP_EXPERIMENTAL_EXPORT(QueryHeaders,0xd3)
XHTTP_EXPERIMENTAL_EXPORT(ReadData,0xd4)
XHTTP_EXPERIMENTAL_EXPORT(WriteData,0xd5)
XHTTP_EXPERIMENTAL_EXPORT(QueryOption,0xd6)
XHTTP_EXPERIMENTAL_EXPORT(SetOption,0xd7)
XHTTP_EXPERIMENTAL_EXPORT(DoWork,0xd8)
XHTTP_EXPERIMENTAL_EXPORT(CrackUrl,0xdc)
#undef XHTTP_EXPERIMENTAL_EXPORT
