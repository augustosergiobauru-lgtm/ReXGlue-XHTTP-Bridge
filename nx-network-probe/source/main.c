#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netdb.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
#define PORT 8765
#define HTTP_PORT 8766
#define PING "NX-PROBE-1"
#define PONG "NX-PROBE-OK"
static FILE *logf;
static int fail;
static void result(const char *test, int ok) {
  printf("%s: %s\n", test, ok?"PASS":"FAIL");
  if(logf){fprintf(logf,"%s: %s\n",test,ok?"PASS":"FAIL");fflush(logf);}
  if(!ok) fail++;
}
static struct sockaddr_in endpoint(const char *ip, int port) {
  struct sockaddr_in a={0};
#ifdef __SWITCH__
  a.sin_len=sizeof(a);
#endif
  a.sin_family=AF_INET;a.sin_port=htons(port);inet_pton(AF_INET,ip,&a.sin_addr);
  return a;
}
static int open_sock(int type) {
  int s=socket(AF_INET,type,0); if(s<0)return -1;
  struct timeval tv={3,0};
  if(setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv))||setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof(tv))){close(s);return -1;}
  return s;
}
static int connect_timeout(int s, struct sockaddr_in *a) {
  int f=fcntl(s,F_GETFL,0);if(f<0||fcntl(s,F_SETFL,f|O_NONBLOCK))return -1;
  int rc=connect(s,(struct sockaddr*)a,sizeof(*a));
  if(rc<0 && errno!=EINPROGRESS && errno!=EWOULDBLOCK) return -1;
  if(rc<0){fd_set w; FD_ZERO(&w);FD_SET(s,&w);struct timeval t={3,0};rc=select(s+1,NULL,&w,NULL,&t);if(rc<=0)return -1;
  int e=0;socklen_t l=sizeof(e);if(getsockopt(s,SOL_SOCKET,SO_ERROR,&e,&l)||e)return -1;}
  return fcntl(s,F_SETFL,f);
}
static int sendall(int s,const char *b,size_t n){while(n){ssize_t r=send(s,b,n,0);if(r<=0)return 0;b+=r;n-=r;}return 1;}
static int recvall(int s,char *b,size_t n){while(n){ssize_t r=recv(s,b,n,0);if(r<=0)return 0;b+=r;n-=r;}return 1;}
static int tcp(const char *ip){int s=open_sock(SOCK_STREAM);if(s<0)return 0;struct sockaddr_in a=endpoint(ip,PORT);
char b[sizeof(PONG)-1];int ok=!connect_timeout(s,&a)&&sendall(s,PING,strlen(PING))&&recvall(s,b,sizeof(b))&&!memcmp(b,PONG,sizeof(b));close(s);return ok;}
static int udp(const char *ip){int s=open_sock(SOCK_DGRAM);if(s<0)return 0;struct sockaddr_in a=endpoint(ip,PORT),from={0};socklen_t l=sizeof(from);char b[64];int ok=0;
if(sendto(s,PING,strlen(PING),0,(struct sockaddr*)&a,sizeof(a))==(ssize_t)strlen(PING)){ssize_t n=recvfrom(s,b,sizeof(b),0,(struct sockaddr*)&from,&l);ok=n==(ssize_t)strlen(PONG)&&!memcmp(b,PONG,strlen(PONG))&&from.sin_addr.s_addr==a.sin_addr.s_addr&&from.sin_port==a.sin_port;}
close(s);return ok;}
static int http(const char *ip){int s=open_sock(SOCK_STREAM);if(s<0)return 0;struct sockaddr_in a=endpoint(ip,HTTP_PORT);char req[160],b[2048]={0};
int k=snprintf(req,sizeof(req),"GET /health HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",ip);
int ok=0;if(k>0&&k<(int)sizeof(req)&&!connect_timeout(s,&a)&&sendall(s,req,k)){size_t off=0;while(off<sizeof(b)-1){ssize_t n=recv(s,b+off,sizeof(b)-1-off,0);if(n==0){ok=!strncmp(b,"HTTP/1.0 200 ",13)&&strstr(b,"\r\n\r\nNX-PROBE-OK")!=NULL;break;}if(n<0)break;off+=n;}}
close(s);return ok;}
static int dns(void){struct addrinfo hints={0},*a=NULL;hints.ai_family=AF_INET;int r=getaddrinfo("example.com",NULL,&hints,&a);int ok=!r&&a;if(a)freeaddrinfo(a);return ok;}
int main(int argc,char **argv) {
 char ip[64]={0};
#ifdef __SWITCH__
 (void)argc;(void)argv;
 consoleInit(NULL);PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
 logf=fopen("sdmc:/switch/nx-net-probe/result.txt","w");
 FILE *cfg=fopen("sdmc:/switch/nx-net-probe/host.txt","r");if(cfg){if(!fgets(ip,sizeof(ip),cfg))ip[0]=0;fclose(cfg);}
 int initialized=R_SUCCEEDED(socketInitializeDefault());
#else
 if(argc>1)snprintf(ip,sizeof(ip),"%s",argv[1]);
 int initialized=1;
#endif
 ip[strcspn(ip,"\r\n \t")]=0;
 struct in_addr addr;
 puts("NX Network Probe - independent diagnostics");
 result("socket service",initialized);
 int valid=inet_pton(AF_INET,ip,&addr)==1;
 result("IPv4 configuration",valid);
 if(initialized&&valid){result("TCP echo",tcp(ip));result("UDP echo",udp(ip));result("HTTP local",http(ip));
 #ifdef __SWITCH__
 result("DNS example.com",dns());
 #else
 if(argc>2&&!strcmp(argv[2],"--dns"))result("DNS example.com",dns());else puts("DNS skipped on host");
 #endif
 }
 if(logf){fclose(logf);logf=NULL;}
#ifdef __SWITCH__
 if(initialized)socketExit();
 puts("Finished. Press + to exit.");
 while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;consoleUpdate(NULL);}
 consoleExit(NULL);
#endif
 return fail?1:0;
}
