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
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <memory>
#include <string>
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
static void require(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
static void pass(const char* s){std::printf("PASS %s\n",s);std::fflush(stdout);}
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

struct GuestSocket{
    Guest& g;uint32_t handle=invalid;
    GuestSocket(Guest& guest,uint16_t port):g(guest){
        handle=g.call(__imp__NetDll_socket,{1,2,1,6});
        require(handle!=invalid&&handle!=0,"guest socket");
        try{
            g.bytes[1]=2;
            uint16_t np=htons(port);uint32_t ip=htonl(INADDR_LOOPBACK);
            std::memcpy(g.bytes+2,&np,2);std::memcpy(g.bytes+4,&ip,4);
            require(g.call(__imp__NetDll_connect,{1,handle,g.block,16})==0,"guest connect");
            g.put(64,1);
            require(g.call(__imp__NetDll_ioctlsocket,{1,handle,0x8004667e,g.block+64})==0,"guest FIONBIO");
        }catch(...){g.call(__imp__NetDll_closesocket,{1,handle});handle=invalid;throw;}
    }
    ~GuestSocket(){if(handle!=invalid)g.call(__imp__NetDll_closesocket,{1,handle});}
    void write(const uint8_t* data,size_t n){
        size_t sent=0;
        while(sent<n){
            require(g.select_ready(handle,true)==1,"TLS write readiness");
            uint32_t size=uint32_t(std::min<size_t>(n-sent,256));
            std::memcpy(g.bytes+512,data+sent,size);
            uint32_t r=g.call(__imp__NetDll_send,{1,handle,g.block+512,size,0});
            require(r>0&&r<=size,"TLS ciphertext send");sent+=r;
        }
    }
    size_t read(uint8_t* data,size_t cap){
        require(g.select_ready(handle)==1,"TLS read readiness");
        uint32_t size=uint32_t(std::min<size_t>(cap,256));
        uint32_t r=g.call(__imp__NetDll_recv,{1,handle,g.block+512,size,0});
        require(r<=size,"TLS ciphertext receive");
        std::memcpy(data,g.bytes+512,r);return r;
    }
};

struct Tls {
    std::unique_ptr<SSL_CTX,decltype(&SSL_CTX_free)> ctx{SSL_CTX_new(TLS_client_method()),SSL_CTX_free};
    std::unique_ptr<SSL,decltype(&SSL_free)> ssl{nullptr,SSL_free};
    GuestSocket& socket;
    std::chrono::steady_clock::time_point deadline=std::chrono::steady_clock::now()+10s;
    Tls(GuestSocket& s,const char* ca,const char* host):socket(s){
        require(bool(ctx),"SSL_CTX");
        require(SSL_CTX_set_min_proto_version(ctx.get(),TLS1_2_VERSION)==1,"min TLS");
        SSL_CTX_set_verify(ctx.get(),SSL_VERIFY_PEER,nullptr);
        require(SSL_CTX_load_verify_locations(ctx.get(),ca,nullptr)==1,"explicit lab trust anchor");
        ssl.reset(SSL_new(ctx.get()));require(bool(ssl),"SSL");
        require(SSL_set1_host(ssl.get(),host)==1,"hostname check");
        require(SSL_set_tlsext_host_name(ssl.get(),host)==1,"SNI");
        BIO* rb=BIO_new(BIO_s_mem());BIO* wb=BIO_new(BIO_s_mem());
        if(!rb||!wb){BIO_free(rb);BIO_free(wb);throw std::runtime_error("BIO alloc");}
        SSL_set_bio(ssl.get(),rb,wb);SSL_set_connect_state(ssl.get());
    }
    void bound(){require(std::chrono::steady_clock::now()<deadline,"TLS deadline");}
    void flush(){
        uint8_t b[256];BIO* out=SSL_get_wbio(ssl.get());
        while(BIO_ctrl_pending(out)>0){bound();int n=BIO_read(out,b,sizeof(b));require(n>0,"BIO outgoing");socket.write(b,size_t(n));}
    }
    void feed(){
        bound();uint8_t b[256];size_t n=socket.read(b,sizeof(b));
        require(n>0,"unexpected TCP EOF");
        require(BIO_write(SSL_get_rbio(ssl.get()),b,int(n))==int(n),"BIO incoming");
    }
    int handshake(){
        for(;;){
            bound();int r=SSL_do_handshake(ssl.get());int e=SSL_get_error(ssl.get(),r);
            if(r==1){flush();return 1;}
            if(e!=SSL_ERROR_WANT_READ&&e!=SSL_ERROR_WANT_WRITE)return 0;
            flush();if(e==SSL_ERROR_WANT_READ)feed();
        }
    }
    void exchange(){
        const std::string request="GET /health HTTP/1.0\r\nHost: localhost\r\nConnection: close\r\n\r\n";
        for(;;){
            bound();int r=SSL_write(ssl.get(),request.data(),int(request.size()));int e=SSL_get_error(ssl.get(),r);
            flush();
            if(r==int(request.size()))break;
            require(e==SSL_ERROR_WANT_READ||e==SSL_ERROR_WANT_WRITE,"TLS write application bytes");
            if(e==SSL_ERROR_WANT_READ)feed();
        }
        std::string response;char b[512];
        while(response.size()<4096){
            bound();int r=SSL_read(ssl.get(),b,sizeof(b));int e=SSL_get_error(ssl.get(),r);
            flush();
            if(r>0){
                response.append(b,size_t(r));
                if(response.find("\r\n\r\n")!=std::string::npos&&response.ends_with("SOCKET-LAB-OK"))break;
            }else{
                require(e==SSL_ERROR_WANT_READ||e==SSL_ERROR_WANT_WRITE,"TLS response read");
                if(e==SSL_ERROR_WANT_READ)feed();
            }
        }
        require(response.starts_with("HTTP/1.0 200")&&response.ends_with("SOCKET-LAB-OK"),"HTTPS response mismatch");
    }
};

int main(int argc,char** argv){
    if(argc!=4){std::fprintf(stderr,"usage: netdll-tls PORT CA BAD_CA\n");return 1;}
    try{
        unsigned long n=std::stoul(argv[1]);require(n>0&&n<=65535,"port");
        rex::Runtime runtime(std::filesystem::path{});rex::RuntimeConfig cfg{};cfg.tool_mode=true;
        require(runtime.Setup(std::move(cfg))==0,"runtime setup");
        std::atomic<bool> ok=false;
        rex::system::object_ref<rex::system::XHostThread> worker(new rex::system::XHostThread(runtime.kernel_state(),128*1024,0,[&]{
            try{
                Guest g(runtime);
                using namespace rex::kernel::xam;
                require(!REXCVAR_GET(guest_network),"unexpected permission");
                require(g.call(__imp__NetDll_socket,{1,2,1,6})==invalid&&g.error()==10050,"default deny");
                pass("default guest network permission denied");
                struct ScopedLabNetwork{
                    ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,true);}
                    ~ScopedLabNetwork(){using namespace rex::kernel::xam;REXCVAR_SET(guest_network,false);}
                } loopback_lab_only;
                require(g.call(__imp__NetDll_WSAStartup,{1,0x202,0})==0,"WSA startup");
                {
                    GuestSocket s(g,uint16_t(n));Tls t(s,argv[2],"localhost");
                    require(t.handshake()==1&&SSL_get_verify_result(t.ssl.get())==X509_V_OK,"valid TLS");
                    X509* peer=SSL_get1_peer_certificate(t.ssl.get());
                    require(peer!=nullptr,"peer certificate absent");X509_free(peer);
                    t.exchange();pass("verified HTTPS response through actual NetDll send/recv/select exports");
                }
                {
                    GuestSocket s(g,uint16_t(n));Tls t(s,argv[2],"wrong.invalid");
                    require(t.handshake()==0&&SSL_get_verify_result(t.ssl.get())==X509_V_ERR_HOSTNAME_MISMATCH,"wrong host not rejected");
                    pass("wrong hostname rejected before application exchange");
                }
                {
                    GuestSocket s(g,uint16_t(n));Tls t(s,argv[3],"localhost");
                    require(t.handshake()==0&&SSL_get_verify_result(t.ssl.get())!=X509_V_OK,"untrusted certificate not rejected");
                    pass("untrusted certificate rejected before application exchange");
                }
                ok=true;
            }catch(const std::exception& e){std::fprintf(stderr,"FAIL TLS: %s\n",e.what());}
            return ok?0:1;
        }));
        require(worker->Create()==0,"thread");
        if(rex::thread::Wait(worker->thread(),false,30s)!=rex::thread::WaitResult::kSuccess){
            std::fprintf(stderr,"FAIL TLS test deadline\n");std::_Exit(1);
        }
        require(ok,"TLS probes failed");worker.reset();runtime.Shutdown();
        pass("TLS guest transport complete");return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
}
