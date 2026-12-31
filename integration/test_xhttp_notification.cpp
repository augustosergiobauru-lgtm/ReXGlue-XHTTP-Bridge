#include "xhttp_notification.hpp"
#include "guest_handle_arena.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace rex_xhttp;
using namespace rex_xhttp::sdk;
struct Memory : GuestMemory {
    std::array<std::uint8_t,16> data{};
    bool readable(Word addr,std::size_t size)const noexcept override{
        return addr>=0x2000&&addr<=0x2010&&size<=0x2010-addr;
    }
    bool writable(Word addr,std::size_t size)const noexcept override{return readable(addr,size);}
    void read(Word addr,void* out,std::size_t size)const override{
        assert(readable(addr,size));std::memcpy(out,data.data()+addr-0x2000,size);
    }
    void write(Word addr,const void* src,std::size_t size)override{
        assert(writable(addr,size));std::memcpy(data.data()+addr-0x2000,src,size);
    }
};
int main(){
    auto pool=initialize_guest_handle_arena(0x82000000,2);
    assert(pool.size()==64&&pool[4]==0x82&&pool[7]==0&&pool[36]==0x82&&pool[39]==0x20);
    for(auto pair:{std::pair<Word,Word>{0,1},{0x82000001,1},{0xffffffe0,2},{0x82000000,0},{0x82000000,65537}}){
        bool rejected=false;try{(void)initialize_guest_handle_arena(pair.first,pair.second);}catch(const std::invalid_argument&){rejected=true;}
        assert(rejected);
    }
    std::cout<<"PASS guest arena source-model BE self words, alignment and bounds\n";
    Memory m;m.data[6]=0x20; // BE 0x2000 at handle + 4.
    CallbackContract c{true,0x82000100,5,256};
    XhttpNotification n{0x2000,0,XhttpNotificationStatus::handle_closing,0x2004,4};
    CallbackInvocation v;
    assert(pack_observed_close(c,0x800,n,m,v));
    assert(v.guest_function==c.guest_function&&v.argument_count==5&&v.arguments[0]==0x2000&&
        v.arguments[1]==0&&v.arguments[2]==0x800&&v.arguments[3]==0x2004&&v.arguments[4]==4);
    std::cout<<"PASS measured close notification five-word PPC encoding\n";
    assert(!pack_observed_close(c,0,n,m,v)&&v.argument_count==0);
    auto unverified=c;unverified.verified=false;assert(!pack_observed_close(unverified,0x800,n,m,v));
    auto wrong=c;wrong.argument_count=4;assert(!pack_observed_close(wrong,0x800,n,m,v));
    std::cout<<"PASS notification mask and externally verified contract required\n";
    auto invalid=n;invalid.info_address=0x2008;assert(!pack_observed_close(c,0x800,invalid,m,v));
    invalid=n;invalid.info_length=8;assert(!pack_observed_close(c,0x800,invalid,m,v));
    invalid=n;invalid.handle=0xfffffffcu;invalid.info_address=0;
    assert(!pack_observed_close(c,0x800,invalid,m,v));
    invalid=n;invalid.handle=0x3000;invalid.info_address=0x3004;
    assert(!pack_observed_close(c,0x800,invalid,m,v));
    m.data[6]=0x21;assert(!pack_observed_close(c,0x800,n,m,v));m.data[6]=0x20;
    std::cout<<"PASS live big-endian handle payload required, bad ranges rejected\n";
    invalid=n;invalid.context=1;assert(!pack_observed_close(c,0x800,invalid,m,v));
    for(auto status:{XhttpNotificationStatus::redirect,XhttpNotificationStatus::headers_available,
        XhttpNotificationStatus::read_complete,XhttpNotificationStatus::write_complete,
        XhttpNotificationStatus::request_error,XhttpNotificationStatus::send_request_complete}){
        invalid=n;invalid.status=status;assert(!pack_observed_close(c,0xffffffffu,invalid,m,v));
    }
    std::cout<<"PASS unmeasured response/error notifications never fabricated\n";
}
