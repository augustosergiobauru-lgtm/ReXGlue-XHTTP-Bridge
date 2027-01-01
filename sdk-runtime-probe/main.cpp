#include <rex/runtime.h>
#include <rex/hook.h>
#include <rex/system/xthread.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/function_dispatcher.h>
#include <cstdlib>
#include "rex_sdk_binding.hpp"
#include <switch.h>
#include <arpa/inet.h>
#include <curl/curl.h>
#include <array>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <initializer_list>
#include <utility>
using rex_xhttp::Word;
using rex_xhttp::Profile;
using rex_xhttp::ObservationBatch;
using rex_xhttp::ObservationKind;
using rex::system::XThread;
namespace sdk=rex_xhttp::sdk;
#define DECL(n) REX_HOOK_RAW(__imp__NetDll_XHttp##n);
DECL(Startup) DECL(Shutdown) DECL(Open) DECL(CloseHandle) DECL(Connect)
DECL(OpenRequest) DECL(SendRequest) DECL(ReceiveResponse) DECL(QueryHeaders)
DECL(ReadData) DECL(WriteData) DECL(DoWork) DECL(SetStatusCallback) DECL(QueryOption) DECL(SetOption)
#undef DECL
#define X(n) __imp__NetDll_XHttp##n
extern "C" const char* RexAppBuildStamp(){return "ReXGlue Runtime Callback Probe v0.4.0";}
static FILE* log_file=nullptr;
static unsigned passed=0,failed=0;
static std::atomic_bool console_messages{true};
// The SDK worker records evidence but never calls console / framebuffer APIs.
static void message(const char* s){if(console_messages.load(std::memory_order_relaxed))std::puts(s);if(log_file){std::fprintf(log_file,"%s\n",s);std::fflush(log_file);}}
static void report(const char* s,bool ok){char b[180];std::snprintf(b,sizeof b,"%s: %s",s,ok?"PASS":"FAIL");message(b);if(ok)++passed;else ++failed;}
template<class F> void checked(const char* s,F f){try{report(s,f());}catch(const std::exception&e){message(e.what());report(s,false);}catch(...){report(s,false);}}
static void ensure(bool yes,const char* msg){if(!yes)throw std::runtime_error(msg);}
struct Reply{Word value,error;};
struct Test {
 rex::memory::Memory& memory;
 PPCContext& ctx;
 Word buf=0,s=0,c=0;
 bool attached=false,registration_mode=false,raw_mode=false;
 Test(rex::memory::Memory& m,PPCContext& pc):memory(m),ctx(pc){
  buf=memory.SystemHeapAlloc(4096);ensure(buf!=0,"SystemHeapAlloc failed");
 }
 ~Test(){if(attached)sdk::detach();if(buf)memory.SystemHeapFree(buf);}
 Word at(Word off) const {ensure(off<4096,"fixture offset invalid");return buf+off;}
 void write(Word off,const void* p,size_t n){ensure(off<4096&&n<=4096-off,"fixture bounds");std::memcpy(memory.TranslateVirtual(at(off)),p,n);}
 Word text(Word off,const std::string& v){write(off,v.c_str(),v.size()+1);return at(off);}
 void put(Word off,Word x){unsigned char a[4]={static_cast<unsigned char>(x>>24),static_cast<unsigned char>(x>>16),static_cast<unsigned char>(x>>8),static_cast<unsigned char>(x)};write(off,a,4);}
 Word get(Word off){ensure(off<=4092,"fixture bounds");auto* a=memory.TranslateVirtual(at(off));return (Word(a[0])<<24)|(Word(a[1])<<16)|(Word(a[2])<<8)|Word(a[3]);}
 Reply call(PPCFunc* f,std::initializer_list<Word> a={},bool wrong_base=false,Word caller=1){
  ensure(a.size()<=7,"too many arguments");
  auto old12=ctx.r12.u64;ctx.r12.u64=0x12345678u;
  std::array<Word,7> r{};std::copy(a.begin(),a.end(),r.begin());
  ctx.r3.u64=caller;ctx.r4.u64=r[0];ctx.r5.u64=r[1];ctx.r6.u64=r[2];ctx.r7.u64=r[3];ctx.r8.u64=r[4];ctx.r9.u64=r[5];ctx.r10.u64=r[6];
  XThread::SetLastError(0);f(ctx,wrong_base?nullptr:memory.virtual_membase());
  ensure(ctx.r12.u64==0x12345678u,"non-return register changed");ctx.r12.u64=old12;
  return {Word(ctx.r3.u64),XThread::GetLastError()};
 }
 Word ok(PPCFunc* f,std::initializer_list<Word> a={}){auto r=call(f,a);if(r.error||!r.value){char b[90];std::snprintf(b,sizeof b,"export error=%u value=%u",r.error,r.value);throw std::runtime_error(b);}return r.value;}
 void init(const std::string& ip,unsigned port,const std::string& ca,bool registration=false,bool raw=false){
  Profile p;p.enabled=true;p.allowed_origin="https://"+ip+":"+std::to_string(port);p.tls.ca_file=ca;p.tls.connect_timeout_ms=3000;p.tls.timeout_ms=7000;p.observe_transport=true;p.streaming_upload=true;p.status_callback_registration=registration;
  if(raw){p.open_flags=0x10000000;p.secure_connect_flag=0x00800000;p.secure_request_flag=0;p.unshifted_status_registration=true;p.unshifted_set_option=true;p.nullable_read_count=true;}
  ensure(sdk::attach(std::move(p)),"binding attach failed");attached=true;registration_mode=registration;raw_mode=raw;
  ok(X(Startup),{0,0});s=ok(X(Open),{text(0x100,"rex-sdk-runtime-probe"),1,0,0,raw_mode?0x10000000u:0u});c=ok(X(Connect),{s,text(0x200,ip),port,raw_mode?0x00800000u:0u});
 }
 Word req(const char* method,const char* path){return ok(X(OpenRequest),{c,text(0x300,method),text(0x400,path),0,0,0,raw_mode?0u:0x00800000u});}
 rex_http::Status wait(Word h){
  auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  while(std::chrono::steady_clock::now()<end){
   ok(X(DoWork),{s,50});ObservationBatch batch;ensure(sdk::take_network_observations(batch)&&!batch.overflow,"observation drain failed");
   for(const auto& e:batch.events)if(e.request==h&&(e.kind==ObservationKind::transport_complete||e.kind==ObservationKind::transport_error)){
    ensure(registration_mode||e.callback==0,"unexpected registration");return e.status;
   }
  }throw std::runtime_error("completion timeout");
 }
 Word status(Word h){put(0x600,4);ok(X(QueryHeaders),{h,0x20000013,0,at(0x610),at(0x600),0});ensure(get(0x600)==4,"bad status length");return get(0x610);}
 std::string body(Word h){ok(X(ReadData),{h,at(0x700),128,at(0x680)});auto n=get(0x680);ensure(n<=128,"body too large");return {reinterpret_cast<char*>(memory.TranslateVirtual(at(0x700))),n};}
 bool get_http(const char* path,int code,const char* expected){auto h=req("GET",path);ok(X(SendRequest),{h,0,0,0,0,0,0});auto st=wait(h);bool good=st.state==rex_http::State::completed&&st.http_status==code&&ok(X(ReceiveResponse),{h,0})==1&&status(h)==Word(code)&&body(h)==expected;ok(X(CloseHandle),{h});return good;}
 bool post(){auto h=req("POST","/echo");text(0x900,"hello");ok(X(SendRequest),{h,0,0,at(0x900),2,5,0});text(0x950,"llo");ok(X(WriteData),{h,at(0x950),3,at(0x680)});bool written=get(0x680)==3;auto st=wait(h);bool good=written&&st.state==rex_http::State::completed&&st.http_status==200&&ok(X(ReceiveResponse),{h,0})==1&&body(h)=="hello";ok(X(CloseHandle),{h});return good;}
 bool tls_rejected(){auto h=req("GET","/health");ok(X(SendRequest),{h,0,0,0,0,0,0});auto st=wait(h);auto r=call(X(ReceiveResponse),{h,0});bool good=st.state==rex_http::State::failed&&st.http_status==0&&st.transport_error==CURLE_PEER_FAILED_VERIFICATION&&r.value==0&&r.error==31;ok(X(CloseHandle),{h});return good;}
 void finish(){ok(X(CloseHandle),{c});ok(X(CloseHandle),{s});ok(X(Shutdown));sdk::detach();attached=false;}
};

