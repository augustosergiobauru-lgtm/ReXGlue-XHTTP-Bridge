#include <rex/hook.h>
#include "xhttp_bridge.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace rex_xhttp;
bool call_lab_status(std::uint32_t, std::uint32_t, std::uint32_t, std::uint8_t*);

// The only host-runtime shim is the SDK's diagnostic export census counter.
// The hook macro, argument translation and PPCContext come from public SDK.
namespace rex::syscount {
std::atomic<std::uint64_t>* ExportCounter(const char*) {
    static std::atomic<std::uint64_t> counter{0};
    return &counter;
}
}

namespace {
constexpr Word lab_tag=0x4c414231; // synthetic "LAB1" selector, not title metadata
void check(bool value,const char* label){if(!value)throw std::runtime_error(label);}
void pass(const char* label){std::cout<<"PASS "<<label<<'\n';}
struct Memory final:GuestMemory{
    std::array<std::uint8_t,4096> data{};
    bool readable(Word a,std::size_t n) const noexcept override{return a>=0x100&&a<=data.size()&&n<=data.size()-a;}
    bool writable(Word a,std::size_t n) const noexcept override{return readable(a,n);}
    void read(Word a,void* out,std::size_t n)const override{check(readable(a,n),"bad fixture read");std::memcpy(out,data.data()+a,n);}
    void write(Word a,const void* in,std::size_t n)override{check(writable(a,n),"bad fixture write");std::memcpy(data.data()+a,in,n);}
    Word text(Word a,const std::string& s){write(a,s.c_str(),s.size()+1);return a;}
    void put(Word a,Word v){std::uint8_t b[4]={std::uint8_t(v>>24),std::uint8_t(v>>16),std::uint8_t(v>>8),std::uint8_t(v)};write(a,b,4);}
    Word get(Word a)const{std::uint8_t b[4];read(a,b,4);return (Word(b[0])<<24)|(Word(b[1])<<16)|(Word(b[2])<<8)|b[3];}
};
struct Fixture{
    Memory mem;
    Bridge bridge;
    Word session=0, connection=0;
    explicit Fixture(Profile p):bridge(std::move(p)){}
    Result call(Word op,std::initializer_list<Word> args={}){
        Registers r{};r[3]=1;unsigned i=4;
        for(auto a:args){check(i<=10,"too many fixture args");r[i++]=a;}
        return bridge.dispatch(op,r,mem);
    }
    Word ok(Word op,std::initializer_list<Word> args={}){
        auto r=call(op,args);check(r.error==Error::none,"bridge rejected fixture");return r.value;
    }
    void start(const std::string& origin){
        auto p=rex_http::Runtime::parse_https_url(origin);
        check(ok(0xc9,{0,0})==1,"startup");
        session=ok(0xcb,{mem.text(0x100,"synthetic-client"),1,0,0,0});
        connection=ok(0xcd,{session,mem.text(0x200,p.host),Word(std::stoul(p.port)),0});
        check(session&&connection,"session/connection");
    }
    Word request(const char* path){
        auto h=ok(0xcf,{connection,mem.text(0x300,"GET"),mem.text(0x400,path),0,0,0,0x00800000});
        check(h&&ok(0xd1,{h,0,0,0,0,0,0})==1,"send");
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(std::chrono::steady_clock::now()<until){
            ok(0xd8,{session,25});
            auto batch=bridge.take_network_observations();
            check(!batch.overflow,"observation overflow");
            for(const auto& e:batch.events)if(e.request==h&&(e.kind==ObservationKind::transport_complete||e.kind==ObservationKind::transport_error)){
                if(e.status.state==rex_http::State::completed)
                    check(ok(0xd2,{h,0})==1,"receive");
                return h;
            }
        }
        throw std::runtime_error("transfer timeout");
    }
};
thread_local Fixture* bound=nullptr;
// Local lab-only scalar signature. No guessed game symbol or native ABI.
// The real bridge supplies the status; invalid requests yield zero.
Word lab_status_impl(Word handle,Word tag){
    if(!bound||tag!=lab_tag)return 0;
    try{
        auto& f=*bound;
        f.mem.put(0x600,4);
        auto result=f.call(0xd3,{handle,0x20000013,0,0x610,0x600,0});
        if(result.error!=Error::none||result.value!=1||f.mem.get(0x600)!=4)return 0;
        return f.mem.get(0x610);
    }catch(...){return 0;}
}
}
REX_HOOK(rex_lab_client_status,lab_status_impl)
int main(int argc,char** argv){
    try{
        check(argc==4,"fixture args");
        Profile p;p.enabled=true;p.allowed_origin=argv[1];p.tls.ca_file=argv[2];
        p.tls.connect_timeout_ms=1000;p.tls.timeout_ms=2500;p.observe_transport=true;
        Fixture f(p);
        check(call_lab_status(1,lab_tag,0,f.mem.data.data()),"disabled direct hook");
        pass("documented typed direct hook disabled by default");
        f.start(p.allowed_origin);bound=&f;
        for(const auto& item:std::array<std::pair<const char*,Word>,4>{{{"/ok",200},{"/denied",401},{"/forbidden",403},{"/redirect",302}}}){
            Word h=f.request(item.first);
            check(call_lab_status(h,lab_tag,item.second,f.mem.data.data()),"direct hook HTTP status");
            check(call_lab_status(h,0,0,f.mem.data.data()),"wrong synthetic tag");
            f.ok(0xcc,{h});
            check(call_lab_status(h,lab_tag,0,f.mem.data.data()),"closed handle");
        }
        pass("real HTTPS statuses 200/401/403/302 through actual SDK REX_HOOK");
        pass("typed argument and non-return register checks; invalid tag and stale handle rejected");
        bound=nullptr;
        auto bad=p;bad.tls.ca_file=argv[3];Fixture rejected(bad);rejected.start(bad.allowed_origin);bound=&rejected;
        Word h=rejected.request("/ok");
        check(call_lab_status(h,lab_tag,0,rejected.mem.data.data()),"untrusted TLS must not yield HTTP status");
        bound=nullptr;
        pass("untrusted certificate cannot yield a synthetic success");
        return 0;
    }catch(const std::exception& e){bound=nullptr;std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
