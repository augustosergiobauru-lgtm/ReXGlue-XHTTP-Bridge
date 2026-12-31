#include "sdk_memory_adapter.hpp"
#include "last_error.hpp"
#include <array>
#include <cassert>
#include <future>
#include <iostream>
#include <thread>
using namespace rex_xhttp;
struct MockApi {
    struct Heap { std::recursive_mutex lock; bool ordinary=true; };
    Heap a,b,physical;
    std::array<unsigned char,0x5000> buff{};
    unsigned marks=0;
    Heap* heap(Word x) {
        if (x>=0x1000&&x<0x2000)return &a;
        if (x>=0x2000&&x<0x3000)return &b;
        if (x>=0x3000&&x<0x4000)return &physical;
        return nullptr;
    }
    bool ordinary_virtual(Heap& h){return &h!=&physical;}
    std::unique_lock<std::recursive_mutex> lease(Heap& h){return std::unique_lock<std::recursive_mutex>(h.lock);}
    bool accessible(Heap& h,Word lo,Word hi,bool write){
        std::lock_guard<std::recursive_mutex> lk(h.lock);
        return lo<=hi&&!(write&&lo<0x1100)&&hi!=0x1fff;
    }
    unsigned char* translate(Word x){return buff.data()+x;}
    void mark_write(const void* p,std::size_t n){
        assert(n&&p>=buff.data()&&static_cast<const unsigned char*>(p)<buff.data()+buff.size());++marks;
    }
};
int main(){
    MockApi api;
    {
        sdk::ScopedMemory<MockApi> m(api);
        assert(!m.readable(0,1)&&!m.readable(0xffffffffu,2)&&!m.readable(0x4000,2));
        assert(!m.readable(0x1fff,2)&&!m.readable(0x3000,1));
        assert(m.readable(0x1000,1)&&!m.writable(0x1000,1)); // read-only
        assert(!m.readable(0x2000,1)); // no second heap
        assert(!m.executable(0x1000));
        unsigned char x=99;m.write(0x1200,&x,1);assert(api.marks==1&&api.buff[0x1200]==99);
        unsigned char y=0;m.read(0x1200,&y,1);assert(y==99);
        std::promise<bool> observed;auto f=observed.get_future();
        std::thread other([&]{auto got=api.a.lock.try_lock();if(got)api.a.lock.unlock();observed.set_value(got);});
        other.join();assert(!f.get());
    }
    std::promise<bool> observed;auto f=observed.get_future();
    std::thread other([&]{auto got=api.a.lock.try_lock();if(got)api.a.lock.unlock();observed.set_value(got);});
    other.join();assert(f.get());
    assert(sdk::last_error(Error::unsupported)==50&&sdk::last_error(Error::invalid_memory)==998&&sdk::last_error(Error::transport_failure)==31);
    assert(sdk::last_error(Error::none)==0&&sdk::last_error(Error::invalid_handle)==6);
    std::cout<<"PASS one-heap lease excludes concurrent mapping lock\nPASS bounds / non-virtual / read-only / cross-heap / callback rejection\nPASS write notification after copy / lease release\nPASS generic fail-closed error mapping\n";
}