namespace {
constexpr Word lab_callback_address=0x81000100;
constexpr Word lab_unknown_address=0x81000104;
struct LabCallbackTrace {
 unsigned calls=0;
 std::array<Word,5> args{};
 Word payload=0;
 bool nested_rejected=false;
 bool expected_payload=false;
 Word expected_handle=0;
};
thread_local LabCallbackTrace lab;
void synthetic_callback(PPCContext& ctx,uint8_t* base){
 ++lab.calls;
 lab.args={Word(ctx.r3.u64),Word(ctx.r4.u64),Word(ctx.r5.u64),Word(ctx.r6.u64),Word(ctx.r7.u64)};
 // Read only this fixture's own, explicitly validated arena payload.
 if(lab.expected_handle&&lab.args[0]==lab.expected_handle&&lab.args[3]==lab.expected_handle+4&&lab.args[4]==4){
   const auto* p=base+lab.args[3];
   lab.payload=(Word(p[0])<<24)|(Word(p[1])<<16)|(Word(p[2])<<8)|Word(p[3]);lab.expected_payload=true;
 }
 sdk::CallbackContract c{true,lab_callback_address,5,256};
 sdk::CallbackInvocation v{lab_callback_address,{1,2,3,4,5},5};
 lab.nested_rejected=sdk::dispatch_verified_callback(c,v).status==sdk::CallbackStatus::reentrant;
 ctx.r3.u64=0x12345678;ctx.r12.u64=0xabcddcba;
}
void callback_tests(rex::Runtime& runtime,rex::memory::Memory& m,PPCContext& ctx,const std::string& ip,const std::string& dir){
 auto* fd=runtime.function_dispatcher();
 bool table=fd&&fd->InitializeFunctionTable(0x81000000,0x1000,0x81000000,0x10000,false,0x81010000)&&fd->SetFunction(lab_callback_address,&synthetic_callback)&&fd->GetFunction(lab_callback_address)==&synthetic_callback;
 report("Synthetic SDK function table",table);
 if(!table)return;
 try {
   Test t(m,ctx);t.init(ip,8443,dir+"/ca.pem",true);
   auto h=t.req("GET","/health");
   checked("SDK callback registration",[&]{auto r=t.call(X(SetStatusCallback),{h,lab_callback_address,0x800,0});return !r.error&&r.value==0;});
   checked("SDK callback query BE buffer",[&]{t.put(0x600,4);return t.ok(X(QueryOption),{h,1,t.at(0x610),t.at(0x600)})==1&&t.get(0x610)==lab_callback_address&&t.get(0x600)==4;});
   checked("Unknown callback rejected",[&]{auto r=t.call(X(SetStatusCallback),{h,lab_unknown_address,0x800,0});return r.error==998;});
   sdk::CallbackContract c{true,lab_callback_address,5,256};
   sdk::CallbackInvocation v{lab_callback_address,{0xabcdef01,0xffffffff,0,1,42},5};
   lab={};
   checked("Unverified contract blocked",[&]{auto off=c;off.verified=false;return sdk::dispatch_verified_callback(off,v).status==sdk::CallbackStatus::disabled&&lab.calls==0;});
   checked("SDK ExecuteTrap and context restoration",[&]{
     auto sp=ctx.r1.u64, r3=ctx.r3.u64, r12=ctx.r12.u64,lr=static_cast<uint64_t>(ctx.lr);
     auto result=sdk::dispatch_verified_callback(c,v);
     return result.status==sdk::CallbackStatus::dispatched&&result.raw_return==0x12345678&&lab.calls==1&&lab.args==std::array<Word,5>{0xabcdef01,0xffffffff,0,1,42}&&lab.nested_rejected&&ctx.r1.u64==sp&&ctx.r3.u64==r3&&ctx.r12.u64==r12&&static_cast<uint64_t>(ctx.lr)==lr;
   });
   lab={};lab.expected_handle=h;
   checked("Verified pre-send close callback",[&]{
     auto result=sdk::close_verified_xhttp_pre_send(1,h,c);
     return result.closed&&result.notification.status==sdk::CallbackStatus::dispatched&&lab.calls==1&&lab.args==std::array<Word,5>{h,0,0x800,h+4,4}&&lab.expected_payload&&lab.payload==h;
   });
   checked("Closed callback is one-shot",[&]{
     auto again=sdk::close_verified_xhttp_pre_send(1,h,c);auto stale=t.call(X(CloseHandle),{h});return !again.closed&&lab.calls==1&&!stale.value&&stale.error;
   });
   checked("Network completion does not invoke guest",[&]{
     auto h2=t.req("GET","/health");auto reg=t.call(X(SetStatusCallback),{h2,lab_callback_address,0x800,0});
     if(reg.error)return false;
     t.ok(X(SendRequest),{h2,0,0,0,0,0,0});auto st=t.wait(h2);
     // The old transport sample has a registered callback metadata address;
     // no automatic invocation is permitted by the SDK integration.
     auto done=st.state==rex_http::State::completed&&st.http_status==200&&lab.calls==1;
     t.ok(X(CloseHandle),{h2});return done&&lab.calls==1;
   });
   t.finish();
 }catch(const std::exception&e){message(e.what());report("Callback fixture exception",false);}
}

void raw_profile_tests(rex::memory::Memory& m,PPCContext& ctx,const std::string& ip,const std::string& dir){
 try{
  Test t(m,ctx);
  t.init(ip,8443,dir+"/ca.pem",true,true);
  report("Alternate async/secure-connect flag layout",true);
  auto h=t.req("GET","/health");
  lab={};
  checked("Unshifted callback registration",[&]{
    auto r=t.call(X(SetStatusCallback),{lab_callback_address,0xffffffffu,0x1234},false,h);
    t.put(0x600,4);
    return !r.error&&!r.value&&t.ok(X(QueryOption),{h,1,t.at(0x610),t.at(0x600)})==1&&t.get(0x610)==lab_callback_address;
  });
  checked("Unshifted options preserve security",[&]{
    t.put(0x610,8);auto keep=t.call(X(SetOption),{63,t.at(0x610),4},false,h);
    t.put(0x610,1000);auto timeout=t.call(X(SetOption),{6,t.at(0x610),4},false,h);
    t.put(0x610,0);auto redirect=t.call(X(SetOption),{89,t.at(0x610),4},false,h);
    auto unknown=t.call(X(SetOption),{12,t.at(0x610),4},false,h);
    return keep.value&&!keep.error&&timeout.value&&!timeout.error&&redirect.value&&!redirect.error&&!unknown.value&&unknown.error==50;
  });
  checked("Nullable read count, real bytes, no automatic callback",[&]{
    t.ok(X(SendRequest),{h,0,0,0,0,0,0x1234});auto st=t.wait(h);
    if(st.state!=rex_http::State::completed||st.http_status!=200)return false;
    t.ok(X(ReceiveResponse),{h,0});
    auto r=t.call(X(ReadData),{h,t.at(0x700),128,0});
    ObservationBatch batch;if(!sdk::take_network_observations(batch)||batch.overflow||r.error||!r.value)return false;
    for(const auto& e:batch.events)if(e.kind==ObservationKind::read_complete&&e.request==h){
      return e.bytes==11&&e.read_buffer==t.at(0x700)&&e.context==0x1234&&e.callback==lab_callback_address&&std::string(reinterpret_cast<char*>(m.TranslateVirtual(t.at(0x700))),11)=="NX-XHTTP-OK"&&lab.calls==0;
    }
    return false;
  });
  t.ok(X(CloseHandle),{h});t.finish();
 }catch(const std::exception&e){message(e.what());report("Alternate profile exception",false);}
}
}

