#pragma once
#include "xhttp_bridge.hpp"
#include <limits>
#include <stdexcept>
#include <vector>

namespace rex_xhttp::sdk {
constexpr Word guest_slot_bytes=32;
// This is a bounded source-model arena, not the verified binary structure of
// a TU2 object. Only the +4 BE self word is initialized; all else is reserved.
// Allocate/pin storage separately using the SDK, before enabling exports.
inline std::vector<std::uint8_t> initialize_guest_handle_arena(Word base,Word slots) {
    if(!base||(base&(guest_slot_bytes-1))||!slots||slots>65536||
       std::uint64_t(base)+std::uint64_t(slots)*guest_slot_bytes>
           std::uint64_t(std::numeric_limits<Word>::max())+1)
        throw std::invalid_argument("guest handle arena bounds");
    std::vector<std::uint8_t> bytes(std::size_t(slots)*guest_slot_bytes);
    for(Word i=0;i<slots;++i){
        Word address=base+i*guest_slot_bytes;
        for(unsigned j=0;j<4;++j)bytes[i*guest_slot_bytes+4+j]=std::uint8_t(address>>(24-8*j));
    }
    return bytes;
}
}
