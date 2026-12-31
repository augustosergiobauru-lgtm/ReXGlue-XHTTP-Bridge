#pragma once
#include "sdk_callback_gate.hpp"
#include <limits>

namespace rex_xhttp::sdk {
// XeniOS's hardware corpus measured the pre-send HANDLE_CLOSING notification.
// The remaining masks below are from its implementation, not measurements
// of network completions or of FIFA 16 TU2.
enum class XhttpNotificationStatus : Word {
    handle_closing = 0x00000800,
    redirect = 0x00004000,
    headers_available = 0x00020000,
    read_complete = 0x00080000,
    write_complete = 0x00100000,
    request_error = 0x00200000,
    send_request_complete = 0x00400000
};
struct XhttpNotification {
    Word handle = 0;
    Word context = 0;
    XhttpNotificationStatus status = XhttpNotificationStatus::handle_closing;
    Word info_address = 0;
    Word info_length = 0;
};
// The hardware capture excludes variable pointer values. XeniOS's independent
// source model uses a live guest handle block, with its own BE handle word at
// +4. Require that precise model and validate the existing payload rather
// than creating a fake handle or fabricating an HTTP/authentication result.
// Only the pre-send, zero-context, closing case is hardware-observed.
inline bool pack_observed_close(const CallbackContract& contract, Word notify_mask,
                                const XhttpNotification& n, GuestMemory& memory,
                                CallbackInvocation& out) noexcept {
    out = {};
    constexpr Word closing = Word(XhttpNotificationStatus::handle_closing);
    if(!contract.verified||contract.argument_count!=5||
       !contract.guest_function||(contract.guest_function&3u)||
       !(notify_mask&closing)||n.status!=XhttpNotificationStatus::handle_closing||
       n.context!=0||!n.handle||(n.handle&3u)||
       n.handle>std::numeric_limits<Word>::max()-7||
       n.info_address!=n.handle+4||n.info_length!=4)
        return false;
    try{
        if(!memory.readable(n.handle,8))return false;
        std::uint8_t payload[4]{};
        memory.read(n.info_address,payload,sizeof(payload));
        const Word value=(Word(payload[0])<<24)|(Word(payload[1])<<16)|(Word(payload[2])<<8)|payload[3];
        if(value!=n.handle)return false;
        out={contract.guest_function,{n.handle,n.context,closing,n.info_address,n.info_length},5};
        return true;
    }catch(...){return false;}
}
}
