#pragma once
#include "xhttp_bridge.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace rex_xhttp::sdk {
// Host-maintainer-supplied contract. No verified TU2 profile currently exists.
// This is not a guest ABI or an XHTTP notification definition.
struct CallbackContract {
    bool verified = false;
    Word guest_function = 0;
    std::size_t argument_count = 0;
    std::size_t stack_bytes = 0; // verified writable reserve including SDK frame
};
struct CallbackInvocation {
    Word guest_function = 0;
    std::array<Word,8> arguments{};
    std::size_t argument_count = 0;
};
enum class CallbackStatus {
    disabled, invalid_contract, wrong_thread, reentrant, invalid_function,
    invalid_stack, commit_failed, dispatched, execution_failed
};
struct CallbackResult {
    CallbackStatus status = CallbackStatus::disabled;
    std::uint64_t raw_return = 0; // never interpreted as auth / HTTP success
};
// Backend owns the actual SDK thread and memory. A contract must be supplied by
// the embedding maintainer after separate ABI validation. No automatic call.
class CallbackGate {
    bool active_ = false;
public:
    template<class Backend,class Commit>
    CallbackResult dispatch_after_commit(const CallbackContract& c,const CallbackInvocation& v,
                                         Backend& backend,Commit commit) noexcept {
        if(!c.verified)return {CallbackStatus::disabled,0};
        if(!c.guest_function||(c.guest_function&3u)||
           v.guest_function!=c.guest_function||
           c.argument_count>8||v.argument_count!=c.argument_count||
           c.stack_bytes<176||c.stack_bytes>1024*1024)
            return {CallbackStatus::invalid_contract,0};
        if(active_)return {CallbackStatus::reentrant,0};
        try{
            if(!backend.owns_current_thread())return {CallbackStatus::wrong_thread,0};
            if(!backend.registered_function(c.guest_function))return {CallbackStatus::invalid_function,0};
            if(!backend.stack_ready(c.stack_bytes))return {CallbackStatus::invalid_stack,0};
            std::array<std::uint64_t,8> words{};
            for(std::size_t i=0;i<v.argument_count;++i)words[i]=v.arguments[i];
            struct Reset { bool& active; ~Reset(){active=false;} } reset{active_};
            active_=true;
            // Commit only after thread, address, arity and stack checks.
            // The guest handle is invalidated before entering its callback.
            if(!commit())return {CallbackStatus::commit_failed,0};
            return {CallbackStatus::dispatched,backend.execute_trap(c.guest_function,words.data(),v.argument_count)};
        }catch(...){return {CallbackStatus::execution_failed,0};}
    }
    template<class Backend>
    CallbackResult dispatch(const CallbackContract& c,const CallbackInvocation& v,
                            Backend& backend) noexcept {
        return dispatch_after_commit(c,v,backend,[](){return true;});
    }
};
}
