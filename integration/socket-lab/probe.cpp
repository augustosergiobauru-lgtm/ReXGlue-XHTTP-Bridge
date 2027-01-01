#include <rex/net/guest_sockaddr.h>
#include <rex/net/socket.h>
#include <openssl/ssl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
using namespace rex::net;

static void check(bool yes,const char* what){if(!yes)throw std::runtime_error(what);}
static void pass(const char* what){std::cout<<"PASS "<<what<<'\n';}
struct Fd {
    int fd;
    explicit Fd(int n):fd(n){check(n>=0,"socket creation failed");}
    ~Fd(){if(fd>=0)socket_close(fd);}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
};
struct BsdShape {uint8_t sin_len,sin_family;uint16_t sin_port;uint32_t sin_addr;uint8_t pad[8];};
static_assert(sizeof(BsdShape)==16);
constexpr uint32_t loopback=0x7f000001;

static void ready(int fd,bool write){
    check(fd>=0&&fd<FD_SETSIZE,"invalid select descriptor");
    fd_set set;FD_ZERO(&set);FD_SET(fd,&set);timeval timeout{2,0};
    const int n=select(HighestPlusOne(0,fd),write?nullptr:&set,write?&set:nullptr,nullptr,&timeout);
    check(n==1&&FD_ISSET(fd,&set),"socket readiness timeout");
}
static uint16_t bind_local(int fd){
    auto addr=NativeIn<sockaddr_in>(0,loopback);
    check(bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==0,"bind loopback");
    socklen_t n=sizeof(addr);
    check(getsockname(fd,reinterpret_cast<sockaddr*>(&addr),&n)==0,"getsockname");
    check(AddressOf(addr)==loopback&&PortOf(addr)!=0,"wrong local endpoint");
    return PortOf(addr);
}
static void connect_local(int fd,uint16_t port){
    auto a=NativeIn<sockaddr_in>(port,loopback);
    check(connect(fd,reinterpret_cast<sockaddr*>(&a),sizeof(a))==0,"blocking connect");
}
static void tcp(){
    check(socket_service_start(),"SDK host socket service");
    auto bsd=NativeIn<BsdShape>(0x1234,loopback);
    check(bsd.sin_len==16&&bsd.sin_family==2&&PortOf(bsd)==0x1234&&AddressOf(bsd)==loopback,"BSD layout");
    char payload[14];SaDataFromNativeIn(bsd,payload);
    auto host=NativeInFromSaData<sockaddr_in>(payload);
    check(host.sin_family==AF_INET&&PortOf(host)==0x1234&&AddressOf(host)==loopback,"address conversion");
    pass("real SDK guest/native IPv4 and BSD address layout");

    Fd listener(socket(AF_INET,SOCK_STREAM,0));auto port=bind_local(listener.fd);
    check(listen(listener.fd,1)==0,"listen");
    Fd client(socket(AF_INET,SOCK_STREAM,0));
    check(socket_set_nonblocking(client.fd,true)==0,"nonblocking");
    auto a=NativeIn<sockaddr_in>(port,loopback);
    int ret=connect(client.fd,reinterpret_cast<sockaddr*>(&a),sizeof(a));
    if(ret<0)check(last_error_wsa()==10036,"pending connect error translation");
    ready(client.fd,true);
    int soerr=-1;socklen_t n=sizeof(soerr);
    check(getsockopt(client.fd,SOL_SOCKET,SO_ERROR,&soerr,&n)==0&&soerr==0,"connect completion");
    ready(listener.fd,false);Fd peer(accept(listener.fd,nullptr,nullptr));
    pass("real nonblocking TCP connect and select completion");

    char small[8]{};
    check(recv(client.fd,small,sizeof(small),0)==-1&&last_error_wsa()==10035,"expected would-block");
    check(socket_bytes_waiting(client.fd)==0,"no pending bytes");
    pass("nonblocking recv and Winsock would-block error");

    check(send(peer.fd,"abc",3,0)==3,"send abc");ready(client.fd,false);
    check(socket_bytes_waiting(client.fd)>=3,"FIONREAD");
    check(recv(client.fd,small,2,0)==2&&std::string(small,2)=="ab","first partial read");
    check(socket_bytes_waiting(client.fd)>=1,"remaining byte");
    check(recv(client.fd,small,1,0)==1&&small[0]=='c',"second partial read");
    check(send(client.fd,"xyz",3,0)==3,"return send");
    ready(peer.fd,false);
    check(recv(peer.fd,small,3,MSG_WAITALL)==3&&std::string(small,3)=="xyz","return bytes");
    pass("TCP bidirectional transfer, partial reads and FIONREAD");
    check(shutdown(peer.fd,SHUT_WR)==0,"shutdown");ready(client.fd,false);
    check(recv(client.fd,small,sizeof(small),0)==0,"EOF");
    pass("orderly peer shutdown and EOF");

    Fd no_listener(socket(AF_INET,SOCK_STREAM,0));auto closed_port=bind_local(no_listener.fd);
    Fd reject(socket(AF_INET,SOCK_STREAM,0));check(socket_set_nonblocking(reject.fd,true)==0,"refusal setup");
    a=NativeIn<sockaddr_in>(closed_port,loopback);
    ret=connect(reject.fd,reinterpret_cast<sockaddr*>(&a),sizeof(a));
    check(ret<0,"unexpected connect to non-listening endpoint");
    if(errno==EINPROGRESS){
        ready(reject.fd,true);soerr=0;n=sizeof(soerr);
        check(getsockopt(reject.fd,SOL_SOCKET,SO_ERROR,&soerr,&n)==0&&soerr==ECONNREFUSED,"actual connection refusal");
        errno=soerr;
    }
    check(last_error_wsa()==10061,"connection refused mapping");
    pass("real refused connection and Winsock error mapping");
    errno=0;check(socket_set_nonblocking(-1,true)==-1&&last_error_wsa()==10038,"bad descriptor");
    pass("invalid descriptor fails closed");
}

