#include "xhttp_bridge.hpp"
#include <cstdio>
#include <cstring>
#include <array>
#include <chrono>
#include <stdexcept>
#include <string>
#include <fstream>
#include <sstream>
#include <initializer_list>
#include <curl/curl.h>
#include <arpa/inet.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
using namespace rex_xhttp;
static FILE *logfile=nullptr;
static int failures=0;
static void report(const char* name,bool ok){
 std::printf("%s: %s\n",name,ok?"PASS":"FAIL");
 if(logfile){std::fprintf(logfile,"%s: %s\n",name,ok?"PASS":"FAIL");std::fflush(logfile);}
 if(!ok)++failures;
#ifdef __SWITCH__
 consoleUpdate(nullptr);
#endif
}
struct Memory final:GuestMemory{
 std::array<unsigned char,8192> data{};
 bool readable(Word a,std::size_t n) const noexcept override{return a>=0x100&&a<=data.size()&&n<=data.size()-a;}
 bool writable(Word a,std::size_t n) const noexcept override{return readable(a,n);}
 bool executable(Word a) const noexcept override{return a==0x1000;} // synthetic address only
 void read(Word a,void* o,std::size_t n) const override{if(!readable(a,n))throw std::runtime_error("read");std::memcpy(o,data.data()+a,n);}
 void write(Word a,const void* o,std::size_t n) override{if(!writable(a,n))throw std::runtime_error("write");std::memcpy(data.data()+a,o,n);}
 Word text(Word a,const std::string&s){write(a,s.c_str(),s.size()+1);return a;}
 Word get(Word a){Word x=0;for(int i=0;i<4;i++)x=(x<<8)|data[a+i];return x;}
 void put(Word a,Word x){for(int i=3;i>=0;i--){data[a+i]=x&255;x>>=8;}}
};
static Profile profile(const std::string& ip,int port,const std::string& ca){
 Profile p;p.enabled=true;p.allowed_origin="https://"+ip+":"+std::to_string(port);p.tls.ca_file=ca;p.tls.connect_timeout_ms=3000;p.tls.timeout_ms=7000;p.observe_transport=true;p.streaming_upload=true;return p;
}
struct Test {
 Memory m; Bridge b; Word s=0,c=0;
 explicit Test(Profile p):b(std::move(p)){}
 rex_xhttp::Result call(Word o,std::initializer_list<Word> args={}){
  Registers r{};r[3]=1;r[12]=0x12345678;unsigned i=4;
  for(Word a:args)r[i++]=a;
  auto v=b.dispatch(o,r,m);if(r[3]!=v.value||r[12]!=0x12345678)throw std::runtime_error("register preservation");
  return v;
 }
 Word ok(Word o,std::initializer_list<Word> a={}){
  auto v=call(o,a);if(v.error!=Error::none)throw std::runtime_error("dispatch "+std::to_string(o)+" err "+std::to_string(int(v.error))+" curl "+std::to_string(v.transport_error));return v.value;
 }
 void init(const std::string& ip,int port){
  ok(0xc9,{0,0});s=ok(0xcb,{m.text(0x100,"nx-xhttp-probe"),1,0,0,0});
  c=ok(0xcd,{s,m.text(0x200,ip),Word(port),0});
 }
 Word req(const char* method,const char* path){return ok(0xcf,{c,m.text(0x300,method),m.text(0x400,path),0,0,0,0x00800000});}
 rex_http::Status wait(Word h){
  auto end=std::chrono::steady_clock::now()+std::chrono::seconds(9);
  while(std::chrono::steady_clock::now()<end){ok(0xd8,{s,50});for(auto&e:b.take_completions())if(e.request==h)return e.status;}
  throw std::runtime_error("completion timeout");
 }
 Word status(Word h){m.put(0x600,4);ok(0xd3,{h,0x20000013,0,0x610,0x600,0});if(m.get(0x600)!=4)throw std::runtime_error("status length");return m.get(0x610);}
 std::string body(Word h){ok(0xd4,{h,0x700,128,0x680});auto n=m.get(0x680);if(n>128)throw std::runtime_error("body size");return std::string(reinterpret_cast<char*>(m.data.data()+0x700),n);}
 bool get(const char* path,int code,const char* expected){
  auto h=req("GET",path);ok(0xd1,{h,0,0,0,0,0,0});
  auto v=wait(h);bool good=v.state==rex_http::State::completed&&v.http_status==code;
  if(good){good=ok(0xd2,{h,0})==1&&status(h)==Word(code)&&body(h)==expected;}
  ok(0xcc,{h});return good;
 }
 bool post(){auto h=req("POST","/echo");m.text(0x900,"hello");ok(0xd1,{h,0,0,0x900,2,5,0});m.text(0x950,"llo");ok(0xd5,{h,0x950,3,0x680});bool written=m.get(0x680)==3;
  auto v=wait(h);bool good=written&&v.state==rex_http::State::completed&&v.http_status==200&&ok(0xd2,{h,0})==1&&body(h)=="hello";ok(0xcc,{h});return good;}
 bool rejected_tls(){
  auto h=req("GET","/health");ok(0xd1,{h,0,0,0,0,0,0});auto v=wait(h);
  auto r=call(0xd2,{h,0});bool rejected=v.state==rex_http::State::failed&&v.http_status==0&&v.transport_error==CURLE_PEER_FAILED_VERIFICATION&&r.error==Error::transport_failure;
  std::printf("  TLS code %d, HTTP %ld, state %d\n",v.transport_error,v.http_status,int(v.state));
  if(logfile)std::fprintf(logfile,"  TLS code %d, HTTP %ld, state %d\n",v.transport_error,v.http_status,int(v.state));
  ok(0xcc,{h});return rejected;
 }
};
template<class F> void checked(const char* name,F f){try{report(name,f());}catch(const std::exception&e){std::printf("  %s\n",e.what());if(logfile)std::fprintf(logfile,"  %s\n",e.what());report(name,false);}}
static int run(const std::string& ip,const std::string& dir){
 struct in_addr a{};if(inet_pton(AF_INET,ip.c_str(),&a)!=1){report("IPv4 config",false);return 1;}
 report("IPv4 config",true);
 const char* version=curl_version();
 std::printf("TLS backend: %.110s\n",version);
 if(logfile)std::fprintf(logfile,"TLS backend: %s\n",version);
 checked("Distinct CA files",[&]{
  auto read=[](const std::string& path){std::ifstream f(path,std::ios::binary);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("CA not readable");return s.str();};
  auto a=read(dir+"/ca.pem"),b=read(dir+"/other-ca.pem");
  auto hash=[](const std::string& x){uint32_t h=2166136261u;for(unsigned char c:x)h=(h^c)*16777619u;return h;};
  std::printf("  CA %zu/%08x OTHER %zu/%08x\n",a.size(),hash(a),b.size(),hash(b));
  if(logfile)std::fprintf(logfile,"  CA %zu/%08x OTHER %zu/%08x\n",a.size(),hash(a),b.size(),hash(b));
  return !a.empty()&&!b.empty()&&a!=b;
 });
 checked("Bridge disabled by default",[]{Test t(Profile{});return t.call(0xc9,{0,0}).error==Error::unsupported;});
 auto make=[&](int port,const char* ca){return profile(ip,port,dir+"/"+ca);};
 checked("Untrusted CA before valid",[&]{Test t(make(8443,"other-ca.pem"));t.init(ip,8443);return t.rejected_tls();});
 checked("HTTPS 200 and body",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.get("/health",200,"NX-XHTTP-OK");});
 checked("HTTPS POST stream",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.post();});
 checked("HTTP 401 unchanged",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.get("/denied",401,"DENIED");});
 checked("HTTP 403 unchanged",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.get("/forbidden",403,"FORBIDDEN");});
 checked("HTTP redirect not followed",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.get("/redirect",302,"REDIRECT");});
 checked("Untrusted CA after valid",[&]{Test t(make(8443,"other-ca.pem"));t.init(ip,8443);return t.rejected_tls();});
 checked("Wrong TLS hostname rejected",[&]{Test t(make(8444,"ca.pem"));t.init(ip,8444);return t.rejected_tls();});
 checked("Different origin rejected",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);auto r=t.call(0xcd,{t.s,t.m.text(0x200,"example.invalid"),8443,0});return r.error==Error::unsupported;});
 checked("Invalid guest pointer rejected",[&]{Test t(make(8443,"ca.pem"));t.init(ip,8443);return t.call(0xcd,{t.s,0xffffffffu,8443,0}).error==Error::invalid_memory;});
 std::printf("Total: %d/13 PASS\n",13-failures);
 if(logfile)std::fprintf(logfile,"Total: %d/13 PASS\n",13-failures);
 return failures?1:0;
}
int main(int argc,char**argv){
#ifdef __SWITCH__
 (void)argc;(void)argv;consoleInit(nullptr);PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
 const std::string dir="sdmc:/switch/xhttp-probe";logfile=std::fopen((dir+"/result.txt").c_str(),"w");
 std::printf("NX XHTTP Probe v0.3 - legacy TLS isolation\n");
 auto rc=socketInitializeDefault();int ret=1;
 if(R_SUCCEEDED(rc)){
  FILE*f=std::fopen((dir+"/host.txt").c_str(),"r");char ip[64]={};
  if(f){if(!std::fgets(ip,sizeof(ip),f))ip[0]=0;std::fclose(f);}ip[std::strcspn(ip,"\r\n \t")]=0;
  ret=run(ip,dir);socketExit();
 }else report("socket initialization",false);
 if(logfile)std::fclose(logfile);
 std::puts("Finished. Press + to exit.");
 while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;consoleUpdate(nullptr);}
 consoleExit(nullptr);return ret;
#else
 if(argc!=3){std::fprintf(stderr,"usage: probe IP CONFIG_DIR\n");return 2;}return run(argv[1],argv[2]);
#endif
}
