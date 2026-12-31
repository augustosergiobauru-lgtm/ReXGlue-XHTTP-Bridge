#pragma once
#include "xhttp_bridge.hpp"
#include <cstring>
#include <limits>
#include <mutex>
#include <stdexcept>

namespace rex_xhttp::sdk {
// Types are supplied by the SDK provider. One call leases one ordinary
// virtual heap. No physical aliases, XEX mappings, or arbitrary host pointers.
template<class Api> class ScopedMemory final : public GuestMemory {
public:
    using Heap = typename Api::Heap;
    explicit ScopedMemory(Api& api) noexcept : api_(api) {}
    ScopedMemory(const ScopedMemory&) = delete;
    ScopedMemory& operator=(const ScopedMemory&) = delete;
    bool readable(Word a, std::size_t n) const noexcept override { return check(a,n,false); }
    bool writable(Word a, std::size_t n) const noexcept override { return check(a,n,true); }
    // Guest callback executable validation/scheduling deliberately not provided.
    bool executable(Word) const noexcept override { return false; }
    void read(Word a, void* out, std::size_t n) const override {
        if (!n) return;
        if (!out || !readable(a,n)) throw std::invalid_argument("guest read denied");
        std::memcpy(out,api_.translate(a),n);
    }
    void write(Word a, const void* in, std::size_t n) override {
        if (!n) return;
        if (!in || !writable(a,n)) throw std::invalid_argument("guest write denied");
        auto* dest=api_.translate(a);
        std::memcpy(dest,in,n);
        api_.mark_write(dest,n); // SDK store card invalidation follows the write.
    }
private:
    bool check(Word a,std::size_t n,bool write) const noexcept {
        if(!n) return true;
        if(!a || n-1>std::numeric_limits<Word>::max()-a) return false;
        try {
            const Word end=a+Word(n-1);
            auto* h=api_.heap(a);
            if(!h||h!=api_.heap(end)||!api_.ordinary_virtual(*h))return false;
            if(leased_&&leased_!=h)return false; // no multi-heap lock ordering
            if(!leased_) {
                auto lock=api_.lease(*h);
                if(!lock.owns_lock())return false;
                lease_=std::move(lock);leased_=h;
            }
            return api_.accessible(*h,a,end,write);
        }catch(...){return false;}
    }
    Api& api_;
    mutable Heap* leased_=nullptr;
    mutable std::unique_lock<std::recursive_mutex> lease_;
};
}