static int worker(rex::Runtime& runtime,const std::string& ip,const std::string& dir){
 auto* ts=rex::runtime::ThreadState::Get();
 auto* th=XThread::Current();
 bool bound=ts&&th&&ts==th->thread_state()&&ts->memory()==runtime.memory();
 report("Real SDK thread/context bound",bound);if(!bound)return 1;
 auto& m=*runtime.memory();auto& ctx=*ts->context();
 checked("Disabled binding / LastError",[&]{Test t(m,ctx);auto r=t.call(X(Startup),{0,0});return !sdk::attach(Profile{})&&!r.value&&r.error==50;});
 auto run=[&](unsigned port,const char* ca,auto fn){Test t(m,ctx);t.init(ip,port,dir+"/"+ca);bool good=fn(t);t.finish();return good;};
 checked("Untrusted CA before valid",[&]{return run(8443,"other-ca.pem",[](Test&t){return t.tls_rejected();});});
 checked("SDK guest memory GET 200",[&]{return run(8443,"ca.pem",[](Test&t){return t.get_http("/health",200,"NX-XHTTP-OK");});});
 checked("SDK guest memory POST",[&]{return run(8443,"ca.pem",[](Test&t){return t.post();});});
 checked("HTTP 401 unchanged",[&]{return run(8443,"ca.pem",[](Test&t){return t.get_http("/denied",401,"DENIED");});});
 checked("HTTP 403 unchanged",[&]{return run(8443,"ca.pem",[](Test&t){return t.get_http("/forbidden",403,"FORBIDDEN");});});
 checked("Redirect not followed",[&]{return run(8443,"ca.pem",[](Test&t){return t.get_http("/redirect",302,"REDIRECT");});});
 checked("Untrusted CA after valid",[&]{return run(8443,"other-ca.pem",[](Test&t){return t.tls_rejected();});});
 checked("Wrong hostname rejected",[&]{return run(8444,"ca.pem",[](Test&t){return t.tls_rejected();});});
 checked("Wrong origin rejected",[&]{return run(8443,"ca.pem",[](Test&t){auto r=t.call(X(Connect),{t.s,t.text(0x200,"example.invalid"),8443,0});return !r.value&&r.error==50;});});
 checked("Invalid guest pointer rejected",[&]{return run(8443,"ca.pem",[](Test&t){auto r=t.call(X(Connect),{t.s,0xffffffffu,8443,0});return !r.value&&r.error==998;});});
 checked("Incorrect SDK memory base rejected",[&]{return run(8443,"ca.pem",[](Test&t){auto r=t.call(X(DoWork),{t.s,0},true);return !r.value&&r.error==998;});});
 checked("Detach restores fail-closed",[&]{Test t(m,ctx);auto r=t.call(X(Startup),{0,0});return !r.value&&r.error==50;});
 callback_tests(runtime,m,ctx,ip,dir);
 // Run only if the registered function table was initialized successfully.
 if(runtime.function_dispatcher()->GetFunction(lab_callback_address)==&synthetic_callback)raw_profile_tests(m,ctx,ip,dir);
 return failed?1:0;
}
static constexpr const char* exit_path="sdmc:/switch/rex-runtime-probe/exit-trace.txt";
static void exit_stage(const char* stage){if(auto* f=std::fopen(exit_path,"a")){std::fprintf(f,"%s\n",stage);std::fclose(f);}}
static void crt_stage(){exit_stage("atexit entered (unexpected normal-exit path)");}
extern "C" void userAppExit(){exit_stage("libnx userAppExit entered (before default services close)");}
static int run_probe(){
 consoleInit(nullptr);PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
 const std::string dir="sdmc:/switch/rex-runtime-probe";
 if(auto* f=std::fopen(exit_path,"w"))std::fclose(f);
 std::atexit(crt_stage);exit_stage("main entered");
 log_file=std::fopen((dir+"/result.txt").c_str(),"w");
 message("ReXGlue runtime callback probe v0.4 - no title code");
 {char b[100];u64 avail=0,used=0;auto ar=svcGetInfo(&avail,InfoType_TotalMemorySize,CUR_PROCESS_HANDLE,0);auto ur=svcGetInfo(&used,InfoType_UsedMemorySize,CUR_PROCESS_HANDLE,0);std::snprintf(b,sizeof b,"Applet type=%d total=%llu used=%llu rc=%x/%x",int(appletGetAppletType()),(unsigned long long)avail,(unsigned long long)used,unsigned(ar),unsigned(ur));message(b);}
 char ip[64]={};FILE*f=std::fopen((dir+"/host.txt").c_str(),"r");
 if(f){if(!std::fgets(ip,sizeof ip,f))ip[0]=0;std::fclose(f);}ip[std::strcspn(ip,"\r\n \t")]=0;
 in_addr addr{};bool ipv4=inet_pton(AF_INET,ip,&addr)==1;auto raw=ntohl(addr.s_addr);ipv4=ipv4&&((raw>>24)==10||(raw>>20)==0xac1||(raw>>16)==0xc0a8);
 report("Private IPv4 configuration",ipv4);
 if(ipv4){
  auto rc=socketInitializeDefault();bool net=R_SUCCEEDED(rc);report("Socket service",net);
  if(net){
   try{
    message("Initializing real SDK (tool mode, no GPU)...");
    exit_stage("initial console present begin");consoleUpdate(nullptr);exit_stage("initial console present returned");
    rex::Runtime runtime(std::filesystem::path{});
    rex::RuntimeConfig config;config.tool_mode=true;
    bool ready=runtime.Setup(std::move(config))==0;report("Runtime::Setup",ready);
    if(ready){
     std::atomic_bool start{false};
     auto thread=rex::system::object_ref<rex::system::XHostThread>(new rex::system::XHostThread(runtime.kernel_state(),128*1024,0,[&](){while(!start.load(std::memory_order_acquire))svcSleepThread(1000000);return worker(runtime,ip,dir);}));
     bool created=thread->Create()==0;report("SDK XHostThread created",created);
     if(created){message("Waiting for SDK hardware results (details saved to result.txt)...");
      exit_stage("worker status present begin");consoleUpdate(nullptr);exit_stage("worker status present returned");
      console_messages.store(false,std::memory_order_release);start.store(true,std::memory_order_release);
      auto result=thread->Wait(0,0,0,nullptr);console_messages.store(true,std::memory_order_release);report("SDK thread joined",result==0);}
     thread.reset();exit_stage("SDK thread released");
     runtime.Shutdown();message("SDK shutdown returned");exit_stage("Runtime::Shutdown returned");
    }
   }catch(const std::exception&e){message(e.what());report("SDK setup/worker exception",false);}
   exit_stage("Runtime destructor returned");socketExit();exit_stage("socketExit returned");
  }
 }
 char summary[96];std::snprintf(summary,sizeof summary,"Observed: %u PASS, %u FAIL (expected 32 PASS)",passed,failed);message(summary);
 if(passed!=32||failed)message("INCOMPLETE - inspect result.txt");else message("ALL SDK RUNTIME CHECKS PASSED");
 if(log_file){std::fclose(log_file);log_file=nullptr;}
 exit_stage("result.txt closed");message("Press + to exit. Full results: result.txt");
 // Present the static final screen exactly once. No further framebuffer dequeue
 // during the idle loop; the prior physical logs reported BadGfxDequeueBuffer.
 exit_stage("final console present begin");consoleUpdate(nullptr);exit_stage("final console present returned");
 exit_stage("waiting for + (no redraw)");
 while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus){exit_stage("plus pressed");break;}svcSleepThread(16666667);}
 exit_stage("applet loop returned");consoleExit(nullptr);exit_stage("consoleExit returned; returning from probe");return failed||passed!=32;
}

// The pinned ReXGlue SDK windowed_app_main_switch.cpp uses libnx's applet
// exit path after explicit cleanup. Returning from main invokes its fatal
// atexit hook and is not a normal SDK exit. Preserve all crash hooks.
extern "C" {
 extern u32 __nx_applet_exit_mode;
 NX_NORETURN void __libnx_exit(int rc);
}
int main(){
 const int result=run_probe(); // all local objects destroyed before exiting
 exit_stage("probe scope destroyed");
 std::fflush(nullptr);
 __nx_applet_exit_mode=1;
 exit_stage("requesting orderly libnx applet exit");
 __libnx_exit(result);
}
