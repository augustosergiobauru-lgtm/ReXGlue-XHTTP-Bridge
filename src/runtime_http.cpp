#include "runtime_http.hpp"
#include <curl/curl.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <limits>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>

namespace rex_http {
namespace {
constexpr std::size_t max_handles=128, max_headers=65536, max_upload=1024*1024, max_events=256;
void require(bool condition,const char* why){ if(!condition) throw std::invalid_argument(why); }
void check(CURLcode code){ if(code!=CURLE_OK) throw std::runtime_error(curl_easy_strerror(code)); }
void check(CURLMcode code){ if(code!=CURLM_OK) throw std::runtime_error(curl_multi_strerror(code)); }
void check(CURLUcode code){ if(code!=CURLUE_OK) throw std::invalid_argument("invalid HTTPS URL component"); }
template<class T> void set(CURL* c,CURLoption opt,T v){check(curl_easy_setopt(c,opt,v));}
struct Global {
    Global(){check(curl_global_init(CURL_GLOBAL_DEFAULT));}
    ~Global(){curl_global_cleanup();}
};
void global_init(){static Global global; (void)global;}
struct UrlDeleter {void operator()(CURLU* p)const{curl_url_cleanup(p);}};
using Url=std::unique_ptr<CURLU,UrlDeleter>;
Url make_url(){global_init();Url u(curl_url());if(!u)throw std::bad_alloc();return u;}
std::string part(CURLU* u,CURLUPart p,bool optional=false) {
    char* out=nullptr;
    auto code=curl_url_get(u,p,&out,0);
    if(optional&&(code==CURLUE_NO_PORT||code==CURLUE_NO_QUERY||code==CURLUE_NO_USER||code==CURLUE_NO_PASSWORD||code==CURLUE_NO_FRAGMENT||code==CURLUE_NO_OPTIONS)) return {};
    check(code);
    std::unique_ptr<char,decltype(&curl_free)> guard(out,&curl_free);
    return out?out:"";
}
bool exists(CURLU* u,CURLUPart p) {
    char* out=nullptr;auto rc=curl_url_get(u,p,&out,0);if(out)curl_free(out);
    if(rc==CURLUE_OK)return true;
    if(rc==CURLUE_NO_USER||rc==CURLUE_NO_PASSWORD||rc==CURLUE_NO_FRAGMENT||rc==CURLUE_NO_OPTIONS)return false;
    check(rc); return false;
}
void validate_options(const Options& o){
    require(o.connect_timeout_ms>0&&o.timeout_ms>=o.connect_timeout_ms&&o.timeout_ms<=120000,"invalid timeout");
    require(o.max_response_bytes>0&&o.max_response_bytes<=16*1024*1024,"invalid response cap");
    require(o.ca_file.find('\0')==std::string::npos,"invalid CA path");
}
bool bad_text(const std::string& s){return std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
bool terminal(State s){return s==State::completed||s==State::failed||s==State::cancelled;}
std::string lower(std::string s){for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
bool token(const std::string& s){
    return !s.empty()&&std::all_of(s.begin(),s.end(),[](unsigned char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
          (c!=0&&std::string("!#$%&'*+-.^_`|~").find(char(c))!=std::string::npos);
    });
}
}
UrlParts Runtime::parse_https_url(const std::string& url) {
    require(!bad_text(url)&&url.size()<=8192,"invalid URL");
    auto u=make_url();check(curl_url_set(u.get(),CURLUPART_URL,url.c_str(),CURLU_DISALLOW_USER));
    require(part(u.get(),CURLUPART_SCHEME)=="https","HTTPS required");
    require(!exists(u.get(),CURLUPART_USER)&&!exists(u.get(),CURLUPART_PASSWORD)&&!exists(u.get(),CURLUPART_FRAGMENT),"userinfo/fragment forbidden");
    auto h=part(u.get(),CURLUPART_HOST);require(!h.empty(),"host required");
    return {h,part(u.get(),CURLUPART_PORT,true),part(u.get(),CURLUPART_PATH),part(u.get(),CURLUPART_QUERY,true)};
}
std::string Runtime::build_https_url(const UrlParts& p) {
    require(!p.host.empty()&&p.host.size()<1024&&!bad_text(p.host)&&!bad_text(p.port)&&!bad_text(p.path)&&!bad_text(p.query),"invalid URL component");
    require(!p.path.empty()&&p.path.front()=='/'&&p.path.rfind("//",0)!=0&&p.path.find_first_of("?#\\")==std::string::npos,"invalid path");
    auto u=make_url();
    check(curl_url_set(u.get(),CURLUPART_SCHEME,"https",0));
    check(curl_url_set(u.get(),CURLUPART_HOST,p.host.c_str(),0));
    if(!p.port.empty())check(curl_url_set(u.get(),CURLUPART_PORT,p.port.c_str(),0));
    check(curl_url_set(u.get(),CURLUPART_PATH,p.path.c_str(),0));
    if(!p.query.empty())check(curl_url_set(u.get(),CURLUPART_QUERY,p.query.c_str(),0));
    auto result=part(u.get(),CURLUPART_URL);auto validated=parse_https_url(result);
    require(lower(validated.host)==lower(p.host),"host changed");return result;
}
struct Runtime::Impl {
    struct Session{Options opts;};
    struct Connection{UrlParts origin;Options opts;};
    struct Request {
        Handle parent=0;
        Options opts;
        std::string url,method,upload,body,header_data;
        std::vector<std::string> header_lines;
        std::size_t offset=0, header_bytes=0;
        Status stat;
        CURL* easy=nullptr;
        curl_slist* list=nullptr;
        bool added=false;
        bool streaming=false, paused=false, no_reuse=false;
        std::size_t upload_total=0, upload_offset=0;
        long receive_idle_ms=0;
        bool receive_clock=false;
        std::chrono::steady_clock::time_point last_rx{};
        std::size_t last_rx_size=0;
        ~Request(){if(easy)curl_easy_cleanup(easy);if(list)curl_slist_free_all(list);}
    };
    std::thread::id owner=std::this_thread::get_id();
    CURLM* multi=nullptr;
    Handle next=1;
    std::unordered_map<Handle,Session> sessions;
    std::unordered_map<Handle,Connection> connections;
    std::unordered_map<Handle,std::unique_ptr<Request>> requests;
    std::vector<Event> events;
    Impl(){global_init();multi=curl_multi_init();if(!multi)throw std::bad_alloc();}
    ~Impl(){
        for(auto& e:requests)if(e.second->added)curl_multi_remove_handle(multi,e.second->easy);
        requests.clear();curl_multi_cleanup(multi);
    }
    void thread()const{if(owner!=std::this_thread::get_id())throw std::logic_error("runtime thread mismatch");}
    Handle alloc(){require(sessions.size()+connections.size()+requests.size()<max_handles,"handle limit");require(next!=std::numeric_limits<Handle>::max(),"handle exhaustion");return next++;}
    Request& req(Handle h) const {auto i=requests.find(h);require(i!=requests.end(),"invalid request");return *i->second;}
    static size_t write_cb(char* data,size_t size,size_t count,void* arg) noexcept {
        auto& r=*static_cast<Request*>(arg);
        if(size && count>(r.opts.max_response_bytes-r.body.size())/size)return 0;
        auto n=size*count;
        try{r.body.append(data,n);return n;}catch(...){return 0;}
    }
    static size_t header_cb(char* data,size_t size,size_t count,void* arg) noexcept {
        auto& r=*static_cast<Request*>(arg);
        if(size && count>(max_headers-r.header_data.size())/size)return 0;
        auto n=size*count;
        try{r.header_data.append(data,n);return n;}catch(...){return 0;}
    }
    static size_t read_cb(char* out,size_t size,size_t count,void* arg) noexcept {
        auto& r=*static_cast<Request*>(arg);
        if(size && count>std::numeric_limits<size_t>::max()/size)return CURL_READFUNC_ABORT;
        auto n=std::min(size*count,r.upload.size()-r.upload_offset);
        if(n){std::copy_n(r.upload.data()+r.upload_offset,n,out);r.upload_offset+=n;return n;}
        if(r.upload_offset==r.upload_total)return 0;
        r.paused=true;return CURL_READFUNC_PAUSE;
    }
    static int progress(void* arg,curl_off_t,curl_off_t,curl_off_t,curl_off_t uploaded) noexcept {
        auto& r=*static_cast<Request*>(arg);
        if(!r.receive_idle_ms)return 0;
        // Conservative receive-idle subset: after TLS pretransfer and the
        // declared upload is sent, measure inactivity including header wait.
        double pretransfer=0;
        if(curl_easy_getinfo(r.easy,CURLINFO_PRETRANSFER_TIME,&pretransfer)!=CURLE_OK||
           pretransfer<=0||uploaded<curl_off_t(r.streaming?r.upload_total:r.upload.size()))return 0;
        const auto now=std::chrono::steady_clock::now();
        const auto got=r.header_data.size()+r.body.size();
        if(!r.receive_clock||got!=r.last_rx_size){
            r.receive_clock=true;r.last_rx=now;r.last_rx_size=got;return 0;
        }
        return std::chrono::duration_cast<std::chrono::milliseconds>(now-r.last_rx).count()>=r.receive_idle_ms?1:0;
    }
    void event(Handle id,Request& r){
        // The queue is bounded. Latest status remains available via status().
        if(events.size()==max_events)events.erase(events.begin());
        events.push_back({id,r.stat});
    }
    static void measure(Request& r) {
        if(r.easy){
            curl_off_t uploaded=0;
            if(curl_easy_getinfo(r.easy,CURLINFO_SIZE_UPLOAD_T,&uploaded)==CURLE_OK&&uploaded>=0)
                r.stat.uploaded_bytes=static_cast<std::size_t>(uploaded);
        }
        r.stat.received_header_bytes=r.header_data.size();
        r.stat.received_bytes=r.body.size();
    }
    void finish(Handle id,Request& r,State s,CURLcode code) {
        measure(r);
        if(r.added){check(curl_multi_remove_handle(multi,r.easy));r.added=false;}
        if(r.easy){
            curl_easy_getinfo(r.easy,CURLINFO_RESPONSE_CODE,&r.stat.http_status);
            curl_easy_getinfo(r.easy,CURLINFO_TOTAL_TIME,&r.stat.elapsed_seconds);
            curl_easy_cleanup(r.easy);r.easy=nullptr;
        }
        if(r.list){curl_slist_free_all(r.list);r.list=nullptr;}
        r.stat.state=s;r.stat.transport_error=int(code);r.stat.received_bytes=r.body.size();
        event(id,r);
    }
};
Runtime::Runtime():impl_(std::make_unique<Impl>()){}
Runtime::~Runtime()=default;
Handle Runtime::open_session(Options options) {
    auto& i=*impl_;i.thread();validate_options(options);auto h=i.alloc();i.sessions.emplace(h,Impl::Session{std::move(options)});return h;
}
Handle Runtime::connect(Handle session,const std::string& https_origin) {
    auto& i=*impl_;i.thread();require(i.sessions.count(session)!=0,"invalid session");
    auto parts=parse_https_url(https_origin);require(parts.path=="/"&&parts.query.empty(),"connection requires HTTPS origin");
    auto h=i.alloc();i.connections.emplace(h,Impl::Connection{std::move(parts),i.sessions.at(session).opts});return h;
}
Handle Runtime::open_request(Handle connection,const std::string& method,const std::string& path) {
    auto& i=*impl_;i.thread();auto it=i.connections.find(connection);require(it!=i.connections.end(),"invalid connection");
    require(method=="GET"||method=="POST"||method=="HEAD"||method=="PUT"||method=="PATCH"||method=="DELETE","method unsupported");
    require(!path.empty()&&path.front()=='/'&&path.rfind("//",0)!=0&&path.find_first_of("#\\")==std::string::npos&&!bad_text(path)&&path.size()<8192,"invalid request target");
    auto p=it->second.origin;auto q=path.find('?');p.path=path.substr(0,q);if(q!=std::string::npos)p.query=path.substr(q+1);
    auto r=std::make_unique<Impl::Request>();r->parent=connection;r->opts=it->second.opts;r->url=build_https_url(p);r->method=method;
    auto h=i.alloc();i.requests.emplace(h,std::move(r));return h;
}
void Runtime::add_header(Handle h,const std::string& name,const std::string& value) {
    auto& i=*impl_;i.thread();auto& r=i.req(h);require(r.stat.state==State::created,"request already submitted");
    auto key=lower(name);require(token(name)&&!bad_text(value),"invalid header");
    require(key!="host"&&key!="content-length"&&key!="transfer-encoding"&&key!="connection"&&key!="proxy-authorization"&&key!="proxy-connection","transport-managed header");
    require(name.size()<=1024&&value.size()<=8192&&name.size()+value.size()+2<=max_headers-r.header_bytes,"header limit");
    r.header_lines.push_back(name+": "+value);r.header_bytes+=name.size()+value.size()+2;
}
void Runtime::write(Handle h,const void* data,std::size_t n){
    auto& i=*impl_;i.thread();auto& r=i.req(h);require((r.stat.state==State::created||(r.stat.state==State::active&&r.streaming))&&r.method!="GET"&&r.method!="HEAD","request cannot accept body");
    const auto limit=r.streaming?r.upload_total:max_upload;
    require(n<=limit-r.upload.size()&&(data||!n),"upload limit/invalid pointer");
    if(n)r.upload.append(static_cast<const char*>(data),n);
    if(n&&r.paused){
        r.paused=false;
        auto result=curl_easy_pause(r.easy,CURLPAUSE_CONT);
        if(result!=CURLE_OK){i.finish(h,r,State::failed,result);check(result);}
    }
}
void Runtime::set_timeouts(Handle h,long connect_ms,long total_ms){
    auto& i=*impl_;i.thread();auto& r=i.req(h);require(r.stat.state==State::created,"request already submitted");
    auto o=r.opts;o.connect_timeout_ms=connect_ms;o.timeout_ms=total_ms;validate_options(o);r.opts=std::move(o);
}
void Runtime::set_receive_idle_timeout(Handle h,long ms){
    auto& i=*impl_;i.thread();auto& r=i.req(h);
    require(r.stat.state==State::created&&ms>0&&ms<=120000,"invalid receive idle timeout");
    r.receive_idle_ms=ms;
}
void Runtime::set_no_reuse(Handle h){
    auto& i=*impl_;i.thread();auto& r=i.req(h);
    require(r.stat.state==State::created,"request already submitted");r.no_reuse=true;
}
void Runtime::send_stream(Handle h,std::size_t total){
    auto& i=*impl_;i.thread();auto& r=i.req(h);
    require(r.stat.state==State::created&&!r.streaming&&r.method!="GET"&&r.method!="HEAD"&&
            total>r.upload.size()&&total<=max_upload,"invalid streaming upload");
    r.streaming=true;r.upload_total=total;send(h);
}
void Runtime::send(Handle h){
    auto& i=*impl_;i.thread();auto& r=i.req(h);require(r.stat.state==State::created,"request already submitted");
    r.easy=curl_easy_init();if(!r.easy)throw std::bad_alloc();
    try{
        auto* c=r.easy;
        set(c,CURLOPT_URL,r.url.c_str());set(c,CURLOPT_PROXY,"");set(c,CURLOPT_FOLLOWLOCATION,0L);
#if LIBCURL_VERSION_NUM >= 0x075500
        set(c,CURLOPT_PROTOCOLS_STR,"https");
#else
        set(c,CURLOPT_PROTOCOLS,long(CURLPROTO_HTTPS));
#endif
        set(c,CURLOPT_SSL_VERIFYPEER,1L);set(c,CURLOPT_SSL_VERIFYHOST,2L);set(c,CURLOPT_SSLVERSION,CURL_SSLVERSION_TLSv1_2);
        if(!r.opts.ca_file.empty()){
            // Explicit lab CA: read the exact bytes, with no cached trust or TLS session reuse.
            std::ifstream ca(r.opts.ca_file,std::ios::binary|std::ios::ate);
            require(bool(ca),"cannot open explicit CA");
            const auto size=ca.tellg();
            require(size>0&&size<=256*1024,"invalid explicit CA size");
            std::string pem(static_cast<std::size_t>(size),'\0');
            ca.seekg(0);ca.read(pem.data(),static_cast<std::streamsize>(pem.size()));
            require(bool(ca),"cannot read explicit CA");
#if LIBCURL_VERSION_NUM >= 0x074d00 && !defined(REX_XHTTP_PROBE_FORCE_CA_FILE)
            curl_blob blob{pem.data(),pem.size(),CURL_BLOB_COPY};
            set(c,CURLOPT_CAINFO_BLOB,&blob);
#else
            set(c,CURLOPT_CAINFO,r.opts.ca_file.c_str()); // legacy backend with its native CA-file loader
#endif
            set(c,CURLOPT_CAPATH,static_cast<const char*>(nullptr));
#if LIBCURL_VERSION_NUM >= 0x075700
            set(c,CURLOPT_CA_CACHE_TIMEOUT,0L);
#endif
            set(c,CURLOPT_SSL_SESSIONID_CACHE,0L);
            set(c,CURLOPT_FRESH_CONNECT,1L);
            set(c,CURLOPT_FORBID_REUSE,1L);
        }
        set(c,CURLOPT_CONNECTTIMEOUT_MS,r.opts.connect_timeout_ms);set(c,CURLOPT_TIMEOUT_MS,r.opts.timeout_ms);
        if(r.no_reuse){set(c,CURLOPT_FORBID_REUSE,1L);set(c,CURLOPT_FRESH_CONNECT,1L);}
        if(r.receive_idle_ms){set(c,CURLOPT_NOPROGRESS,0L);set(c,CURLOPT_XFERINFOFUNCTION,&Impl::progress);set(c,CURLOPT_XFERINFODATA,&r);}
        set(c,CURLOPT_NOSIGNAL,1L);set(c,CURLOPT_WRITEFUNCTION,&Impl::write_cb);set(c,CURLOPT_WRITEDATA,&r);
        set(c,CURLOPT_HEADERFUNCTION,&Impl::header_cb);set(c,CURLOPT_HEADERDATA,&r);
        // Do not turn a real 401/403 into success or manufacture credentials.
        set(c,CURLOPT_FAILONERROR,0L);
        if(r.method=="HEAD")set(c,CURLOPT_NOBODY,1L);
        else if(r.method!="GET"){
            set(c,CURLOPT_CUSTOMREQUEST,r.method.c_str());
            if(r.streaming){
                set(c,CURLOPT_POST,1L);
                set(c,CURLOPT_CUSTOMREQUEST,r.method.c_str());
                set(c,CURLOPT_READFUNCTION,&Impl::read_cb);set(c,CURLOPT_READDATA,&r);
                set(c,CURLOPT_POSTFIELDSIZE,long(r.upload_total));
            }else{
                set(c,CURLOPT_POSTFIELDS,r.upload.c_str());set(c,CURLOPT_POSTFIELDSIZE,long(r.upload.size()));
            }
        }
        for(auto& line:r.header_lines){
            auto* l=curl_slist_append(r.list,line.c_str());if(!l)throw std::bad_alloc();r.list=l;
        }
        if(r.list)set(c,CURLOPT_HTTPHEADER,r.list);
        set(c,CURLOPT_PRIVATE,&r);
        check(curl_multi_add_handle(i.multi,c));r.added=true;r.stat.state=State::active;
    }catch(...){i.finish(h,r,State::failed,CURLE_FAILED_INIT);throw;}
}
void Runtime::poll(int wait_ms) {
    auto& i=*impl_;i.thread();require(wait_ms>=0&&wait_ms<=1000,"invalid wait");
    int running=0;check(curl_multi_perform(i.multi,&running));
    if(running&&wait_ms){check(curl_multi_poll(i.multi,nullptr,0,wait_ms,nullptr));check(curl_multi_perform(i.multi,&running));}
    int left=0;while(auto* message=curl_multi_info_read(i.multi,&left)){
        if(message->msg!=CURLMSG_DONE)continue;
        auto* easy=message->easy_handle;auto code=message->data.result;
        for(auto& e:i.requests)if(e.second->easy==easy){
            i.finish(e.first,*e.second,code==CURLE_OK?State::completed:State::failed,code);break;
        }
    }
}
Status Runtime::status(Handle h)const{auto& i=*impl_;i.thread();auto& r=i.req(h);Impl::measure(r);return r.stat;}
std::string Runtime::headers(Handle h)const{auto& i=*impl_;i.thread();return i.req(h).header_data;}
std::string Runtime::read(Handle h,std::size_t max_bytes){
    auto& i=*impl_;i.thread();auto& r=i.req(h);require(r.stat.state==State::completed,"response not completed");
    auto s=r.body.substr(r.offset,std::min(max_bytes,r.body.size()-r.offset));r.offset+=s.size();return s;
}
std::vector<Event> Runtime::take_events(){auto& i=*impl_;i.thread();std::vector<Event> e;e.swap(i.events);return e;}
void Runtime::cancel(Handle h){
    auto& i=*impl_;i.thread();auto& r=i.req(h);if(!terminal(r.stat.state))i.finish(h,r,State::cancelled,CURLE_ABORTED_BY_CALLBACK);
}
void Runtime::close(Handle h){
    auto& i=*impl_;i.thread();
    if(i.requests.count(h)){cancel(h);i.requests.erase(h);return;}
    // A child owns a snapshot of its transport configuration. Closing a
    // parent invalidates only that handle, never the child's allocation.
    if(i.connections.erase(h))return;
    if(i.sessions.erase(h))return;
    throw std::invalid_argument("invalid handle");
}
}
