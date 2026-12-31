#include "close_dispatch.hpp"
#include "guest_handle_arena.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace rex_xhttp;
using namespace rex_xhttp::sdk;
constexpr Word base=0x4000, callback=0x82000100;
struct Memory : GuestMemory {
    std::array<std::uint8_t,65536> bytes{};
    Memory(){
        const auto arena=initialize_guest_handle_arena(base,32);
        std::memcpy(bytes.data()+base,arena.data(),arena.size());
    }
    bool readable(Word a,std::size_t n)const noexcept override{return a>=0x100&&a<=bytes.size()&&n<=bytes.size()-a;}
    bool writable(Word a,std::size_t n)const noexcept override{return readable(a,n);}
    bool executable(Word a)const noexcept override{return a==callback;}
    void read(Word a,void* out,std::size_t n)const override{assert(readable(a,n));std::memcpy(out,bytes.data()+a,n);}
    void write(Word a,const void* in,std::size_t n)override{assert(writable(a,n));std::memcpy(bytes.data()+a,in,n);}
    Word text(Word a,const char* s){write(a,s,std::strlen(s)+1);return a;}
};
Profile profile(){Profile p;p.enabled=true;p.allowed_origin="https://example.test";p.status_callback_registration=true;return p;}
struct Fixture {
    Bridge bridge{profile(),base,32};
    Memory mem;
    CallbackGate gate;
    CallbackContract c{true,callback,5,256}; // synthetic host fixture only
    Word session=0, connection=0, request=0;
    Result call(Word ordinal,std::initializer_list<Word> args={}){
        Registers r{};r[3]=1;unsigned i=4;for(Word a:args)r[i++]=a;
        return bridge.dispatch(ordinal,r,mem);
    }
    Word ok(Word ordinal,std::initializer_list<Word> args={}){
        auto r=call(ordinal,args);assert(r.error==Error::none);return r.value;
    }
    Fixture(){
        ok(0xc9,{0,0});session=ok(0xcb,{0,1,0,0,0});
        ok(0xce,{session,callback,0x800,0});
        connection=ok(0xcd,{session,mem.text(0x200,"example.test"),443,0});
        request=ok(0xcf,{connection,mem.text(0x300,"GET"),mem.text(0x400,"/"),0,0,0,0x800000});
    }
};
struct Backend {
    Fixture& f;
    bool owner=true, registered=true, stack=true, fail=false, nested=false, leased=false;
    unsigned calls=0;
    bool owns_current_thread()const{return owner;}
    bool registered_function(Word address)const{return registered&&address==callback;}
    bool stack_ready(std::size_t size)const{return stack&&size==256;}
    bool prepare(const CallbackContract& c,Word mask,const XhttpNotification& n,CallbackInvocation& out){
        assert(!leased);leased=true;
        bool ok=pack_observed_close(c,mask,n,f.mem,out);
        leased=false;return ok;
    }
    std::uint64_t execute_trap(Word address,std::uint64_t* a,std::size_t count){
        assert(!leased&&address==callback&&count==5&&a[1]==0&&a[2]==0x800&&a[3]==a[0]+4&&a[4]==4);
        ++calls;
        Word id=Word(a[0]);
        assert(!f.bridge.pre_send_close_registration(id,callback,0x800));
        assert(f.call(0xcc,{id}).error==Error::invalid_handle);
        std::array<std::uint8_t,4> raw{};f.mem.read(Word(a[3]),raw.data(),4);
        assert(((Word(raw[0])<<24)|(Word(raw[1])<<16)|(Word(raw[2])<<8)|raw[3])==id);
        if(nested){
            auto other=close_verified_pre_send(f.bridge,1,f.request,f.c,f.gate,*this);
            assert(!other.closed&&other.notification.status==CallbackStatus::reentrant);
        }
        if(fail)throw std::runtime_error("synthetic guest exception");
        return 0xfeedface;
    }
};
int main(){
    Fixture f;Backend b{f};
    auto disabled=f.c;disabled.verified=false;
    auto run=[&](Word h,const CallbackContract& c,Word caller=1){return close_verified_pre_send(f.bridge,caller,h,c,f.gate,b);};
    auto rejected=run(f.connection,disabled);
    assert(!rejected.closed&&rejected.notification.status==CallbackStatus::disabled&&b.calls==0);
    auto wrong=f.c;wrong.guest_function+=4;
    assert(!run(f.connection,wrong).closed);
    wrong=f.c;wrong.argument_count=4;assert(!run(f.connection,wrong).closed);
    assert(f.bridge.pre_send_close_registration(f.connection,callback,0x800));
    std::cout<<"PASS no close or execution without matching verified five-word contract\n";

    b.owner=false;assert(run(f.connection,f.c).notification.status==CallbackStatus::wrong_thread);b.owner=true;
    b.registered=false;assert(run(f.connection,f.c).notification.status==CallbackStatus::invalid_function);b.registered=true;
    b.stack=false;assert(run(f.connection,f.c).notification.status==CallbackStatus::invalid_stack);b.stack=true;
    assert(f.bridge.pre_send_close_registration(f.connection,callback,0x800));
    std::cout<<"PASS closed state unchanged on owner, function and stack validation failure\n";

    f.mem.bytes[f.connection+7]^=1;assert(!run(f.connection,f.c).closed);f.mem.bytes[f.connection+7]^=1;
    auto badcaller=run(f.connection,f.c,2);
    assert(!badcaller.closed&&badcaller.notification.status==CallbackStatus::commit_failed&&badcaller.close_result.error==Error::unsupported);
    assert(b.calls==0&&f.bridge.pre_send_close_registration(f.connection,callback,0x800));
    std::cout<<"PASS invalid BE payload and caller cannot close or dispatch\n";

    b.nested=true;auto closed=run(f.connection,f.c);b.nested=false;
    assert(closed.closed&&closed.notification.status==CallbackStatus::dispatched&&closed.notification.raw_return==0xfeedface&&b.calls==1);
    assert(!run(f.connection,f.c).closed&&b.calls==1);
    assert(f.bridge.pre_send_close_registration(f.request,callback,0x800));
    std::cout<<"PASS one-shot close before callback, live payload, descendant and reentry protections\n";

    b.fail=true;auto thrown=run(f.request,f.c);b.fail=false;
    assert(thrown.closed&&thrown.notification.status==CallbackStatus::execution_failed&&b.calls==2);
    assert(!run(f.request,f.c).closed&&b.calls==2);
    auto finish=run(f.session,f.c);
    assert(finish.closed&&finish.notification.status==CallbackStatus::dispatched&&b.calls==3);
    std::cout<<"PASS trap exception cannot undo close or retry notification; gate recovers\n";

    Fixture g;Backend gb{g};g.ok(0xce,{g.connection,0,0,0});
    auto no_callback=close_verified_pre_send(g.bridge,1,g.connection,g.c,g.gate,gb);
    assert(!no_callback.closed&&gb.calls==0);
    assert(g.ok(0xcc,{g.connection})==1&&gb.calls==0);
    std::cout<<"PASS normal CloseHandle export stays unchanged; no unregistered invocation\n";
}
