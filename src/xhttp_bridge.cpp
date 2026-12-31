#include "xhttp_bridge.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace rex_xhttp {
namespace {
using rex_http::State;
struct Failure { Error error; int transport = 0; };
void require(bool condition, Error error = Error::invalid_argument) {
    if (!condition) throw Failure{error};
}
void range(GuestMemory& m, Word a, std::size_t n, bool write = false) {
    if (!n) return;
    const auto cap = std::uint64_t(std::numeric_limits<Word>::max()) + 1;
    require(a != 0 && n <= cap - a && (write ? m.writable(a,n) : m.readable(a,n)), Error::invalid_memory);
}
std::string bytes(GuestMemory& m, Word a, std::size_t n) {
    range(m,a,n);
    std::string v(n,'\0');
    if(n) m.read(a,v.data(),n);
    return v;
}
std::string cstr(GuestMemory& m, Word a, std::size_t max) {
    require(a != 0, Error::invalid_memory);
    std::string v;
    for(std::size_t n=0;n<max;++n) {
        require(n<=std::numeric_limits<Word>::max()-a, Error::invalid_memory);
        char c; range(m,a+Word(n),1);m.read(a+Word(n),&c,1);
        if(!c) return v;
        v.push_back(c);
    }
    throw Failure{Error::invalid_memory};
}
Word get32(GuestMemory& m, Word a) {
    auto data=bytes(m,a,4);
    Word out=0;for(unsigned char c:data)out=(out<<8)|c;return out;
}
void put32(GuestMemory& m, Word a, Word v) {
    range(m,a,4,true);
    std::uint8_t data[4]={std::uint8_t(v>>24),std::uint8_t(v>>16),std::uint8_t(v>>8),std::uint8_t(v)};
    m.write(a,data,4);
}
bool overlap(Word a,std::size_t n,Word b,std::size_t k) {
    return n&&k&&std::uint64_t(a)<std::uint64_t(b)+k&&std::uint64_t(b)<std::uint64_t(a)+n;
}
// Public Xenia Edge X_URL_COMPONENTS candidate (60 bytes, BE guest layout).
// Independently implemented conservative subset: ASCII, HTTP(S) parsing only,
// no escape/decode flags or userinfo. This function performs no network I/O.
Word crack_url(GuestMemory& m, Word url, Word length, Word flags, Word dest) {
    constexpr Word size=60, max_url=8192;
    require(!flags,Error::unsupported);
    require(length<=max_url);
    range(m,dest,size);range(m,dest,size,true);
    auto layout=bytes(m,dest,size);
    auto read=[&](unsigned off) {Word n=0;for(unsigned i=0;i<4;++i)n=(n<<8)|static_cast<unsigned char>(layout[off+i]);return n;};
    auto write=[&](unsigned off,Word v) {for(unsigned i=0;i<4;++i)layout[off+i]=char(v>>(24-8*i));};
    require(read(0)==size);
    std::string input=length?bytes(m,url,length):cstr(m,url,max_url);
    const auto nul=input.find('\0');
    if(nul!=std::string::npos)input.resize(nul);
    const auto input_span=length?length:input.size()+1;
    require(!overlap(url,input_span,dest,size),Error::invalid_memory);
    require(!input.empty()&&std::all_of(input.begin(),input.end(),[](unsigned char c){return c>32&&c<127&&c!='\\';}));
    const std::string_view v(input);
    auto sep=v.find("://");require(sep!=v.npos);
    std::string scheme(v.substr(0,sep));
    for(auto& c:scheme)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    require(scheme=="http"||scheme=="https",Error::unsupported);
    Word sid=scheme=="https"?2:1, port=sid==2?443:80;
    const auto start=sep+3;
    auto end=v.find_first_of("/?#",start);if(end==v.npos)end=v.size();
    const auto authority=v.substr(start,end-start);
    require(!authority.empty()&&authority.find('@')==v.npos,Error::unsupported);
    std::size_t host_end=end, colon=v.npos;
    if(v[start]=='['){
        auto bracket=v.find(']',start+1);require(bracket!=v.npos&&bracket<end&&bracket>start+1);
        auto addr=v.substr(start+1,bracket-start-1);
        require(addr.find(':')!=v.npos&&std::all_of(addr.begin(),addr.end(),[](unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')||c==':'||c=='.';}));
        host_end=bracket+1;
        if(host_end<end){require(v[host_end]==':');colon=host_end;}
    }else{
        colon=v.find(':',start);if(colon>=end)colon=v.npos;
        host_end=colon==v.npos?end:colon;
        auto host=v.substr(start,host_end-start);
        require(!host.empty()&&std::all_of(host.begin(),host.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='.';}));
    }
    if(colon!=v.npos){
        auto digits=v.substr(colon+1,end-colon-1);
        require(!digits.empty()&&digits.size()<=5);
        port=0;for(unsigned char c:digits){require(c>='0'&&c<='9');port=port*10+c-'0';}
        require(port>0&&port<=65535);
    }
    auto extra=v.find_first_of("?#",end);if(extra==v.npos)extra=v.size();
    struct Component { unsigned off; std::size_t begin,len; bool present; };
    const std::array<Component,6> fields{{{4,0,sep,true},{16,start,host_end-start,true},
        {28,0,0,false},{36,0,0,false},{44,end,extra-end,true},{52,extra,v.size()-extra,true}}};
    struct Output {Word ptr; std::string data;};
    std::vector<Output> outputs;
    auto original=layout;bool short_buffer=false;
    for(auto f:fields){
        auto ptr=read(f.off), capacity=read(f.off+4);
        if(!capacity)continue;
        if(!ptr){
            require(!f.present||f.begin<=std::numeric_limits<Word>::max()-url,Error::invalid_memory);
            write(f.off,f.present?url+Word(f.begin):0);write(f.off+4,Word(f.len));continue;
        }
        if(capacity<=f.len){short_buffer=true;continue;}
        const auto n=f.len+1;
        range(m,ptr,n,true);
        require(!overlap(ptr,n,dest,size)&&!overlap(ptr,n,url,input_span),Error::invalid_memory);
        for(const auto& prev:outputs)require(!overlap(ptr,n,prev.ptr,prev.data.size()),Error::invalid_memory);
        std::string part(v.substr(f.begin,f.len));part.push_back('\0');
        outputs.push_back({ptr,std::move(part)});write(f.off+4,Word(f.len));
    }
    if(short_buffer){
        // Do not partially copy data on a short buffer. Report necessary sizes
        // only; this stricter retry behavior is not verified on the original.
        layout=std::move(original);
        for(auto f:fields){auto ptr=read(f.off),cap=read(f.off+4);if(ptr&&cap&&cap<=f.len)write(f.off+4,Word(f.len+1));}
        m.write(dest,layout.data(),size);
        throw Failure{Error::insufficient_buffer};
    }
    write(12,sid);layout[24]=char(port>>8);layout[25]=char(port);
    for(const auto& out:outputs)m.write(out.ptr,out.data.data(),out.data.size());
    m.write(dest,layout.data(),size);
    return 1;
}
std::vector<std::pair<std::string,std::string>> parse_headers(const std::string& raw) {
    std::vector<std::pair<std::string,std::string>> out;
    require(raw.find('\0')==std::string::npos);
    for(std::size_t pos=0;pos<raw.size();) {
        auto end=raw.find("\r\n",pos);
        auto ln=raw.substr(pos,end==std::string::npos?end:end-pos);
        if(ln.empty()) { require(end!=std::string::npos&&end+2==raw.size());break; }
        auto colon=ln.find(':');require(colon!=std::string::npos&&colon>0);
        auto start=colon+1;while(start<ln.size()&&(ln[start]==' '||ln[start]=='\t'))++start;
        out.emplace_back(ln.substr(0,colon),ln.substr(start));
        if(end==std::string::npos)break;
        pos=end+2;
    }
    return out;
}
}
struct Bridge::Impl {
    enum class Kind { session, connection, request };
    struct Item {
        Kind kind;
        rex_http::Handle host;
        Word parent;
        Word session;
        Word context=0;
        bool submitted=false;
        Word callback=0;
        Word notify_mask=0;
        Word registration_aux=0;
        std::string agent;
        Word upload_total=0, upload_accepted=0;
        std::size_t observed_upload=0;
        bool observed_terminal=false;
    };
    Profile profile;
    rex_http::Runtime http;
    std::thread::id owner=std::this_thread::get_id();
    std::unordered_map<Word,Item> items;
    std::vector<Completion> events;
    ObservationBatch observations;
    Word next=1;
    Word arena_base=0, arena_slots=0;
    bool started=false;
    rex_http::UrlParts allowed;
    explicit Impl(Profile p, Word base, Word slots):profile(std::move(p)),arena_base(base),arena_slots(slots) {
        if((base==0)!=(slots==0)||(base&31u)||slots>65536||
            std::uint64_t(base)+std::uint64_t(slots)*32>std::uint64_t(std::numeric_limits<Word>::max())+1||
            (base&&!profile.status_callback_registration)||
            (profile.status_callback_registration&&profile.completion_mask)||
            (profile.unshifted_status_registration&&!profile.status_callback_registration)||
            (profile.nullable_read_count&&(!profile.observe_transport||!profile.status_callback_registration))||
            (profile.open_flags!=0&&profile.open_flags!=0x10000000u)||
            (profile.secure_connect_flag!=0&&profile.secure_connect_flag!=0x800000u)||
            (profile.secure_request_flag!=0&&profile.secure_request_flag!=0x800000u)||
            (!profile.secure_connect_flag&&!profile.secure_request_flag))
            throw std::invalid_argument("invalid handle arena or callback profile");
        if(profile.enabled){
            allowed=rex_http::Runtime::parse_https_url(profile.allowed_origin);
            if(allowed.path!="/"||!allowed.query.empty())throw std::invalid_argument("expected HTTPS origin");
        }
    }
    Word add(Kind kind, rex_http::Handle h, Word parent, Word session){
        try {
            require(next!=0 && next!=std::numeric_limits<Word>::max(),Error::internal);
            require(!arena_base||next<=arena_slots,Error::internal);
            auto id=arena_base?arena_base+(next-1)*32:next;
            ++next; // Never reissue an old handle, even after shutdown.
            Item item{kind,h,parent,kind==Kind::session?id:session,0,false,0,0,0,{}};
            if(parent){
                const auto& source=items.at(parent);
                item.callback=source.callback;
                item.notify_mask=source.notify_mask;
                item.registration_aux=source.registration_aux;
                item.agent=source.agent;
            }
            items.emplace(id,std::move(item));
            return id;
        }catch(...){http.close(h);throw;}
    }
    Item& get(Word id,Kind kind){
        auto it=items.find(id);require(it!=items.end()&&it->second.kind==kind,Error::invalid_handle);return it->second;
    }
    Item& registration_item(Word id){
        auto it=items.find(id);require(it!=items.end(),Error::xhttp_incorrect_handle);return it->second;
    }
    void close(Word id) {
        auto it=items.find(id);require(it!=items.end(),Error::invalid_handle);
        http.close(it->second.host);
        items.erase(id);
        // Descendants remain allocated. A closed session stops delivery of
        // its event mailbox; descendants can still be closed individually.
        events.erase(std::remove_if(events.begin(),events.end(),[&](const Completion& e){
            return e.request==id||e.session==id;
        }),events.end());
        observations.events.erase(std::remove_if(observations.events.begin(),observations.events.end(),[&](const NetworkObservation& e){
            auto request=items.find(e.request);
            return e.request==id||request==items.end()||request->second.session==id;
        }),observations.events.end());
        // Transport cancellation events are drained on DoWork; closed handles
        // cannot match them. Never let an unrelated queue failure invalidate
        // the reported result of this already-committed close.
    }
    void observe(ObservationKind kind,Word id,const Item& r,std::size_t count,const rex_http::Status& st,Word read_buffer=0) {
        if(!profile.observe_transport||!items.count(r.session))return;
        if(observations.events.size()>=256){observations.overflow=true;return;}
        try{observations.events.push_back({kind,id,r.context,r.callback,r.notify_mask,count,st,read_buffer});}
        catch(...){observations.overflow=true;}
    }
    void sample_transport(){
        if(!profile.observe_transport)return;
        for(auto& kv:items){
            auto& r=kv.second;
            if(r.kind!=Kind::request||!r.submitted||r.observed_terminal)continue;
            const auto st=http.status(r.host);
            if(st.uploaded_bytes>r.observed_upload){
                observe(ObservationKind::upload_progress,kv.first,r,st.uploaded_bytes-r.observed_upload,st);
                r.observed_upload=st.uploaded_bytes;
            }
            if(st.state==State::completed||st.state==State::failed||st.state==State::cancelled){
                // The final response (including 401/403) only, not interim
                // headers; transport failure is never an auth success.
                if(st.state==State::completed&&st.http_status&&st.received_header_bytes)
                    observe(ObservationKind::response_headers,kv.first,r,st.received_header_bytes,st);
                observe(st.state==State::completed?ObservationKind::transport_complete:ObservationKind::transport_error,
                        kv.first,r,st.received_bytes,st);
                r.observed_terminal=true;
            }
        }
    }
    void harvest() {
        for(const auto& e:http.take_events()) {
            for(const auto& kv:items) if(kv.second.kind==Kind::request&&kv.second.host==e.request) {
                if(!items.count(kv.second.session))break;
                require(events.size()<128,Error::internal);
                events.push_back({kv.first,kv.second.session,kv.second.context,profile.completion_mask?kv.second.callback:0,e.status});
                break;
            }
        }
    }
    void shutdown(){
        while(!items.empty())close(items.begin()->first);
        events.clear();observations={};started=false;
    }
    rex_http::Status status(Item& i) {
        auto s=http.status(i.host);
        if(s.state==State::failed||s.state==State::cancelled)throw Failure{Error::transport_failure,s.transport_error};
        return s;
    }
    Word run(Word ordinal,Registers& regs,GuestMemory& m) {
        auto a=[&](unsigned i){return Word(regs[3+i]);};
        require(profile.enabled,Error::unsupported);
        require(ordinal>=0xc9&&ordinal<=0xe0,Error::unsupported);
        const bool unshifted_registration=ordinal==0xce&&profile.unshifted_status_registration;
        const bool unshifted_option=ordinal==0xd7&&profile.unshifted_set_option;
        if(!unshifted_registration&&!unshifted_option)require(a(0)==profile.caller,Error::unsupported);
        if(ordinal==0xc9) { // Startup: supported only reserved-zero form.
            require(!started,Error::invalid_argument);require(!a(1)&&!a(2),Error::unsupported);started=true;return 1;
        }
        require(started,Error::not_ready);
        switch(ordinal){
        case 0xca: shutdown();return 1;
        case 0xcb: { // Open (direct only, bounded guest string)
            require(a(2)==profile.direct_access&&!a(3)&&!a(4)&&a(5)==profile.open_flags,Error::unsupported);
            // The underlying poll is global; reject a second session rather
            // than pretending DoWork has per-session scheduling semantics.
            require(items.empty(),Error::unsupported);
            auto agent=a(1)?cstr(m,a(1),1024):std::string{};
            require(std::none_of(agent.begin(),agent.end(),[](unsigned char c){return c<32||c==127;}));
            auto id=add(Kind::session,http.open_session(profile.tls),0,0);
            items.at(id).agent=std::move(agent);return id;
        }
        case 0xcc: close(a(1));return 1;
        case 0xcd: { // Connect; exact allowed destination, never redirect.
            auto& s=get(a(1),Kind::session);auto h=cstr(m,a(2),1024);
            require(a(4)==profile.secure_connect_flag&&a(3)>0&&a(3)<=65535,Error::unsupported);
            auto port=allowed.port.empty()?443UL:std::stoul(allowed.port);
            require(h==allowed.host&&a(3)==port,Error::unsupported);
            return add(Kind::connection,http.connect(s.host,profile.allowed_origin),a(1),a(1));
        }
        case 0xce: { // SetStatusCallback, five scalar PPC arguments.
            if(profile.status_callback_registration){
                // The normal XAM form includes a leading caller; the
                // observed unshifted wrapper passes four guest words.
                const unsigned shift=unshifted_registration?0:1;
                auto& item=registration_item(a(shift));
                const Word cb=a(shift+1), mask=a(shift+2), aux=a(shift+3);
                if(!unshifted_registration)require(!aux,Error::unsupported);
                require(mask==0x800u||mask==0xffffffffu||(!cb&&!mask),Error::unsupported);
                require(!cb||(!(cb&3u)&&m.executable(cb)),Error::invalid_memory);
                const auto previous=item.callback;
                item.callback=cb;item.notify_mask=mask;item.registration_aux=cb?aux:0;
                return previous;
            }
            // Retain the separate synthetic legacy completion-only lab.
            auto& r=get(a(1),Kind::request);
            require(profile.completion_mask!=0&&a(3)==profile.completion_mask&&!a(4)&&!r.submitted,Error::unsupported);
            require(!a(2)||m.executable(a(2)),Error::invalid_memory);
            auto previous=r.callback;r.callback=a(2);r.notify_mask=a(3);return previous;
        }
        case 0xd6: { // QueryOption(1): only registered callback address.
            require(profile.status_callback_registration,Error::unsupported);
            require(a(2)==1,Error::unsupported);
            auto& item=registration_item(a(1));
            range(m,a(4),4,true);
            auto len=get32(m,a(4));
            if(len<4){put32(m,a(4),4);throw Failure{Error::insufficient_buffer};}
            range(m,a(3),4,true);require(!overlap(a(3),4,a(4),4),Error::invalid_memory);
            put32(m,a(3),item.callback);put32(m,a(4),4);return 1;
        }
        case 0xcf: { // OpenRequest: explicit HTTPS only.
            auto& c=get(a(1),Kind::connection);
            require(items.count(c.session),Error::not_ready);
            require(!a(4)&&!a(5)&&!a(6)&&a(7)==profile.secure_request_flag,Error::unsupported);
            auto method=cstr(m,a(2),32),path=cstr(m,a(3),8192);
            return add(Kind::request,http.open_request(c.host,method,path),a(1),c.session);
        }
        case 0xd1: { // SendRequest: complete body or explicit bounded stream.
            auto& r=get(a(1),Kind::request);
            require(!r.submitted,Error::invalid_argument);
            require(items.count(r.parent)&&items.count(r.session),Error::not_ready);
            require(a(5)<=a(6)&&a(6)<=1024*1024&&(a(5)==a(6)||profile.streaming_upload),Error::unsupported);
            require(a(3)<=65536||a(3)==0xffffffffu,Error::invalid_argument);
            if(!a(2))require(a(3)==0,Error::invalid_memory);
            auto raw=a(3)==0xffffffffu?cstr(m,a(2),65536):bytes(m,a(2),a(3));
            auto hs=parse_headers(raw);auto body=bytes(m,a(4),a(5));
            // Build failure invalidates this request to avoid a partial retry.
            try{
                bool has_agent=false;
                for(const auto& h:hs){
                    auto key=h.first;
                    for(char& c:key)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
                    if(key=="user-agent")has_agent=true;
                    http.add_header(r.host,h.first,h.second);
                }
                const auto& agent=r.agent;
                if(!has_agent&&!agent.empty())http.add_header(r.host,"User-Agent",agent);
                if(!body.empty())http.write(r.host,body.data(),body.size());
                r.context=a(7);r.upload_total=a(6);r.upload_accepted=a(5);
                if(a(5)<a(6))http.send_stream(r.host,a(6));else http.send(r.host);
                r.submitted=true;
            }catch(...){close(a(1));throw;}
            return 1; // Accepted transport submission, not HTTP/auth success.
        }
        case 0xd5: { // WriteData: caller, request, buffer, length, optional count.
            require(profile.streaming_upload,Error::unsupported);
            auto& r=get(a(1),Kind::request);
            require(r.submitted&&r.upload_accepted<r.upload_total&&status(r).state==State::active,Error::not_ready);
            require(a(3)>0&&a(3)<=r.upload_total-r.upload_accepted);
            if(a(4)){range(m,a(4),4,true);require(!overlap(a(2),a(3),a(4),4),Error::invalid_memory);}
            auto chunk=bytes(m,a(2),a(3));
            http.write(r.host,chunk.data(),chunk.size());
            r.upload_accepted+=a(3);
            if(a(4))put32(m,a(4),a(3)); // accepted into owned buffer, not peer acknowledgement
            return 1;
        }
        case 0xd7: { // Observed raw SetOption subset, exact BE u32 buffer.
            require(unshifted_option,Error::unsupported);
            auto& r=get(a(0),Kind::request);
            require(!r.submitted,Error::not_ready);
            require(a(3)==4);
            auto value=get32(m,a(2));
            switch(a(1)){
            case 6: // Receive inactivity (bounded host approximation).
                require(value&&value<=120000,Error::unsupported);
                http.set_receive_idle_timeout(r.host,long(value));break;
            case 63: // Only the observed disable-keepalive bit.
                require(value==8,Error::unsupported);http.set_no_reuse(r.host);break;
            case 89: // No automatic redirects, only an exact zero limit.
                require(value==0,Error::unsupported);break;
            default: throw Failure{Error::unsupported}; // option 12 semantics unknown
            }
            return 1;
        }
        case 0xd2: { // ReceiveResponse: only terminal response, no busy wait.
            auto& r=get(a(1),Kind::request);require(!a(2),Error::unsupported);
            require(status(r).state==State::completed,Error::not_ready);return 1;
        }
        case 0xd3: { // Numeric status only, experimental option value.
            auto& r=get(a(1),Kind::request);
            require(a(2)==profile.numeric_status_query&&!a(3)&&!a(6),Error::unsupported);
            auto s=status(r);require(s.state==State::completed,Error::not_ready);
            range(m,a(5),4,true);auto len=get32(m,a(5));
            if(len<4){put32(m,a(5),4);throw Failure{Error::invalid_argument};}
            range(m,a(4),4,true);require(!overlap(a(4),4,a(5),4),Error::invalid_memory);
            put32(m,a(4),Word(s.http_status));put32(m,a(5),4);return 1;
        }
        case 0xd4: { // ReadData: complete response only; validate both writes first.
            auto& r=get(a(1),Kind::request);
            require(status(r).state==State::completed,Error::not_ready);
            require(a(3)<=1024*1024);
            if(a(4)){
                range(m,a(4),4,true);
                require(!overlap(a(2),a(3),a(4),4),Error::invalid_memory);
            }else{
                // A raw nullable count is observed in one title callsite.
                // Do not accept it unless the real read result can be retained.
                require(profile.nullable_read_count&&r.callback&&
                        (r.notify_mask&0x80000u)&&items.count(r.session),Error::unsupported);
                require(!observations.overflow&&observations.events.size()<256,Error::not_ready);
                observations.events.reserve(observations.events.size()+1);
            }
            range(m,a(2),a(3),true);
            auto data=http.read(r.host,a(3));
            if(!data.empty())m.write(a(2),data.data(),data.size());
            if(a(4))put32(m,a(4),Word(data.size()));
            observe(ObservationKind::read_complete,a(1),r,data.size(),http.status(r.host),
                    data.empty()?0:a(2));return 1;
        }
        case 0xdc: { // Public URL layout candidate, explicit experimental opt-in.
            require(profile.url_components,Error::unsupported);
            return crack_url(m,a(1),a(2),a(3),a(4));
        }
        case 0xd8: { // DoWork; host event mailbox retains actual terminal status.
            get(a(1),Kind::session);require(a(2)<=1000,Error::unsupported);
            http.poll(int(a(2)));sample_transport();harvest();return 1;
        }
        // All other unconfirmed semantics fail closed.
        default: throw Failure{Error::unsupported};
        }
    }
};
Bridge::Bridge(Profile p,Word base,Word slots):impl_(std::make_unique<Impl>(std::move(p),base,slots)){}
Bridge::~Bridge()=default;
Result Bridge::dispatch(Word ordinal,Registers& r,GuestMemory& m) noexcept {
    Result result;
    try{
        require(impl_->owner==std::this_thread::get_id(),Error::wrong_thread);
        result.value=impl_->run(ordinal,r,m);
    }catch(const Failure& e){result.error=e.error;result.transport_error=e.transport;}
    catch(const std::invalid_argument&){result.error=Error::invalid_argument;}
    catch(...){result.error=Error::internal;}
    r[3]=result.value;
    return result;
}
bool Bridge::get_status_registration(Word handle,StatusRegistration& out) const noexcept {
    out={};
    if(impl_->owner!=std::this_thread::get_id()||!impl_->started||!impl_->profile.status_callback_registration)return false;
    auto it=impl_->items.find(handle);
    if(it==impl_->items.end())return false;
    out={it->second.callback,it->second.notify_mask,it->second.registration_aux};
    return true;
}
bool Bridge::get_pre_send_close_registration(Word handle,CloseRegistration& out) const noexcept {
    out={};
    if(impl_->owner!=std::this_thread::get_id()||!impl_->started||
        !impl_->profile.status_callback_registration||impl_->profile.unshifted_status_registration||!impl_->arena_base)return false;
    auto it=impl_->items.find(handle);
    if(it==impl_->items.end()||it->second.submitted||it->second.context||
       !it->second.callback||!(it->second.notify_mask&0x800u))return false;
    out={handle,it->second.callback,it->second.notify_mask};
    return true;
}
bool Bridge::pre_send_close_registration(Word handle,Word callback,Word mask) const noexcept {
    CloseRegistration actual;
    return get_pre_send_close_registration(handle,actual)&&actual.callback==callback&&actual.mask==mask;
}
Result Bridge::commit_registered_close(Word caller,const CloseRegistration& registration) noexcept {
    try{
        require(impl_->owner==std::this_thread::get_id(),Error::wrong_thread);
        require(caller==impl_->profile.caller,Error::unsupported);
        require(pre_send_close_registration(registration.handle,registration.callback,registration.mask),Error::invalid_handle);
        impl_->close(registration.handle);
        return {1,Error::none,0};
    }catch(const Failure& e){return {0,e.error,e.transport};}
    catch(...){return {0,Error::internal,0};}
}
ObservationBatch Bridge::take_network_observations(){
    if(impl_->owner!=std::this_thread::get_id())throw std::logic_error("wrong owner thread");
    ObservationBatch out;std::swap(out,impl_->observations);return out;
}
std::vector<Completion> Bridge::take_completions(){
    if(impl_->owner!=std::this_thread::get_id())throw std::logic_error("wrong owner thread");
    std::vector<Completion> out;out.swap(impl_->events);return out;
}
}
