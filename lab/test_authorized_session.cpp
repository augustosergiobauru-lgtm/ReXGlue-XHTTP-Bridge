#include "xhttp_bridge.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace rex_xhttp;

static void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Memory final:GuestMemory {
    std::array<unsigned char,32768> data{};
    bool readable(Word a,std::size_t n)const noexcept override{
        return a>=0x100&&a<=data.size()&&n<=data.size()-a;
    }
    bool writable(Word a,std::size_t n)const noexcept override{return readable(a,n);}
    void read(Word a,void*out,std::size_t n)const override{
        require(readable(a,n),"invalid memory");std::memcpy(out,data.data()+a,n);
    }
    void write(Word a,const void*in,std::size_t n)override{
        require(writable(a,n),"invalid memory");std::memcpy(data.data()+a,in,n);
    }
    Word text(Word a,const std::string&s){write(a,s.c_str(),s.size()+1);return a;}
    void put(Word a,Word n){for(int k=3;k>=0;--k){data[a+k]=n&255;n>>=8;}}
    Word get(Word a){Word n=0;for(int k=0;k<4;++k)n=(n<<8)|data[a+k];return n;}
};
struct Reply{long http=0;std::string body;int tls_error=0;};
struct Client {
    Memory mem;
    Bridge bridge;
    Word ses=0,conn=0;
    Client(const Profile&p):bridge(p){
        auto u=rex_http::Runtime::parse_https_url(p.allowed_origin);
        ok(0xc9,{0,0});ses=ok(0xcb,{mem.text(0x100,"session-lab"),1,0,0,0});
        conn=ok(0xcd,{ses,mem.text(0x200,u.host),Word(std::stoul(u.port)),0});
    }
    Result call(Word ord,std::initializer_list<Word> args={}){
        Registers regs{};regs[3]=1;regs[12]=0xabcdef;
        unsigned i=4;for(auto a:args){require(i<11,"too many args");regs[i++]=a;}
        auto r=bridge.dispatch(ord,regs,mem);
        require(regs[3]==r.value&&regs[12]==0xabcdef,"register integrity");
        return r;
    }
    Word ok(Word o,std::initializer_list<Word>a={}){
        auto r=call(o,a);require(r.error==Error::none&&r.value,"bridge operation");return r.value;
    }
    Reply request(const std::string&method,const std::string&path,const std::string&token=""){
        Word r=ok(0xcf,{conn,mem.text(0x300,method),mem.text(0x400,path),0,0,0,0x800000});
        std::string headers=token.empty()?"":"Authorization: Bearer "+token+"\r\n";
        ok(0xd1,{r,headers.empty()?0:mem.text(0x800,headers),Word(headers.size()),0,0,0,0x1234});
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        for(;std::chrono::steady_clock::now()<until;){
            ok(0xd8,{ses,30});
            for(auto&e:bridge.take_completions()){
                if(e.request!=r)continue;
                require(e.callback_address==0&&e.context==0x1234,"unexpected guest callback");
                if(e.status.state==rex_http::State::failed){
                    ok(0xcc,{r});return {e.status.http_status,"",e.status.transport_error};
                }
                require(e.status.state==rex_http::State::completed,"transport not complete");
                ok(0xd2,{r,0});mem.put(0x600,4);
                ok(0xd3,{r,0x20000013,0,0x610,0x600,0});
                require(mem.get(0x610)==e.status.http_status,"HTTP status changed");
                ok(0xd4,{r,0x2000,1024,0x620});
                std::string body(reinterpret_cast<char*>(mem.data.data()+0x2000),mem.get(0x620));
                ok(0xcc,{r});
                // No guest code runs; scrub the local synthetic header memory.
                std::fill(mem.data.begin()+0x800,mem.data.begin()+0x800+headers.size()+1,0);
                return {e.status.http_status,body,0};
            }
        }
        throw std::runtime_error("timeout");
    }
    void finish(){ok(0xca);}
};
static void pass(bool cond,const char* name){require(cond,name);std::cout<<"PASS "<<name<<"\n";}
int main(int argc,char**argv){
    try{
        require(argc==5,"arguments");
        std::ifstream creds(argv[4]);std::string owner,other,reader;
        require(bool(std::getline(creds,owner)&&std::getline(creds,other)&&std::getline(creds,reader)),"fixture credentials");
        Profile p;p.enabled=true;p.allowed_origin=argv[1];p.tls.ca_file=argv[2];
        p.tls.connect_timeout_ms=1000;p.tls.timeout_ms=2000;p.observe_transport=true;
        Client c(p);
        pass(c.request("POST","/v1/sessions").http==401,"missing credentials rejected");
        pass(c.request("POST","/v1/sessions",std::string(43,'A')).http==401,"invalid credentials rejected");
        pass(c.request("POST","/v1/sessions",reader).http==403,"read-only scope denied");
        auto created=c.request("POST","/v1/sessions",owner);
        pass(created.http==201&&created.body.size()==32&&created.body.find_first_not_of("0123456789abcdef")==std::string::npos,"authorized session created");
        auto path="/v1/sessions/"+created.body;
        auto active=c.request("GET",path,owner);
        pass(active.http==200&&active.body=="active","owner session allowed");
        pass(c.request("GET",path,other).http==404,"other identity cannot see session");
        pass(c.request("DELETE",path,reader).http==403,"read-only deletion denied");
        pass(c.request("DELETE",path,owner).http==204,"owner session revoked");
        pass(c.request("GET",path,owner).http==404,"revoked session unavailable");
        pass(c.request("GET","/v1/redirect",owner).http==302,"redirect not followed");
        auto parts=rex_http::Runtime::parse_https_url(p.allowed_origin);
        auto refused=c.call(0xcd,{c.ses,c.mem.text(0x200,"other.invalid"),Word(std::stoul(parts.port)),0});
        pass(refused.error==Error::unsupported&&!refused.value,"unapproved origin rejected");
        auto expire=c.request("POST","/v1/sessions",owner);
        require(expire.http==201,"expiry test setup");
        std::this_thread::sleep_for(std::chrono::milliseconds(3300));
        pass(c.request("GET","/v1/sessions/"+expire.body,owner).http==404,"expired session unavailable");
        c.finish();
        p.tls.ca_file=argv[3];Client bad(p);auto rejected=bad.request("POST","/v1/sessions",owner);
        pass(rejected.http==0&&rejected.tls_error==60,"untrusted TLS rejects connection");
        bad.finish();
        std::cout<<"ALL 13 AUTHORIZED LAB CHECKS PASSED\n";
        return 0;
    }catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
