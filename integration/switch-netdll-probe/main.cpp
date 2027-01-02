// standalone diagnostic of public SDK guest exports: no game code, no game protocol.
#include <switch.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>
#include <rex/system/xmemory.h>
#include <rex/runtime.h>
#include <rex/system/xthread.h>
#include <rex/system/xsocket.h>
#include <rex/cvar.h>
#include <rex/thread.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <array>
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <atomic>
#include <mutex>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <thread>
#include <cstdint>
#include <cerrno>

namespace rex::kernel::xam { REXCVAR_DECLARE(bool,guest_network); }
extern "C" {
REX_FUNC(__imp__NetDll_WSAStartup);
REX_FUNC(__imp__NetDll_XNetStartup);
REX_FUNC(__imp__NetDll_socket);
REX_FUNC(__imp__NetDll_connect);
REX_FUNC(__imp__NetDll_select);
REX_FUNC(__imp__NetDll_send);
REX_FUNC(__imp__NetDll_recv);
REX_FUNC(__imp__NetDll_ioctlsocket);
REX_FUNC(__imp__NetDll_WSAGetLastError);
REX_FUNC(__imp__NetDll_closesocket);
}


using namespace std::chrono_literals;
static constexpr uint32_t invalid=0xffffffffu;
static constexpr uint16_t port=28616;
static FILE* evidence=nullptr;
static std::mutex console_lock;
static void refresh(){std::lock_guard<std::mutex> lock(console_lock);consoleUpdate(nullptr);}
static void line(const char* s){
    std::lock_guard<std::mutex> lock(console_lock);
    std::printf("%s\n",s);std::fflush(stdout);
    if(evidence){std::fprintf(evidence,"%s\n",s);std::fflush(evidence);}
}
static void require(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
static void pass(const char* s){char msg[180];std::snprintf(msg,sizeof(msg),"PASS %s",s);line(msg);}
static bool valid_ip(in_addr ip){
    uint32_t x=ntohl(ip.s_addr);
    return (x>>24)==10 || (x>>20)==0xac1 || (x>>16)==0xc0a8 || (x>>24)==127;
}
static bool config(in_addr& ip){
    const char* paths[]={"sdmc:/switch/ReXGlue-NetDll-Probe/server.txt",
                        "sdmc:/switch/ReXGlue-Socket-Probe/server.txt"};
    for(auto path:paths){
        FILE* f=std::fopen(path,"r");if(!f)continue;
        char buf[64]{};
        bool ok=std::fgets(buf,sizeof(buf),f)!=nullptr;
        std::fclose(f);
        if(ok){buf[std::strcspn(buf,"\r\n")]=0;ok=inet_pton(AF_INET,buf,&ip)==1&&valid_ip(ip);}
        if(ok)return true;
    }
    return false;
}
struct Guest {
    rex::Runtime& runtime;
    PPCContext& ctx;
    uint32_t block;
    uint8_t* bytes;
    Guest(rex::Runtime& r):runtime(r),ctx(*rex::system::XThread::GetCurrentThread()->thread_state()->context()),
      block(r.memory()->SystemHeapAlloc(1024)),bytes(block?r.virtual_membase()+block:nullptr){
        require(block!=0,"guest buffer alloc");std::memset(bytes,0,1024);
    }
    ~Guest(){runtime.memory()->SystemHeapFree(block);}
    using Fn=void(*)(PPCContext&,uint8_t*);
    uint32_t call(Fn fn,std::initializer_list<uint32_t> args){
        std::array<uint32_t,8> a{};require(args.size()<=a.size(),"too many args");
        std::copy(args.begin(),args.end(),a.begin());
        ctx.r3.u64=a[0];ctx.r4.u64=a[1];ctx.r5.u64=a[2];ctx.r6.u64=a[3];
        ctx.r7.u64=a[4];ctx.r8.u64=a[5];ctx.r9.u64=a[6];ctx.r10.u64=a[7];
        fn(ctx,runtime.virtual_membase());return ctx.r3.u32;
    }
    void put(unsigned off,uint32_t v){bytes[off]=uint8_t(v>>24);bytes[off+1]=uint8_t(v>>16);bytes[off+2]=uint8_t(v>>8);bytes[off+3]=uint8_t(v);}
    uint32_t get(unsigned off){return uint32_t(bytes[off])<<24|uint32_t(bytes[off+1])<<16|uint32_t(bytes[off+2])<<8|bytes[off+3];}
    uint32_t error(){return call(__imp__NetDll_WSAGetLastError,{});}
    uint32_t select_ready(uint32_t h,bool write=false){
        put(128,1);put(132,h);put(400,3);put(404,0);
        return call(__imp__NetDll_select,{1,0,write?0u:block+128,write?block+128:0u,0,block+400});
    }
};

static bool run_test(in_addr ip){
    rex::Runtime runtime(std::filesystem::path{});
    rex::RuntimeConfig cfg{};cfg.tool_mode=true;
    line("Initializing runtime (no title image)");refresh();
    require(runtime.Setup(std::move(cfg))==0,"runtime setup");
    pass("public runtime initialized");refresh();
    std::atomic<bool> client_ok=false;
    rex::system::object_ref<rex::system::XHostThread> worker(new rex::system::XHostThread(runtime.kernel_state(),128*1024,0,[&]{
        uint32_t handle=invalid;
        try{
            Guest g(runtime);
            require(g.call(__imp__NetDll_WSAStartup,{1,0x202,0})==0,"WSAStartup");
            require(g.call(__imp__NetDll_XNetStartup,{1,0})==0,"XNetStartup");
            pass("WSAStartup and XNetStartup bookkeeping");
            using namespace rex::kernel::xam;
            require(!REXCVAR_GET(guest_network),"network unexpectedly enabled");
            require(g.call(__imp__NetDll_socket,{1,2,1,6})==invalid&&g.error()==10050,"default deny");
            pass("default guest network gate");
            struct ScopedLabNetwork{
                ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,true);}
                ~ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,false);}
            } isolated_lab_only;
            handle=g.call(__imp__NetDll_socket,{1,2,1,6});
            require(handle!=invalid&&handle!=0,"guest socket");
            pass("socket guest handle");
            g.put(64,1);
            require(g.call(__imp__NetDll_ioctlsocket,{1,handle,0x8004667e,g.block+64})==0,"FIONBIO");
            g.bytes[1]=2;uint16_t netport=htons(port);
            std::memcpy(g.bytes+2,&netport,2);std::memcpy(g.bytes+4,&ip.s_addr,4);
            auto connect=g.call(__imp__NetDll_connect,{1,handle,g.block,16});
            if(connect!=0){
                require(g.error()==10035,"connect error");
                require(g.select_ready(handle,true)==1&&g.get(128)==1&&g.get(132)==handle,"connect readiness");
            }
            pass("connect and select readiness (peer response pending)");
            require(g.call(__imp__NetDll_recv,{1,handle,g.block+512,1,0})==invalid&&g.error()==10035,"would block");
            pass("nonblocking and guest last error");
            uint8_t ping[16]{'R','E','X','N','E','T','1','?'};
            uint64_t nonce=armGetSystemTick();
            for(unsigned i=0;i<8;i++)ping[8+i]=uint8_t(nonce>>(56-i*8));
            std::memcpy(g.bytes+512,ping,16);
            unsigned sent=0;
            while(sent<16){
                require(g.select_ready(handle,true)==1,"send readiness");
                unsigned n=g.call(__imp__NetDll_send,{1,handle,g.block+512+sent,16-sent,0});
                require(n>0&&n<=16-sent,"send");sent+=n;
            }
            pass("send from guest memory");
            unsigned total=0;
            while(total<16){
                require(g.select_ready(handle)==1&&g.get(128)==1&&g.get(132)==handle,"readable guest set");
                auto n=g.call(__imp__NetDll_recv,{1,handle,g.block+600+total,std::min(3u,16-total),0});
                require(n>0&&n<=std::min(3u,16-total),"recv");total+=n;
            }
            require(std::memcmp(g.bytes+600,"REXNET1!",8)==0&&std::memcmp(g.bytes+608,ping+8,8)==0,"response nonce");
            pass("select + partial recv into guest memory + exact nonce");
            char proof[64];std::snprintf(proof,sizeof(proof),"NONCE=%016llx",(unsigned long long)nonce);line(proof);
            require(g.select_ready(handle)==1&&g.call(__imp__NetDll_recv,{1,handle,g.block+700,1,0})==0,"EOF");
            require(g.call(__imp__NetDll_closesocket,{1,handle})==0,"close");
            require(g.call(__imp__NetDll_recv,{1,handle,g.block+700,1,0})==invalid&&g.error()==10038,"stale handle");
            handle=invalid;
            pass("EOF, close and stale handle error");
            client_ok=true;
        }catch(const std::exception& e){
            char msg[180];std::snprintf(msg,sizeof(msg),"FAIL guest: %s",e.what());line(msg);
            if(handle!=invalid){Guest g(runtime);g.call(__imp__NetDll_closesocket,{1,handle});}
        }
        return client_ok?0:1;
    }));
    require(worker->Create()==0,"XHostThread creation");
    // Poll completion with real SDK host thread; bounded wall-clock deadline.
    const auto until=std::chrono::steady_clock::now()+45s;
    while(true){
        auto status=rex::thread::Wait(worker->thread(),false,100ms);
        refresh();
        if(status==rex::thread::WaitResult::kSuccess)break;
        if(status!=rex::thread::WaitResult::kTimeout||std::chrono::steady_clock::now()>=until){
            line("RESULT: FAIL - worker deadline; use HOME to close app");refresh();
            // Do not destroy a runtime with a live worker or claim a normal exit.
            while(appletMainLoop()){refresh();svcSleepThread(16000000);}
            std::_Exit(1);
        }
    }
    require(client_ok,"guest test failed");
    worker.reset();
    line("NETWORK: PASS; shutting down runtime");refresh();
    runtime.Shutdown();
    pass("runtime shutdown");
    return true;
}

int main(){
    consoleInit(nullptr);
    evidence=std::fopen("sdmc:/switch/ReXGlue-NetDll-Probe/result.txt","w");
    line("ReXGlue NetDll Probe v1 - standalone");
    if(!evidence)line("WARNING: result file unavailable");
    PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    bool ok=false;
    try{
        in_addr ip{};
        require(config(ip),"missing private IPv4 in server.txt");
        line("Using existing private Termux server configuration.");
        ok=run_test(ip);
    }catch(const std::exception& e){
        char msg[180];std::snprintf(msg,sizeof(msg),"FAIL: %s",e.what());line(msg);
    }
    line(ok?"RESULT: PASS":"RESULT: FAIL");
    if(evidence){std::fclose(evidence);evidence=nullptr;}
    line("Foto do resultado; pressione + para sair.");refresh();
    while(appletMainLoop()){
        padUpdate(&pad);
        if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;
        refresh();svcSleepThread(16000000);
    }
    consoleExit(nullptr);return 0;
}
