"""Ephemeral loopback HTTPS lab; no external service or title material."""
import http.server
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading

class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path!="/health":
            self.send_error(404);return
        body=b"SOCKET-LAB-OK"
        self.send_response(200)
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self,*args): pass

def main():
    with tempfile.TemporaryDirectory() as t:
        p=pathlib.Path(t)
        for name in ("trusted","untrusted"):
            subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                            "-subj","/CN=localhost","-addext","subjectAltName=DNS:localhost",
                            "-keyout",str(p/(name+".key")),"-out",str(p/(name+".pem"))],
                           check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2
        ctx.load_cert_chain(p/"trusted.pem",p/"trusted.key")
        server.socket=ctx.wrap_socket(server.socket,server_side=True)
        worker=threading.Thread(target=server.serve_forever,daemon=True);worker.start()
        try:
            subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()),str(server.server_port),
                            str(p/"trusted.pem"),str(p/"untrusted.pem")],check=True,timeout=20)
        finally:
            server.shutdown();server.server_close();worker.join(3)

if __name__=="__main__":main()
