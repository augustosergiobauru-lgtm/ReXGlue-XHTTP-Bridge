#pragma once
#include "xhttp_bridge.hpp"
namespace rex_xhttp::sdk {
// Conservative generic Win32 errors. NOT a verified XHTTP/TU2 error table.
constexpr Word last_error(Error e) noexcept {
    switch(e){
    case Error::none: return 0;
    case Error::unsupported: return 50;
    case Error::invalid_argument: return 87;
    case Error::invalid_handle: return 6;
    case Error::xhttp_incorrect_handle: return 0x2ef2; // hardware corpus: invalid registration handle
    case Error::invalid_memory: return 998;
    case Error::insufficient_buffer: return 122;
    case Error::not_ready: return 21;
    case Error::wrong_thread: return 50;
    case Error::transport_failure: case Error::internal: return 31;
    }
    return 31;
}
}
