#include "xhttp_bridge.hpp"
#include "rex_context_adapter.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <thread>
#include <chrono>
#include <stdexcept>
#include <atomic>
using namespace rex_xhttp;
struct Memory final:GuestMemory {
    std::array<unsigned char,65536> data{};
    bool readable(Word a,std::size_t n)const noexcept override{return a>=0x100&&a<=data.size()&&n<=data.size()-a;}
    bool writable(Word a,std::size_t n)const noexcept override{return readable(a,n);}
    bool executable(Word a)const noexcept override{return a==0x8000||a==0x8004;}
    void read(Word a,void* out,std::size_t n)const override {assert(readable(a,n));std::memcpy(out,data.data()+a,n);}
    void write(Word a,const void* in,std::size_t n)override{assert(writable(a,n));std::memcpy(data.data()+a,in,n);}
    Word text(Word a,const std::string& s){write(a,s.c_str(),s.size()+1);return a;}
    Word get(Word a){Word r=0;for(int i=0;i<4;++i)r=(r<<8)|data[a+i];return r;}
    void put(Word a,Word v){for(int i=3;i>=0;--i){data[a+i]=v&255;v>>=8;}}
};
void pass(const char* name){std::cout<<"PASS "<<name<<'\n';}
struct Fixture {
    Memory mem;
    Bridge bridge;
    Word ses=0,conn=0;
    explicit Fixture(Profile p):bridge(std::move(p)){}
    Result call(Word ord,std::initializer_list<Word> args={}){
        Registers r{};r[1]=0x12345678ull;r[12]=0x1234abcdull;r[3]=1;
        unsigned pos=4;for(auto x:args){assert(pos<=10);r[pos++]=x;}
        auto result=bridge.dispatch(ord,r,mem);
        assert(r[3]==result.value&&r[1]==0x12345678ull&&r[12]==0x1234abcdull);
        return result;
    }
    Word ok(Word ord,std::initializer_list<Word> args={}){auto r=call(ord,args);assert(r.error==Error::none);return r.value;}
    void fail(Word ord,Error e,std::initializer_list<Word> args={}){auto r=call(ord,args);assert(r.error==e&&r.value==0);}
    void init(const std::string& host,Word port){
        assert(ok(0xc9,{0,0})==1);
        ses=ok(0xcb,{mem.text(0x100,"fixture-client"),1,0,0,0});assert(ses);
        conn=ok(0xcd,{ses,mem.text(0x200,host),port,0});assert(conn);
    }
    Word req(const std::string& method,const std::string& path){
        return ok(0xcf,{conn,mem.text(0x300,method),mem.text(0x400,path),0,0,0,0x00800000});
    }
    void send(Word h,Word header=0,Word size=0,Word body=0,Word len=0,Word context=0){
        assert(ok(0xd1,{h,header,size,body,len,len,context})==1);
    }
    Completion wait(Word id) {
        auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(std::chrono::steady_clock::now()<end){
            ok(0xd8,{ses,30});
            auto events=bridge.take_completions();
            for(const auto& event:events)if(event.request==id)return event;
        }
        throw std::runtime_error("completion timeout");
    }
    Word status(Word id){
        mem.put(0x600,4);ok(0xd3,{id,0x20000013,0,0x610,0x600,0});
        assert(mem.get(0x600)==4);return mem.get(0x610);
    }
};
int main(int argc,char**argv){
    assert(argc==4);
    Profile p;p.enabled=true;p.allowed_origin=argv[1];p.tls.ca_file=argv[2];p.tls.connect_timeout_ms=1000;p.tls.timeout_ms=2500;p.completion_mask=0x40000000;
    const auto parts=rex_http::Runtime::parse_https_url(p.allowed_origin);
    auto port=Word(std::stoul(parts.port));
    Fixture off(Profile{});off.fail(0xc9,Error::unsupported,{0,0});pass("default profile disabled");
    Fixture f(p);
    struct Reg { std::uint64_t u64=0; };
    struct MockContext { Reg r3,r4,r5,r6,r7,r8,r9,r10,r11; } ctx;
    ctx.r3.u64=1;ctx.r11.u64=0xabcde;
    Fixture fx(p);
    auto rx=dispatch_rex_context(fx.bridge,0xc9,ctx,fx.mem);
    assert(rx.error==Error::none&&ctx.r3.u64==1&&ctx.r11.u64==0xabcde);
    fx.ok(0xca);pass("named PPCContext adapter preserves non-return registers");
    f.fail(0xcb,Error::not_ready,{0,1,0,0,0});
    f.fail(0xc9,Error::unsupported,{1,0});f.init(parts.host,port);f.fail(0xcb,Error::unsupported,{0,1,0,0,0});pass("startup and single-session handle lifecycle");
    f.fail(0xcd,Error::invalid_memory,{f.ses,0xffffffff,port,0});f.fail(0xcd,Error::unsupported,{f.ses,f.mem.text(0x200,"different.local"),port,0});
    f.fail(0xcd,Error::invalid_handle,{f.conn,f.mem.text(0x200,parts.host),port,0});pass("guest memory bounds / wrong handle / no destination substitution");
    f.fail(0xcf,Error::unsupported,{f.conn,f.mem.text(0x300,"GET"),f.mem.text(0x400,"/ok"),0,0,0,0});
    f.fail(0xcf,Error::invalid_memory,{f.conn,0x10000,0x400,0,0,0,0x00800000});pass("explicit HTTPS flag and invalid string");
    auto h=f.req("GET","/ok");
    f.fail(0xd2,Error::not_ready,{h,0});
    f.fail(0xce,Error::invalid_memory,{h,0x7777,0x40000000,0});
    f.fail(0xce,Error::unsupported,{h,0x8000,1,0});
    assert(f.ok(0xce,{h,0x8000,0x40000000,0})==0);
    assert(f.ok(0xce,{h,0x8004,0x40000000,0})==0x8000);
    assert(f.ok(0xce,{h,0,0x40000000,0})==0x8004);
    assert(f.ok(0xce,{h,0x8004,0x40000000,0})==0);
    f.send(h,0,0,0,0,0xdeadbeef);
    auto e=f.wait(h);
    assert(e.request==h&&e.session==f.ses&&e.callback_address==0x8004&&e.context==0xdeadbeef&&e.status.http_status==200);
    assert(f.bridge.take_completions().empty());pass("one-shot completion mailbox, guest callback address and context");
    assert(f.ok(0xd2,{h,0})==1&&f.status(h)==200);pass("receive and big-endian numeric status");
    f.fail(0xd4,Error::invalid_memory,{h,0xfffe,4,0x700});f.fail(0xd4,Error::invalid_memory,{h,0x710,4,0x711});
    f.ok(0xd4,{h,0x710,2,0x700});assert(f.mem.get(0x700)==2&&f.mem.data[0x710]=='a'&&f.mem.data[0x711]=='b');
    f.ok(0xd4,{h,0x710,16,0x700});assert(f.mem.get(0x700)==4&&std::memcmp(f.mem.data.data()+0x710,"cdef",4)==0);
    f.ok(0xd4,{h,0,0,0x700});assert(f.mem.get(0x700)==0);pass("bounded incremental reads, overlapping outputs rejected, EOF");
    auto post=f.req("POST","/echo");auto header=f.mem.text(0x900,"Content-Type: application/octet-stream\r\n");auto body=f.mem.text(0xa00,"xyz");
    f.send(post,header,0xffffffffu,body,3);f.mem.text(body,"bad");f.wait(post);f.ok(0xd4,{post,0x710,16,0x700});
    assert(f.mem.get(0x700)==3&&std::memcmp(f.mem.data.data()+0x710,"xyz",3)==0);pass("POST guest buffer copied before asynchronous transfer");
    auto agent=f.req("GET","/agent");f.send(agent);f.wait(agent);assert(f.status(agent)==200);pass("guest session User-Agent preserved");
    auto denied=f.req("GET","/denied");f.send(denied);f.wait(denied);assert(f.status(denied)==401);pass("401 preserved (no simulated login)");
    auto forbidden=f.req("GET","/forbidden");f.send(forbidden);f.wait(forbidden);assert(f.status(forbidden)==403);pass("403 preserved");
    auto redirect=f.req("GET","/redirect");f.send(redirect);f.wait(redirect);assert(f.status(redirect)==302);pass("redirect not followed");
    auto bad=f.req("GET","/ok");auto injection=f.mem.text(0x900,"Host: other.local\r\n");f.fail(0xd1,Error::invalid_argument,{bad,injection,0xffffffffu,0,0,0,0});f.fail(0xcc,Error::invalid_handle,{bad});pass("failed request build invalidates handle");
    auto cb=f.req("GET","/ok");f.ok(0xce,{cb,0x8000,0x40000000,0});f.send(cb);f.ok(0xcc,{cb});f.ok(0xd8,{f.ses,0});for(auto x:f.bridge.take_completions())assert(x.request!=cb);pass("close suppresses stale callbacks");
    f.fail(0xd7,Error::unsupported,{h,0,0,0});f.fail(0xd9,Error::unsupported,{h,0,0,0});pass("unknown options and credential flows fail closed");
    std::atomic<bool> blocked=false;std::thread t([&]{blocked=f.call(0xd8,{f.ses,0}).error==Error::wrong_thread;});t.join();assert(blocked);pass("thread ownership");
    f.ok(0xcc,{f.ses});f.fail(0xd4,Error::invalid_handle,{h,0x710,16,0x700});f.ok(0xca);pass("cascade close and shutdown");
    Profile invalid=p;invalid.tls.ca_file=argv[3];Fixture u(invalid);u.init(parts.host,port);auto hu=u.req("GET","/ok");u.send(hu);auto eu=u.wait(hu);assert(eu.status.state==rex_http::State::failed&&eu.status.http_status==0);u.fail(0xd2,Error::transport_failure,{hu,0});pass("untrusted CA rejected via bridge");
    Profile mismatch=p;mismatch.allowed_origin="https://127.0.0.1:"+std::to_string(port);Fixture w(mismatch);w.init("127.0.0.1",port);auto hw=w.req("GET","/ok");w.send(hw);auto ew=w.wait(hw);assert(ew.status.state==rex_http::State::failed&&ew.status.http_status==0);w.fail(0xd2,Error::transport_failure,{hw,0});pass("wrong certificate hostname rejected via bridge");
    std::cout<<"ALL BRIDGE TESTS PASSED\n";
}
