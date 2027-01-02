// standalone diagnostic of public SDK guest exports: no game code, no game protocol.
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
#include <poll.h>
#include <unistd.h>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <atomic>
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
static constexpr char ping[]="RUNTIME?";
static constexpr char pong[]="RUNTIME!";
static void require(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
static void pass(const char* s){std::printf("PASS %s\n",s);std::fflush(stdout);}
struct Fd {int fd; ~Fd(){if(fd>=0)::close(fd);} };
static bool waitfd(int fd,short events,int ms){
    pollfd p{fd,events,0};return poll(&p,1,ms)>0 && (p.revents&(events|POLLHUP));
}
static bool transfer(int fd,void* buffer,size_t len,bool send_data){
    auto* b=static_cast<char*>(buffer);size_t pos=0;
    while(pos<len){
        if(!waitfd(fd,send_data?POLLOUT:POLLIN,4000))return false;
        ssize_t n=send_data?::send(fd,b+pos,len-pos,MSG_NOSIGNAL) : ::recv(fd,b+pos,len-pos,0);
        if(n<=0)return false;pos+=size_t(n);
    }
    return true;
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
    uint32_t select_read(uint32_t h){
        put(128,1);put(132,h);put(400,3);put(404,0);
        return call(__imp__NetDll_select,{1,0,block+128,0,0,block+400});
    }
};

int main(){
    try{
        rex::Runtime runtime(std::filesystem::path{});
        rex::RuntimeConfig cfg{};cfg.tool_mode=true;
        require(runtime.Setup(std::move(cfg))==0,"runtime setup");
        pass("actual public runtime tool mode, no guest image");
        // Server is a private ephemeral loopback endpoint.
        Fd listener{::socket(AF_INET,SOCK_STREAM,0)};
        require(listener.fd>=0,"listener");
        sockaddr_in sa{};sa.sin_family=AF_INET;sa.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        require(::bind(listener.fd,reinterpret_cast<sockaddr*>(&sa),sizeof(sa))==0 && ::listen(listener.fd,1)==0,"bind/listen");
        socklen_t sa_len=sizeof(sa);require(::getsockname(listener.fd,reinterpret_cast<sockaddr*>(&sa),&sa_len)==0,"ephemeral port");
        std::atomic<bool> server_ok=false;
        std::jthread server([&]{
            if(!waitfd(listener.fd,POLLIN,8000)) return;
            Fd peer{::accept(listener.fd,nullptr,nullptr)};if(peer.fd<0)return;
            char buffer[8]{};char response[8];std::memcpy(response,pong,8);
            if(!transfer(peer.fd,buffer,8,false)||std::memcmp(buffer,ping,8))return;
            if(!transfer(peer.fd,response,8,true))return;
            ::shutdown(peer.fd,SHUT_WR);server_ok=true;
        });
        std::atomic<bool> client_ok=false;
        // Real XHostThread provides guest TLS/error state and allocated guest memory.
        rex::system::object_ref<rex::system::XHostThread> worker(new rex::system::XHostThread(runtime.kernel_state(),128*1024,0,[&]{
            uint32_t handle=invalid;
            try{
                Guest g(runtime);
                require(g.call(__imp__NetDll_WSAStartup,{1,0x202,0})==0,"WSAStartup");
                require(g.call(__imp__NetDll_XNetStartup,{1,0})==0,"XNetStartup");
                pass("startup exports (bookkeeping only; not authentication)");
                // Respect and verify the runtime default. Enable only this isolated lab process.
                using namespace rex::kernel::xam;
                require(!REXCVAR_GET(guest_network),"network unexpectedly enabled");
                require(g.call(__imp__NetDll_socket,{1,2,1,6})==invalid && g.error()==10050,"default deny");
                pass("default guest network gate remains closed");
                struct ScopedLabNetwork {
                    ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,true);}
                    ~ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,false);}
                } enable_only_for_loopback;
                handle=g.call(__imp__NetDll_socket,{1,2,1,6});
                require(handle!=invalid && handle!=0,"guest socket");
                pass("socket export returns real guest handle");
                // Guest sockaddr bytes are big-endian; port is from our own listener.
                g.bytes[1]=2;std::memcpy(g.bytes+2,&sa.sin_port,2);std::memcpy(g.bytes+4,&sa.sin_addr.s_addr,4);
                require(g.call(__imp__NetDll_connect,{1,handle,g.block,16})==0,"connect export");
                pass("connect export (loopback)");
                g.put(64,1);
                require(g.call(__imp__NetDll_ioctlsocket,{1,handle,0x8004667e,g.block+64})==0,"nonblocking");
                require(g.call(__imp__NetDll_recv,{1,handle,g.block+512,1,0})==invalid && g.error()==10035,"would block");
                pass("guest ioctlsocket and thread-local WSAGetLastError");
                std::memcpy(g.bytes+512,ping,8);
                require(g.call(__imp__NetDll_send,{1,handle,g.block+512,8,0})==8,"send");
                pass("send export reads guest memory");
                size_t total=0;
                while(total<8){
                    require(g.select_read(handle)==1 && g.get(128)==1 && g.get(132)==handle,"select readable/handle");
                    auto n=g.call(__imp__NetDll_recv,{1,handle,g.block+600+uint32_t(total),uint32_t(8-total),0});
                    require(n>0&&n<=8-total,"recv");
                    total+=n;
                }
                require(std::memcmp(g.bytes+600,pong,8)==0,"response mismatch");
                pass("select and recv exports write guest memory");
                require(g.select_read(handle)==1 && g.call(__imp__NetDll_recv,{1,handle,g.block+700,1,0})==0,"EOF");
                require(g.call(__imp__NetDll_closesocket,{1,handle})==0,"close");
                require(g.call(__imp__NetDll_recv,{1,handle,g.block+700,1,0})==invalid && g.error()==10038,"closed handle");
                pass("EOF, close, and invalid-handle error");
                handle=invalid;client_ok=true;
            }catch(const std::exception& e){
                std::fprintf(stderr,"FAIL guest: %s\n",e.what());
                if(handle!=invalid){
                    Guest g(runtime);g.call(__imp__NetDll_closesocket,{1,handle});
                }
            }
            return client_ok?0:1;
        }));
        require(worker->Create()==0,"XHostThread creation");
        if(rex::thread::Wait(worker->thread(),false,20s)!=rex::thread::WaitResult::kSuccess){
            std::fprintf(stderr,"FAIL worker deadline\n");std::fflush(stderr);std::_Exit(1);
        }
        server.join();
        require(client_ok && server_ok,"loopback peer or guest verification failed");
        worker.reset();
        runtime.Shutdown();
        pass("standalone NetDll export runtime test completed");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
}