static void tls(uint16_t port,const char* ca,const char* name,bool expected){
    using Ctx=std::unique_ptr<SSL_CTX,decltype(&SSL_CTX_free)>;
    using Tls=std::unique_ptr<SSL,decltype(&SSL_free)>;
    Ctx ctx(SSL_CTX_new(TLS_client_method()),SSL_CTX_free);
    check(bool(ctx),"TLS context");
    check(SSL_CTX_set_min_proto_version(ctx.get(),TLS1_2_VERSION)==1,"TLS minimum");
    SSL_CTX_set_verify(ctx.get(),SSL_VERIFY_PEER,nullptr);
    check(SSL_CTX_load_verify_locations(ctx.get(),ca,nullptr)==1,"local CA loading");
    Fd client(socket(AF_INET,SOCK_STREAM,0));
    timeval t{2,0};
    check(setsockopt(client.fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof(t))==0&&setsockopt(client.fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof(t))==0,"TLS timeouts");
    connect_local(client.fd,port);
    Tls ssl(SSL_new(ctx.get()),SSL_free);check(bool(ssl),"TLS session");
    check(SSL_set_fd(ssl.get(),client.fd)==1&&SSL_set1_host(ssl.get(),name)==1&&SSL_set_tlsext_host_name(ssl.get(),name)==1,"TLS endpoint verification");
    const int rc=SSL_connect(ssl.get());
    if(!expected){check(rc!=1&&SSL_get_verify_result(ssl.get())!=X509_V_OK,"untrusted TLS accepted");return;}
    check(rc==1&&SSL_get_verify_result(ssl.get())==X509_V_OK,"valid TLS rejected");
    const std::string req="GET /health HTTP/1.0\r\nHost: localhost\r\n\r\n";
    check(SSL_write(ssl.get(),req.data(),int(req.size()))==int(req.size()),"TLS send");
    std::string response;char buf[256];
    while(response.size()<4096){const int n=SSL_read(ssl.get(),buf,sizeof(buf));if(n<=0)break;response.append(buf,n);if(response.find("SOCKET-LAB-OK")!=std::string::npos)break;}
    check(response.find("200 OK")!=std::string::npos&&response.find("SOCKET-LAB-OK")!=std::string::npos,"TLS response");
    SSL_shutdown(ssl.get());
}
int main(int argc,char** argv){
    try{
        tcp();
        check(argc==4,"TLS fixture arguments");
        auto port=std::stoul(argv[1]);check(port>0&&port<=65535,"fixture port");
        tls(uint16_t(port),argv[2],"localhost",true);pass("TLS over translated TCP socket with real peer and hostname validation");
        tls(uint16_t(port),argv[3],"localhost",false);pass("untrusted certificate rejected");
        tls(uint16_t(port),argv[2],"wrong.invalid",false);pass("wrong hostname rejected");
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
