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
    explicit Fixture(Profile p,Word base=0,Word slots=0):bridge(std::move(p),base,slots){}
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
    // Candidate URL_COMPONENTSA: no network I/O, no new origin permissions.
    constexpr Word url=0x2200, dest=0x2500, output=0x2800;
    Profile up=p;up.url_components=true;
    Fixture uparse(up);uparse.ok(0xc9,{0,0});
    auto prepare_url=[&](const std::string& value){
        uparse.mem.text(url,value);
        std::array<unsigned char,60> clear{};uparse.mem.write(dest,clear.data(),clear.size());
        uparse.mem.put(dest,60);
    };
    prepare_url("https://example.test:8443/a?q=1#x");
    for(auto off:{8,20,32,40,48,56})uparse.mem.put(dest+off,1);
    assert(uparse.ok(0xdc,{url,0,0,dest})==1);
    assert(uparse.mem.get(dest+4)==url&&uparse.mem.get(dest+8)==5&&uparse.mem.get(dest+12)==2);
    assert(uparse.mem.get(dest+16)==url+8&&uparse.mem.get(dest+20)==12);
    assert(uparse.mem.data[dest+24]==0x20&&uparse.mem.data[dest+25]==0xfb);
    assert(uparse.mem.get(dest+28)==0&&uparse.mem.get(dest+32)==0&&uparse.mem.get(dest+36)==0&&uparse.mem.get(dest+40)==0);
    assert(uparse.mem.get(dest+44)==url+25&&uparse.mem.get(dest+48)==2);
    assert(uparse.mem.get(dest+52)==url+27&&uparse.mem.get(dest+56)==6);
    pass("CrackUrl candidate BE layout and pointer slices");
    prepare_url("http://example.test/a");uparse.mem.put(dest+16,output);uparse.mem.put(dest+20,32);
    assert(uparse.ok(0xdc,{url,21,0,dest})==1);
    assert(uparse.mem.get(dest+20)==12&&std::strcmp(reinterpret_cast<const char*>(uparse.mem.data.data()+output),"example.test")==0);
    assert(uparse.mem.get(dest+12)==1&&uparse.mem.data[dest+25]==80);
    pass("CrackUrl bounded buffer and HTTP parse only");
    prepare_url("https://example.test/a");uparse.mem.put(dest+16,output);uparse.mem.put(dest+20,1);
    uparse.mem.text(output,"sentinel");
    uparse.fail(0xdc,Error::insufficient_buffer,{url,0,0,dest});
    assert(uparse.mem.get(dest+20)==13&&std::strcmp(reinterpret_cast<const char*>(uparse.mem.data.data()+output),"sentinel")==0);
    pass("CrackUrl insufficient buffer reports size without partial output");
    prepare_url("https://example.test/a");uparse.mem.put(dest+16,url+1);uparse.mem.put(dest+20,32);
    uparse.fail(0xdc,Error::invalid_memory,{url,0,0,dest});
    uparse.mem.put(dest+16,0xfffe);uparse.fail(0xdc,Error::invalid_memory,{url,0,0,dest});
    uparse.fail(0xdc,Error::invalid_memory,{url,0,0,0xfffe});
    pass("CrackUrl rejects overlapping and out-of-range guest buffers");
    prepare_url("https://user:password@example.test/a");uparse.fail(0xdc,Error::unsupported,{url,0,0,dest});
    prepare_url("https://example.test:65536/");uparse.fail(0xdc,Error::invalid_argument,{url,0,0,dest});
    prepare_url("https://example.test/a");uparse.fail(0xdc,Error::unsupported,{url,0,0x10000000,dest});
    uparse.fail(0xdc,Error::invalid_memory,{0xfffffff0,128,0,dest});
    Fixture optoff(p);optoff.ok(0xc9,{0,0});optoff.fail(0xdc,Error::unsupported,{url,0,0,dest});
    pass("CrackUrl rejects credentials, unknown flags and disabled profile");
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
    f.ok(0xcc,{f.ses});assert(f.status(h)==200);f.fail(0xd8,Error::invalid_handle,{f.ses,0});
    f.ok(0xcc,{f.conn});assert(f.ok(0xcc,{h})==1);f.fail(0xcc,Error::invalid_handle,{h});
    f.fail(0xcb,Error::unsupported,{0,1,0,0,0});f.ok(0xca);pass("independent close, orphan cleanup and shutdown");
    // No network traffic is needed for the measured registration cases.
    Profile reg=p;reg.completion_mask=0;reg.status_callback_registration=true;
    Fixture q(reg,0x4000,16);
    q.ok(0xc9,{0,0});q.ses=q.ok(0xcb,{q.mem.text(0x100,"fixture-client"),1,0,0,0});
    assert(q.ses==0x4000);
    assert(q.ok(0xce,{q.ses,0x8000,0xffffffffu,0})==0);
    assert(q.ok(0xce,{q.ses,0x8004,0x800u,0})==0x8000);
    q.fail(0xce,Error::xhttp_incorrect_handle,{0x1234,0x8000,0x800,0});
    q.fail(0xce,Error::invalid_memory,{q.ses,0x8001,0x800,0});
    q.fail(0xce,Error::invalid_memory,{q.ses,0x7774,0x800,0});
    q.fail(0xce,Error::unsupported,{q.ses,0x8000,0x4000,0});
    q.fail(0xce,Error::unsupported,{q.ses,0x8000,0x800,1});
    pass("XHTTP registration previous value, observed masks, invalid handle, executable and reserved checks");
    auto query=[&](Word id){q.mem.put(0x600,4);assert(q.ok(0xd6,{id,1,0x610,0x600})==1);assert(q.mem.get(0x600)==4);return q.mem.get(0x610);};
    q.conn=q.ok(0xcd,{q.ses,q.mem.text(0x200,parts.host),port,0});assert(q.conn==0x4020);
    assert(q.bridge.pre_send_close_registration(q.conn,0x8004,0x800));
    assert(!q.bridge.pre_send_close_registration(q.conn,0x8000,0x800));
    assert(!q.bridge.pre_send_close_registration(q.conn,0x8004,0xffffffffu));
    assert(query(q.conn)==0x8004);
    assert(q.ok(0xce,{q.ses,0x8000,0x800,0})==0x8004);
    auto qr=q.req("GET","/ok");assert(qr==0x4040&&query(qr)==0x8004);
    assert(query(q.ses)==0x8000&&query(q.conn)==0x8004);
    assert(q.ok(0xce,{q.conn,0,0,0})==0x8004);
    assert(query(q.conn)==0&&query(qr)==0x8004);
    pass("registration copied at child creation, parent updates do not rewrite child");
    q.mem.put(0x600,2);q.mem.put(0x610,0xabcdef);
    q.fail(0xd6,Error::insufficient_buffer,{qr,1,0x610,0x600});
    assert(q.mem.get(0x600)==4&&q.mem.get(0x610)==0xabcdef);
    q.fail(0xd6,Error::invalid_memory,{qr,1,0x600,0x600});
    q.fail(0xd6,Error::unsupported,{qr,2,0x610,0x600});
    pass("QueryOption(1) big-endian bounded output only");
    q.ok(0xcc,{q.conn});assert(query(qr)==0x8004);
    q.fail(0xd1,Error::not_ready,{qr,0,0,0,0,0,0}); // no inferred orphan network semantics
    q.ok(0xcc,{qr});assert(!q.bridge.pre_send_close_registration(qr,0x8004,0x800));q.fail(0xce,Error::xhttp_incorrect_handle,{qr,0x8000,0x800,0});
    q.ok(0xcc,{q.ses});assert(q.bridge.take_completions().empty());q.ok(0xca);
    pass("measured connection-first closure; child remains valid until explicit close");
    q.ok(0xc9,{0,0});auto qs2=q.ok(0xcb,{0,1,0,0,0});assert(qs2==0x4060);
    q.ses=qs2;q.ok(0xce,{qs2,0x8000,0xffffffffu,0});
    q.conn=q.ok(0xcd,{qs2,q.mem.text(0x200,parts.host),port,0});
    auto network=q.req("GET","/denied");q.send(network);auto terminal=q.wait(network);
    assert(terminal.status.http_status==401&&terminal.callback_address==0);
    assert(!q.bridge.pre_send_close_registration(network,0x8000,0xffffffffu));
    q.ok(0xcc,{qs2});q.ok(0xca);pass("no slot reuse or unverified network callback; actual 401 retained");
    Fixture exhausted(reg,0x5000,1);exhausted.ok(0xc9,{0,0});
    auto single=exhausted.ok(0xcb,{0,1,0,0,0});
    exhausted.ok(0xcc,{single});exhausted.fail(0xcb,Error::internal,{0,1,0,0,0});exhausted.ok(0xca);
    pass("bounded guest arena exhaustion fails closed");
    Profile disabled=p;disabled.completion_mask=0;Fixture no_reg(disabled);no_reg.init(parts.host,port);
    no_reg.fail(0xce,Error::invalid_handle,{no_reg.ses,0x8000,0x800,0});
    no_reg.fail(0xd6,Error::unsupported,{no_reg.ses,1,0x610,0x600});
    pass("registration opt-in disabled by default");
    // Exact unshifted registration shape and flag placement observed in
    // one supplied ARM64 build. Host fixture uses independent pointers.
    Profile nro=reg;nro.unshifted_status_registration=true;
    nro.open_flags=0x10000000;nro.secure_connect_flag=0x800000;nro.secure_request_flag=0;
    Fixture nf(nro,0x5000,16);nf.ok(0xc9,{0,0});
    nf.fail(0xcb,Error::unsupported,{0,1,0,0,0});
    nf.ses=nf.ok(0xcb,{nf.mem.text(0x100,"fixture-client"),1,0,0,0x10000000});
    nf.fail(0xcd,Error::unsupported,{nf.ses,nf.mem.text(0x200,parts.host),port,0});
    nf.conn=nf.ok(0xcd,{nf.ses,nf.mem.text(0x200,parts.host),port,0x800000});
    auto nreq=nf.ok(0xcf,{nf.conn,nf.mem.text(0x300,"GET"),nf.mem.text(0x400,"/denied"),0,0,0,0});
    pass("observed async open and secure-connect flag placement; plain connect rejected");
    auto raw_registration=[&](Word handle,Word cb,Word mask,Word aux){
        Registers r{};r[3]=handle;r[4]=cb;r[5]=mask;r[6]=aux;r[7]=0xabcdef01;
        return nf.bridge.dispatch(0xce,r,nf.mem);
    };
    assert(raw_registration(nreq,0x8000,0xffffffff,0x4200).error==Error::none);
    StatusRegistration nr;assert(nf.bridge.get_status_registration(nreq,nr));
    assert(nr.callback==0x8000&&nr.mask==0xffffffffu&&nr.auxiliary==0x4200);
    assert(raw_registration(nreq,0x8004,0xffffffff,0x4300).value==0x8000);
    assert(raw_registration(nreq,0x7774,0xffffffff,0x4400).error==Error::invalid_memory);
    assert(raw_registration(0x1234,0x8004,0xffffffff,0x4400).error==Error::xhttp_incorrect_handle);
    assert(nf.bridge.get_status_registration(nreq,nr)&&nr.callback==0x8004&&nr.auxiliary==0x4300);
    assert(!nf.bridge.pre_send_close_registration(nreq,0x8004,0xffffffff));
    pass("unshifted registration preserves auxiliary word without dereference; no unverified close dispatch");
    nf.send(nreq,0,0,0,0,0x4300);auto nstatus=nf.wait(nreq);
    assert(nstatus.status.http_status==401&&nstatus.context==0x4300&&nstatus.callback_address==0);
    assert(nf.ok(0xcc,{nreq})==1);nf.ok(0xca);
    pass("actual 401 and send context kept; no network notification fabricated");
    // Raw options and incremental upload from the independently controlled HTTPS fixture.
    Profile stream=nro;stream.streaming_upload=true;stream.unshifted_set_option=true;stream.observe_transport=true;stream.nullable_read_count=true;
    Fixture sf(stream,0x5000,32);sf.ok(0xc9,{0,0});
    sf.ses=sf.ok(0xcb,{sf.mem.text(0x100,"fixture-client"),1,0,0,0x10000000});
    sf.conn=sf.ok(0xcd,{sf.ses,sf.mem.text(0x200,parts.host),port,0x800000});
    auto new_request=[&](const char* method,const char* path){
        return sf.ok(0xcf,{sf.conn,sf.mem.text(0x300,method),sf.mem.text(0x400,path),0,0,0,0});
    };
    auto option=[&](Word h,Word opt,Word ptr,Word size){
        Registers r{};r[3]=h;r[4]=opt;r[5]=ptr;r[6]=size;
        return sf.bridge.dispatch(0xd7,r,sf.mem);
    };
    auto sh=new_request("POST","/echo");sf.mem.put(0x800,8);
    assert(option(sh,63,0x800,4).value==1);
    assert(option(sh,12,0x800,4).error==Error::unsupported);
    assert(option(sh,89,0x800,4).error==Error::unsupported);
    assert(option(sh,63,0x800,3).error==Error::invalid_argument);
    assert(option(sh,63,0,4).error==Error::invalid_memory);
    sf.mem.put(0x800,0);assert(option(sh,89,0x800,4).value==1);
    sf.mem.put(0x800,1000);assert(option(sh,6,0x800,4).value==1);
    sf.mem.put(0x800,0x100);assert(option(sh,63,0x800,4).error==Error::unsupported);
    pass("raw SetOption BE layout; real keepalive/receive limits, no security options or redirects");
    Registers sr{};sr[3]=sh;sr[4]=0x8000;sr[5]=0xffffffff;sr[6]=0x4400;
    assert(sf.bridge.dispatch(0xce,sr,sf.mem).error==Error::none);
    sf.fail(0xd5,Error::not_ready,{sh,0x900,1,0});
    sf.mem.text(0x900,"abc");sf.ok(0xd1,{sh,0,0,0x900,3,9,0x4400});
    for(unsigned i=0;i<4;i++)sf.ok(0xd8,{sf.ses,20});
    assert(option(sh,63,0x800,4).error==Error::not_ready);
    sf.fail(0xd5,Error::invalid_argument,{sh,0x900,7,0});
    sf.fail(0xd5,Error::invalid_memory,{sh,0,3,0});
    sf.fail(0xd5,Error::invalid_memory,{sh,0x900,3,0x900});
    sf.mem.text(0x900,"def");sf.ok(0xd5,{sh,0x900,3,0});
    sf.ok(0xd8,{sf.ses,30});
    sf.mem.text(0x900,"ghi");sf.ok(0xd5,{sh,0x900,3,0x920});
    assert(sf.mem.get(0x920)==3);
    sf.mem.text(0x900,"BAD"); // owned copy survives guest mutation
    auto sc=sf.wait(sh);assert(sc.status.state==rex_http::State::completed&&sc.status.uploaded_bytes==9);
    assert(sf.status(sh)==200);sf.ok(0xd4,{sh,0xa00,12,0x920});
    assert(sf.mem.get(0x920)==9&&std::memcmp(sf.mem.data.data()+0xa00,"abcdefghi",9)==0);
    sf.fail(0xd5,Error::not_ready,{sh,0x900,1,0});
    pass("incremental HTTPS WriteData after DoWork, nullable count, exact body and BE output");
    auto batch=sf.bridge.take_network_observations();assert(!batch.overflow);
    size_t sent=0;bool headers=false,read=false,done=false;
    for(auto &e:batch.events){
        assert(e.request==sh&&e.context==0x4400&&e.callback==0x8000);
        if(e.kind==ObservationKind::upload_progress)sent+=e.bytes;
        if(e.kind==ObservationKind::response_headers)headers=e.bytes>0&&e.status.http_status==200;
        if(e.kind==ObservationKind::read_complete)read=e.bytes==9;
        if(e.kind==ObservationKind::transport_complete)done=true;
    }
    assert(sent==9&&headers&&read&&done);
    pass("real HTTPS upload, header, response and read observations; no guest callback invoked");
    auto nread=new_request("GET","/ok");
    sf.send(nread);sf.wait(nread);
    sf.fail(0xd4,Error::unsupported,{nread,0xb00,3,0});
    Registers rr{};rr[3]=nread;rr[4]=0x8004;rr[5]=0xffffffff;rr[6]=0;
    assert(sf.bridge.dispatch(0xce,rr,sf.mem).error==Error::none);
    sf.fail(0xd4,Error::invalid_memory,{nread,0,3,0});
    sf.ok(0xd4,{nread,0xb00,3,0});
    sf.ok(0xd4,{nread,0xb04,3,0});
    sf.ok(0xd4,{nread,0xb08,3,0});
    auto nreads=sf.bridge.take_network_observations();
    unsigned read_index=0;
    for(auto &e:nreads.events)if(e.kind==ObservationKind::read_complete){
        assert(e.callback==0x8004&&e.request==nread);
        if(read_index<2)assert(e.bytes==3&&e.read_buffer==0xb00+read_index*4);
        else assert(read_index==2&&e.bytes==0&&e.read_buffer==0);
        ++read_index;
    }
    assert(read_index==3&&std::memcmp(sf.mem.data.data()+0xb00,"abc",3)==0&&
           std::memcmp(sf.mem.data.data()+0xb04,"def",3)==0);
    sf.ok(0xcc,{nread});pass("nullable ReadData count, real bytes and EOF metadata; no guest dispatch");
    auto sdenied=new_request("GET","/denied");sf.send(sdenied);assert(sf.wait(sdenied).status.http_status==401);
    bool actual401=false;for(auto &e:sf.bridge.take_network_observations().events)
        if(e.kind==ObservationKind::response_headers&&e.status.http_status==401)actual401=true;
    assert(actual401);pass("transport observation preserves actual 401");
    auto slow=new_request("GET","/slow");sf.mem.put(0x800,60);
    assert(option(slow,6,0x800,4).value==1);sf.send(slow);
    auto slow_result=sf.wait(slow);assert(slow_result.status.state==rex_http::State::failed);
    bool transport_error=false;for(auto &e:sf.bridge.take_network_observations().events)
        if(e.request==slow&&e.kind==ObservationKind::transport_error&&e.status.transport_error!=0)transport_error=true;
    assert(transport_error);pass("receive inactivity aborts real HTTPS wait and emits actual transport failure");
    sf.ok(0xcc,{sh});sf.ok(0xcc,{sdenied});sf.ok(0xca);
    Profile invalid=p;invalid.tls.ca_file=argv[3];Fixture u(invalid);u.init(parts.host,port);auto hu=u.req("GET","/ok");u.send(hu);auto eu=u.wait(hu);assert(eu.status.state==rex_http::State::failed&&eu.status.http_status==0);u.fail(0xd2,Error::transport_failure,{hu,0});pass("untrusted CA rejected via bridge");
    Profile mismatch=p;mismatch.allowed_origin="https://127.0.0.1:"+std::to_string(port);Fixture w(mismatch);w.init("127.0.0.1",port);auto hw=w.req("GET","/ok");w.send(hw);auto ew=w.wait(hw);assert(ew.status.state==rex_http::State::failed&&ew.status.http_status==0);w.fail(0xd2,Error::transport_failure,{hw,0});pass("wrong certificate hostname rejected via bridge");
    std::cout<<"ALL BRIDGE TESTS PASSED\n";
}
