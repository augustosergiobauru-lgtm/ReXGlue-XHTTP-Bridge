#include "runtime_http.hpp"
#include <cassert>
#include <iostream>
#include <thread>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <algorithm>
#include <filesystem>
#include <fstream>
using namespace rex_http;
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}assert(rejected);}
void passed(const char* s){std::cout<<"PASS "<<s<<'\n';}
bool done(State s){return s==State::completed||s==State::failed||s==State::cancelled;}
void wait(Runtime& r,Handle h){
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!done(r.status(h).state)){assert(std::chrono::steady_clock::now()<end);r.poll(30);}
}
int main(int argc,char**argv){
    assert(argc==4);
    std::string base=argv[1];Options opts;opts.ca_file=argv[2];opts.connect_timeout_ms=1000;opts.timeout_ms=2000;
    Runtime r;
    auto p=Runtime::parse_https_url(base+"/foo?q=1");assert(p.host=="localhost"&&p.path=="/foo"&&p.query=="q=1");assert(Runtime::build_https_url(p)==base+"/foo?q=1");passed("HTTPS URL parse/build");
    rejects([&]{Runtime::parse_https_url("http://localhost");});
    rejects([&]{Runtime::parse_https_url("https://user:pass@localhost");});
    rejects([&]{Runtime::parse_https_url("https://localhost/#fragment");});passed("reject HTTP, userinfo, fragment");
    auto s=r.open_session(opts);auto c=r.connect(s,base);
    rejects([&]{r.connect(s,base+"/path");});rejects([&]{r.open_request(c,"GET","//other.test");});rejects([&]{r.open_request(c,"GET","/\\other.test");});passed("origin boundaries");
    auto h=r.open_request(c,"GET","/ok");assert(r.status(h).state==State::created);rejects([&]{r.read(h,2);});
    r.send(h);rejects([&]{r.send(h);});wait(r,h);assert(r.status(h).state==State::completed&&r.status(h).http_status==200);passed("request lifecycle");
    assert(r.read(h,2)=="ab"&&r.read(h,24)=="cdef"&&r.read(h,1).empty());passed("incremental read and EOF");
    assert(r.headers(h).find("X-Lab: fixture")!=std::string::npos);passed("response headers");
    auto post=r.open_request(c,"POST","/echo");r.write(post,"abc",3);r.write(post,"def",3);r.add_header(post,"Content-Type","application/octet-stream");
    r.send(post);wait(r,post);assert(r.status(post).http_status==200&&r.read(post,10)=="abcdef");passed("POST buffered writes");
    auto head=r.open_request(c,"HEAD","/ok");r.send(head);wait(r,head);assert(r.status(head).http_status==200&&r.read(head,2).empty());passed("HEAD request");
    auto rejected=r.open_request(c,"GET","/denied");r.send(rejected);wait(r,rejected);assert(r.status(rejected).state==State::completed&&r.status(rejected).http_status==401&&r.headers(rejected).find("WWW-Authenticate")!=std::string::npos);passed("401 unchanged");
    auto forbidden=r.open_request(c,"GET","/forbidden");r.send(forbidden);wait(r,forbidden);assert(r.status(forbidden).http_status==403);passed("403 unchanged");
    auto rd=r.open_request(c,"GET","/redirect");r.send(rd);wait(r,rd);assert(r.status(rd).http_status==302&&r.headers(rd).find("Location")!=std::string::npos);passed("redirect stays explicit");
    auto injection=r.open_request(c,"GET","/ok");rejects([&]{r.add_header(injection,"Bad","a\r\nX-Bad: x");});rejects([&]{r.add_header(injection,"Host","other");});rejects([&]{r.add_header(injection,"Content-Length","100");});passed("header injection and framing rejected");
    auto auth=r.open_request(c,"GET","/auth");r.add_header(auth,"Authorization","Bearer fixture-only");r.send(auth);wait(r,auth);assert(r.status(auth).http_status==200&&r.read(auth,10)=="valid");passed("caller-supplied fixture auth header transmitted");
    auto x=r.open_request(c,"GET","/slow");auto y=r.open_request(c,"GET","/ok");r.send(x);r.send(y);wait(r,y);wait(r,x);assert(r.status(x).http_status==200&&r.status(y).http_status==200);passed("concurrent transfers");
    auto events=r.take_events();assert(std::any_of(events.begin(),events.end(),[&](auto e){return e.request==x&&e.status.state==State::completed;}));assert(r.take_events().empty());passed("completion event queue");
    auto t=r.open_request(c,"GET","/slow");r.set_timeouts(t,50,80);r.send(t);wait(r,t);assert(r.status(t).state==State::failed&&r.status(t).transport_error!=0);passed("timeout fails closed");
    auto cancel=r.open_request(c,"GET","/slow");r.send(cancel);r.cancel(cancel);assert(r.status(cancel).state==State::cancelled);rejects([&]{r.read(cancel,4);});passed("cancellation");
    auto small=opts;small.max_response_bytes=16;auto s2=r.open_session(small);auto c2=r.connect(s2,base);auto overflow=r.open_request(c2,"GET","/big");r.send(overflow);wait(r,overflow);assert(r.status(overflow).state==State::failed&&r.status(overflow).received_bytes<=16);rejects([&]{r.read(overflow,20);});passed("bounded response");
    auto wrong=base;wrong.replace(wrong.find("localhost"),9,"127.0.0.1");auto cw=r.connect(s,wrong);auto hw=r.open_request(cw,"GET","/ok");r.send(hw);wait(r,hw);assert(r.status(hw).state==State::failed&&r.status(hw).http_status==0);passed("wrong server name rejected");
    auto untrusted_opts=opts;untrusted_opts.ca_file=argv[3];auto su=r.open_session(untrusted_opts);auto cu=r.connect(su,base);auto hu=r.open_request(cu,"GET","/ok");r.send(hu);wait(r,hu);assert(r.status(hu).state==State::failed&&r.status(hu).http_status==0);passed("untrusted certificate rejected");
    // Reuse one runtime and one CA pathname to catch accidental trust caching.
    namespace fs=std::filesystem;
    const auto scratch=fs::path(argv[2]).parent_path();
    const auto rotating=scratch/"rotating-fixture.pem";
    fs::copy_file(argv[2],rotating,fs::copy_options::overwrite_existing);
    auto rotating_opts=opts;rotating_opts.ca_file=rotating.string();
    auto rotating_session=r.open_session(rotating_opts);
    auto rotating_connection=r.connect(rotating_session,base);
    auto make_rotating=[&]{return r.open_request(rotating_connection,"GET","/ok");};
    auto valid=make_rotating();r.send(valid);wait(r,valid);
    assert(r.status(valid).state==State::completed&&r.status(valid).http_status==200);
    fs::copy_file(argv[3],rotating,fs::copy_options::overwrite_existing);
    auto invalid=make_rotating();r.send(invalid);wait(r,invalid);
    assert(r.status(invalid).state==State::failed&&r.status(invalid).http_status==0&&r.status(invalid).transport_error!=0);
    fs::copy_file(argv[2],rotating,fs::copy_options::overwrite_existing);
    auto restored=make_rotating();r.send(restored);wait(r,restored);
    assert(r.status(restored).state==State::completed&&r.status(restored).http_status==200);
    passed("same-path CA rotation rejects previous trust and restores valid trust");

    auto good_concurrent=r.open_request(c,"GET","/slow");
    auto bad_concurrent=r.open_request(cu,"GET","/ok");
    r.send(good_concurrent);r.send(bad_concurrent);wait(r,bad_concurrent);wait(r,good_concurrent);
    assert(r.status(good_concurrent).state==State::completed&&r.status(good_concurrent).http_status==200);
    assert(r.status(bad_concurrent).state==State::failed&&r.status(bad_concurrent).http_status==0);
    passed("simultaneous trusted and untrusted requests remain isolated");

    const auto missing=scratch/"missing-fixture.pem", empty=scratch/"empty-fixture.pem", huge=scratch/"oversized-fixture.pem";
    {std::ofstream f(empty);}
    {std::ofstream f(huge,std::ios::binary);f<<std::string(256*1024+1,'x');}
    for(const auto& path:{missing,empty,huge}){
        auto bad_opts=opts;bad_opts.ca_file=path.string();
        auto sb=r.open_session(bad_opts);auto cb=r.connect(sb,base);
        auto hb=r.open_request(cb,"GET","/ok");
        rejects([&]{r.send(hb);});
        assert(r.status(hb).state==State::failed&&r.status(hb).http_status==0);
        rejects([&]{r.read(hb,4);});
        r.close(hb);r.close(cb);r.close(sb);
    }
    passed("missing, empty and oversized explicit CA fail closed before transfer");
    std::atomic<bool> blocked=false;std::thread other([&]{try{r.status(h);}catch(const std::logic_error&){blocked=true;}});other.join();assert(blocked);passed("thread ownership");
    r.close(s);assert(r.status(h).http_status==200);
    rejects([&]{r.connect(s,base);});rejects([&]{r.close(s);});
    r.close(c);assert(r.status(h).http_status==200);
    rejects([&]{r.open_request(c,"GET","/ok");});r.close(h);
    rejects([&]{r.status(h);});passed("independent closure and stale handles");
    r.close(s2);r.close(su);std::cout<<"ALL TESTS PASSED\n";
}

