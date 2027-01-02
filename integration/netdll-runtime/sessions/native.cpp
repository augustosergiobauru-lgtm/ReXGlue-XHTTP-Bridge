// Linux-only host adapter for exercising the same TLS + session code without ReXGlue.
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/socket.h>
#include <stdexcept>
#include <cstdio>
static void require(bool ok,const char* label){if(!ok) throw std::runtime_error(label);}
static void pass(const char* label){std::puts(label);}
#include "transport.hpp"
struct LocalSocket {
    int fd=-1;
    LocalSocket(int port) {
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        addr.sin_port=htons(port);
        fd=socket(AF_INET,SOCK_STREAM,0);
        require(fd>=0,"socket");
        if(connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))!=0){
            close(fd); throw std::runtime_error("connect");
        }
    }
    ~LocalSocket(){close(fd);}
    void write(const uint8_t* data,size_t n){
        while(n){auto k=send(fd,data,n,MSG_NOSIGNAL);require(k>0,"send");data+=k;n-=k;}
    }
    size_t read(uint8_t* data,size_t n){
        auto k=recv(fd,data,std::min<size_t>(n,37),0);require(k>=0,"recv");return k;
    }
};
int main(int argc,char** argv) try {
    require(argc==4 && std::string(argv[3])=="--sessions","expected PORT CA --sessions");
    int port=std::stoi(argv[1]);
    require(port>0 && port<=65535,"port");
    session_flow([&](const std::string& request,int code){
        LocalSocket s(port);
        return verified_request(s,argv[2],request,code);
    });
    return 0;
} catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
