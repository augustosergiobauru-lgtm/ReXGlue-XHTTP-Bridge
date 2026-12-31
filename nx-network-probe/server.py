#!/usr/bin/env python3
"""LAN-only synthetic TCP, UDP and HTTP test fixture. No accounts or external services."""
import socketserver, http.server, threading, argparse, time
PING=b"NX-PROBE-1"
PONG=b"NX-PROBE-OK"
class TCP(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(3)
        if self.rfile.read(len(PING))==PING:
            self.wfile.write(PONG)
            print("TCP PASS",flush=True)
class UDP(socketserver.BaseRequestHandler):
    def handle(self):
        data,sock=self.request
        if data==PING:
            sock.sendto(PONG,self.client_address)
            print("UDP PASS",flush=True)
class HTTP(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path!="/health":
            self.send_error(404); return
        self.send_response(200); self.send_header("Content-Length",str(len(PONG))); self.end_headers(); self.wfile.write(PONG)
        print("HTTP PASS",flush=True)
    def log_message(self,*args): pass
class T(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
class U(socketserver.ThreadingUDPServer):
    allow_reuse_address=True
    daemon_threads=True
def main():
    p=argparse.ArgumentParser(); p.add_argument("--bind",default="127.0.0.1"); a=p.parse_args()
    with T((a.bind,8765),TCP) as t,U((a.bind,8765),UDP) as u,http.server.ThreadingHTTPServer((a.bind,8766),HTTP) as h:
        for s in (t,u,h): threading.Thread(target=s.serve_forever,daemon=True).start()
        print("READY: TCP/UDP 8765, HTTP 8766",flush=True)
        try:
            while True: time.sleep(1)
        except KeyboardInterrupt: pass
        for s in (t,u,h): s.shutdown()
if __name__=="__main__":main()
