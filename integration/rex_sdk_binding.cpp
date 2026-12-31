// Optional integration TU for the public ReXGlue SDK, not an original game.
#include "rex_sdk_binding.hpp"
#include "sdk_memory_adapter.hpp"
#include "last_error.hpp"
#include "rex_context_adapter.hpp"
#include <rex/hook.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <memory>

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
    Api api{*owner_memory};
    // The lease is destroyed before updating the thread's last error.
    Result result;
    {ScopedMemory<Api> memory(api);result=dispatch_rex_context(*binding,ordinal,ctx,memory);}
    // A real error is not replaced with a fabricated success; normal successful
    // calls leave the pre-existing thread-local LastError untouched.
    if(result.error!=Error::none)rex::system::XThread::SetLastError(last_error(result.error));
}
}
bool attach(Profile profile) noexcept {
    if(!profile.enabled||profile.completion_mask||binding)return false;
    auto* current=rex::system::XThread::Current();
    auto* ts=rex::runtime::ThreadState::Get();
    if(!current||!ts)return false;
    auto* ks=rex::system::kernel_state();
    if(!ks||!ks->memory())return false;
    try{
        binding=std::make_unique<Bridge>(std::move(profile));
        owner=current;thread_state=ts;owner_memory=ks->memory();return true;
    }catch(...){return false;}
}
void detach() noexcept {
    binding.reset();owner=nullptr;thread_state=nullptr;owner_memory=nullptr;
}
}
// No registration of SetStatusCallback, SetCredentials, QueryAuthSchemes,
// XAUTH, licensing, or sign-in exports. Other original stubs remain unchanged.
#define XHTTP_EXPERIMENTAL_EXPORT(name,ordinal) \
    REX_HOOK_RAW(__imp__NetDll_XHttp##name) { rex_xhttp::sdk::call(ordinal,REX_CTX_NAME,base); } \
    REX_EXPORT_REGISTER(__imp__NetDll_XHttp##name)
XHTTP_EXPERIMENTAL_EXPORT(Startup,0xc9)
XHTTP_EXPERIMENTAL_EXPORT(Shutdown,0xca)
XHTTP_EXPERIMENTAL_EXPORT(Open,0xcb)
XHTTP_EXPERIMENTAL_EXPORT(CloseHandle,0xcc)
XHTTP_EXPERIMENTAL_EXPORT(Connect,0xcd)
XHTTP_EXPERIMENTAL_EXPORT(OpenRequest,0xcf)
XHTTP_EXPERIMENTAL_EXPORT(SendRequest,0xd1)
XHTTP_EXPERIMENTAL_EXPORT(ReceiveResponse,0xd2)
XHTTP_EXPERIMENTAL_EXPORT(QueryHeaders,0xd3)
XHTTP_EXPERIMENTAL_EXPORT(ReadData,0xd4)
XHTTP_EXPERIMENTAL_EXPORT(DoWork,0xd8)
XHTTP_EXPERIMENTAL_EXPORT(CrackUrl,0xdc)
#undef XHTTP_EXPERIMENTAL_EXPORT
