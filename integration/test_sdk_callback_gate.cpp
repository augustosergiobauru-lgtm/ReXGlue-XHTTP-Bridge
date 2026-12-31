#include "sdk_callback_gate.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
using namespace rex_xhttp;
using namespace rex_xhttp::sdk;
struct Backend {
    bool owns=true, registered=true, stack=true, fail=false, nested=false;
    unsigned calls=0;
    CallbackGate* gate{};
    CallbackContract contract{};
    CallbackInvocation invocation{};
    bool owns_current_thread()const{return owns;}
    bool registered_function(Word address)const{return registered&&address==0x82000100;}
    bool stack_ready(std::size_t bytes)const{return stack&&bytes==256;}
    std::uint64_t execute_trap(Word address,std::uint64_t* args,std::size_t count){
        assert(address==0x82000100&&count==5&&args[0]==0xabcdef01ull&&args[1]==0xffffffffull&&args[4]==42);
        ++calls;
        if(nested)assert(gate->dispatch(contract,invocation,*this).status==CallbackStatus::reentrant);
        if(fail)throw std::runtime_error("synthetic SDK exception");
        return 0x12345678;
    }
};
int main(){
    CallbackGate gate;
    CallbackContract c{true,0x82000100,5,256};
    CallbackInvocation v{0x82000100,{0xabcdef01,0xffffffff,0,1,42},5};
    Backend b;b.gate=&gate;b.contract=c;b.invocation=v;
    auto off=c;off.verified=false;
    assert(gate.dispatch(off,v,b).status==CallbackStatus::disabled&&b.calls==0);
    auto bad=c;bad.argument_count=9;assert(gate.dispatch(bad,v,b).status==CallbackStatus::invalid_contract);
    bad=c;bad.stack_bytes=175;assert(gate.dispatch(bad,v,b).status==CallbackStatus::invalid_contract);
    auto wrong=v;wrong.guest_function=0x82000104;assert(gate.dispatch(c,wrong,b).status==CallbackStatus::invalid_contract);
    std::cout<<"PASS no execution without verified address, arity and stack reserve\n";
    b.owns=false;assert(gate.dispatch(c,v,b).status==CallbackStatus::wrong_thread);b.owns=true;
    b.registered=false;assert(gate.dispatch(c,v,b).status==CallbackStatus::invalid_function);b.registered=true;
    b.stack=false;assert(gate.dispatch(c,v,b).status==CallbackStatus::invalid_stack);b.stack=true;
    assert(b.calls==0);std::cout<<"PASS current-thread, function-table and stack validation\n";
    b.nested=true;auto r=gate.dispatch(c,v,b);
    assert(r.status==CallbackStatus::dispatched&&r.raw_return==0x12345678&&b.calls==1);
    std::cout<<"PASS scalar packing and reentrant invocation rejection\n";
    b.fail=true;assert(gate.dispatch(c,v,b).status==CallbackStatus::execution_failed);b.fail=false;
    assert(gate.dispatch(c,v,b).status==CallbackStatus::dispatched&&b.calls==3);
    std::cout<<"PASS exception resets gate for next invocation\n";
}
