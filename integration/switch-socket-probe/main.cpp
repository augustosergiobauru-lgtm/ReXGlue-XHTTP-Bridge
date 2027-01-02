#include <switch.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <rex/system/xsocket.h>

using rex::system::XSocket;
using rex::system::N_XSOCKADDR;
using Clock = std::chrono::steady_clock;
static FILE* log_file = nullptr;
static constexpr unsigned port = 28616;

static void log(const char* text, unsigned val = 0) {
    printf("%s (%u)\n", text, val);
    if (log_file) { fprintf(log_file, "%s (%u)\n", text, val); fflush(log_file); }
    consoleUpdate(nullptr);
}

static bool valid_ip(in_addr ip) {
    const uint32_t x = ntohl(ip.s_addr);
    return (x >> 24) == 10 || (x >> 24) == 127 ||
           (x >> 20) == 0xac1 || (x >> 16) == 0xc0a8;
}

// Native readiness is used only to bound every nonblocking XSocket call.
static bool ready(XSocket& s, bool writing, Clock::time_point deadline) {
    const auto fd = s.native_handle();
    if (fd >= FD_SETSIZE) return false;
    while (Clock::now() < deadline) {
        fd_set fds; FD_ZERO(&fds); FD_SET(int(fd), &fds);
        timeval timeout{0, 100000};
        int r = select(int(fd)+1, writing ? nullptr : &fds,
                       writing ? &fds : nullptr, nullptr, &timeout);
        if (r > 0) return true;
        if (r < 0 && errno != EINTR) return false;
    }
    return false;
}

static bool test(in_addr ip) {
    // SDK explicitly permits a null kernel state for independent objects.
    // No guest memory, title exports, accounts or game code are loaded.
    XSocket s(nullptr);
    if (s.Initialize(XSocket::X_AF_INET, XSocket::X_SOCK_STREAM, XSocket::X_IPPROTO_TCP) != 0 ||
        s.offline()) { log("FAIL XSocket initialize", s.last_error()); return false; }
    log("PASS XSocket initialized");
    rex::be<uint32_t> nonblock = 1;
    if (s.IOControl(0x8004667e, reinterpret_cast<uint8_t*>(&nonblock)) != 0) {
        log("FAIL FIONBIO", s.last_error()); return false;
    }
    log("PASS FIONBIO");
    N_XSOCKADDR addr{};
    addr.address_family = 2;
    const uint16_t net_port = htons(port);
    memcpy(addr.sa_data, &net_port, 2);
    memcpy(addr.sa_data + 2, &ip.s_addr, 4);
    if (s.Connect(&addr, sizeof(addr)) != 0) {
        if (s.last_error() != 10035 || !ready(s, true, Clock::now()+std::chrono::seconds(6))) {
            log("FAIL connect/readiness", s.last_error()); return false;
        }
        int error=0; socklen_t size=sizeof(error);
        if (getsockopt(int(s.native_handle()), SOL_SOCKET, SO_ERROR, &error, &size) || error) {
            log("FAIL native connect status", unsigned(error)); return false;
        }
    }
    log("PASS XSocket connect");
    uint8_t initial{};
    if (s.Recv(&initial, 1, 0) != -1 || s.last_error() != 10035) {
        log("FAIL expected WSAEWOULDBLOCK", s.last_error()); return false;
    }
    log("PASS WSAEWOULDBLOCK");
    uint8_t ping[16]{'R','E','X','N','E','T','1','?'};
    uint64_t nonce=armGetSystemTick();
    for (int i=0;i<8;i++) ping[8+i]=uint8_t(nonce >> (56-i*8));
    auto end=Clock::now()+std::chrono::seconds(6);
    size_t sent=0;
    while(sent<sizeof(ping) && ready(s,true,end)) {
        int n=s.Send(ping+sent,sizeof(ping)-sent,0);
        if(n>0) sent+=size_t(n);
        else if(n==0 || s.last_error()!=10035) break;
    }
    if(sent!=sizeof(ping)) { log("FAIL XSocket send", unsigned(sent)); return false; }
    log("PASS XSocket send", unsigned(sent));
    uint8_t pong[16]{};
    size_t received=0;
    end=Clock::now()+std::chrono::seconds(6);
    while(received<sizeof(pong) && ready(s,false,end)) {
        rex::be<uint32_t> waiting=0;
        if(s.IOControl(0x4004667f,reinterpret_cast<uint8_t*>(&waiting))!=0) {
            log("FAIL FIONREAD", s.last_error()); return false;
        }
        int n=s.Recv(pong+received,std::min<size_t>(3,sizeof(pong)-received),0);
        if(n>0) received+=size_t(n);
        else if(n==0 || s.last_error()!=10035) break;
    }
    if(received!=sizeof(pong) || memcmp(pong,"REXNET1!",8) || memcmp(pong+8,ping+8,8)) {
        log("FAIL response/nonce", unsigned(received)); return false;
    }
    log("PASS FIONREAD and partial receive / nonce", unsigned(received));
    if(log_file) { fprintf(log_file,"NONCE=%016llx\n",(unsigned long long)nonce); fflush(log_file); }
    if(!ready(s,false,Clock::now()+std::chrono::seconds(6)) || s.Recv(&initial,1,0)!=0) {
        log("FAIL orderly EOF", s.last_error()); return false;
    }
    log("PASS EOF");
    if(s.Close()!=0 || s.Close()!=0) { log("FAIL close"); return false; }
    log("PASS close/idempotence");
    return true;
}

int main() {
    consoleInit(nullptr);
    log_file=fopen("sdmc:/switch/ReXGlue-Socket-Probe/result.txt","w");
    log("ReXGlue XSocket diagnostic v1");
    if(!log_file) log("WARNING: cannot save result.txt");
    PadState pad; padConfigureInput(1,HidNpadStyleSet_NpadStandard); padInitializeDefault(&pad);
    char ip_text[64]{};
    FILE* cfg=fopen("sdmc:/switch/ReXGlue-Socket-Probe/server.txt","r");
    bool config_ok=false;
    in_addr ip{};
    if(cfg) {
        if(fgets(ip_text,sizeof(ip_text),cfg)) {
            ip_text[strcspn(ip_text,"\r\n")]='\0';
            config_ok=inet_pton(AF_INET,ip_text,&ip)==1 && valid_ip(ip);
        }
        fclose(cfg);
    }
    bool ok=false;
    if(config_ok) {
        printf("Server %s:%u\n",ip_text,port);
        if(log_file) { fprintf(log_file,"Server %s:%u\n",ip_text,port); fflush(log_file); }
        consoleUpdate(nullptr);
        ok=test(ip);
    } else log("FAIL server.txt missing or invalid private IPv4");
    log(ok ? "RESULT: PASS" : "RESULT: FAIL");
    if(log_file) { fclose(log_file); log_file=nullptr; }
    printf("Foto do resultado, depois + para sair.\n"); consoleUpdate(nullptr);
    while(appletMainLoop()) {
        padUpdate(&pad);
        if(padGetButtonsDown(&pad)&HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
        svcSleepThread(16000000);
    }
    consoleExit(nullptr);
    return 0;
}
