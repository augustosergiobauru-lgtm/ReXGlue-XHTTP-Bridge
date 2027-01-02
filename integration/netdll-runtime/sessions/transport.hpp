#pragma once
#include <chrono>
#include <memory>
#include <string>
#include <openssl/ssl.h>
#include "flow.hpp"
using namespace std::chrono_literals;
template<class Socket> struct Tls {
    std::unique_ptr<SSL_CTX,decltype(&SSL_CTX_free)> ctx{SSL_CTX_new(TLS_client_method()),SSL_CTX_free};
    std::unique_ptr<SSL,decltype(&SSL_free)> ssl{nullptr,SSL_free};
    Socket& socket;
    std::chrono::steady_clock::time_point deadline=std::chrono::steady_clock::now()+10s;
    Tls(Socket& s,const char* ca,const char* host):socket(s){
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
    std::string exchange(const std::string& request,int expected){
        std::string body;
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
                if(complete_response(response,expected,body))return body;
            }else{
                require(e==SSL_ERROR_WANT_READ||e==SSL_ERROR_WANT_WRITE,"TLS response read");
                if(e==SSL_ERROR_WANT_READ)feed();
            }
        }
        throw std::runtime_error("incomplete response");
    }
};


template<class Socket>
std::string verified_request(Socket& s,const char* ca,const std::string& request,int expected){
    Tls t(s,ca,"localhost");
    require(t.handshake()==1 && SSL_get_verify_result(t.ssl.get())==X509_V_OK &&
            SSL_get0_peer_certificate(t.ssl.get())!=nullptr,"peer verification");
    return t.exchange(request,expected);
}
