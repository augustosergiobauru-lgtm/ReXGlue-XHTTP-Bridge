#pragma once
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <fstream>
#include "flow.hpp"
struct Channel {
    Guest& g;
    uint32_t h=invalid;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    mbedtls_x509_crt trust;
    Channel(Guest& guest):g(guest){
        mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&config);
        mbedtls_entropy_init(&entropy);mbedtls_ctr_drbg_init(&rng);mbedtls_x509_crt_init(&trust);
    }
    ~Channel(){
        if(h!=invalid)g.call(__imp__NetDll_closesocket,{1,h});
        mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&trust);mbedtls_ctr_drbg_free(&rng);mbedtls_entropy_free(&entropy);
    }
    static int send_data(void* arg,const unsigned char* buf,size_t len){
        auto& c=*static_cast<Channel*>(arg);
        if(c.g.select_ready(c.h,true)!=1)return MBEDTLS_ERR_SSL_TIMEOUT;
        uint32_t size=std::min<size_t>(len,256);
        std::memcpy(c.g.bytes+512,buf,size);
        auto n=c.g.call(__imp__NetDll_send,{1,c.h,c.g.block+512,size,0});
        return n>0&&n<=size?int(n):MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    static int receive(void* arg,unsigned char* buf,size_t len){
        auto& c=*static_cast<Channel*>(arg);
        if(c.g.select_ready(c.h)!=1)return MBEDTLS_ERR_SSL_TIMEOUT;
        uint32_t size=std::min<size_t>(len,256);
        auto n=c.g.call(__imp__NetDll_recv,{1,c.h,c.g.block+512,size,0});
        if(n>size)return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
        std::memcpy(buf,c.g.bytes+512,n);return int(n);
    }
    std::string exchange(in_addr ip,const std::string& pem,const std::string& req,int code){
        h=g.call(__imp__NetDll_socket,{1,2,1,6});
        require(h!=invalid && h,"socket");
        g.put(64,1);
        require(g.call(__imp__NetDll_ioctlsocket,{1,h,0x8004667e,g.block+64})==0,"nonblocking");
        std::memset(g.bytes,0,16);g.bytes[1]=2;uint16_t np=htons(port);
        std::memcpy(g.bytes+2,&np,2);std::memcpy(g.bytes+4,&ip.s_addr,4);
        if(g.call(__imp__NetDll_connect,{1,h,g.block,16})!=0)
            require(g.error()==10035 && g.select_ready(h,true)==1,"connect Termux");
        require(!mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,nullptr,0),"entropy");
        require(!mbedtls_x509_crt_parse(&trust,(const unsigned char*)pem.c_str(),pem.size()+1),"lab cert");
        require(!mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT),"TLS config");
        mbedtls_ssl_conf_min_version(&config,3,3);
        mbedtls_ssl_conf_rng(&config,mbedtls_ctr_drbg_random,&rng);
        mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&config,&trust,nullptr);
        require(!mbedtls_ssl_setup(&ssl,&config) && !mbedtls_ssl_set_hostname(&ssl,"sessions.test"),"TLS setup");
        mbedtls_ssl_set_bio(&ssl,this,send_data,receive,nullptr);
        int rc=mbedtls_ssl_handshake(&ssl);
        if(rc){char msg[96];std::snprintf(msg,sizeof(msg),"TLS error %d, verify %lu",rc,(unsigned long)mbedtls_ssl_get_verify_result(&ssl));line(msg);}
        require(rc==0 && !mbedtls_ssl_get_verify_result(&ssl),"check clock and lab certificate");
        size_t off=0;
        while(off<req.size()){
            int n=mbedtls_ssl_write(&ssl,(const unsigned char*)req.data()+off,req.size()-off);
            require(n>0,"TLS write");off+=n;
        }
        std::string data,body;
        while(data.size()<4096){
            unsigned char buf[512];
            int n=mbedtls_ssl_read(&ssl,buf,sizeof buf);
            require(n>0,"TLS read");data.append((const char*)buf,n);
            if(complete_response(data,code,body))return body;
        }
        throw std::runtime_error("incomplete response");
    }
};
