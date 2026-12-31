#pragma once
#include "xhttp_notification.hpp"

namespace rex_xhttp::sdk {
// Host-only transaction. The original TU2 close order and ABI are not yet
// verified. No guest-facing flag enables this path. The authorized embedding
// must supply a contract verified for the exact title/build/callback.
struct CloseDispatchResult {
    bool closed=false;
    Result close_result{0,Error::not_ready,0};
    CallbackResult notification{};
};
template<class Backend>
CloseDispatchResult close_verified_pre_send(Bridge& bridge,Word caller,Word handle,
                                             const CallbackContract& contract,
                                             CallbackGate& gate,Backend& backend) noexcept {
    CloseDispatchResult out;
    if(!contract.verified)return out;
    CloseRegistration registration;
    if(!bridge.get_pre_send_close_registration(handle,registration)||
       registration.callback!=contract.guest_function){
        out.notification={CallbackStatus::invalid_contract,0};return out;
    }
    try{
        if(!backend.owns_current_thread()){
            out.notification={CallbackStatus::wrong_thread,0};return out;
        }
        const XhttpNotification n{handle,0,XhttpNotificationStatus::handle_closing,handle+4,4};
        CallbackInvocation invocation;
        // Backend.prepare releases any guest-memory lease before this returns.
        if(!backend.prepare(contract,registration.mask,n,invocation)){
            out.notification={CallbackStatus::invalid_contract,0};return out;
        }
        out.notification=gate.dispatch_after_commit(contract,invocation,backend,[&](){
            out.close_result=bridge.commit_registered_close(caller,registration);
            out.closed=out.close_result.error==Error::none&&out.close_result.value==1;
            return out.closed;
        });
        // A trap exception AFTER commit cannot resurrect or retry the handle.
        // The caller must inspect closed and notification separately.
        return out;
    }catch(...){out.notification={CallbackStatus::execution_failed,0};return out;}
}
}
