import pathlib, subprocess, tempfile, ssl, threading, http.server, time, sys
class Server(http.server.ThreadingHTTPServer):
    def handle_error(self,request,addr):
        if not isinstance(sys.exc_info()[1],(BrokenPipeError,ConnectionResetError,ssl.SSLError)):
            super().handle_error(request,addr)
class Handler(http.server.BaseHTTPRequestHandler):
    def reply(self,status,body=b"",headers=(),head=False):
        self.send_response(status);self.send_header("Content-Length",str(len(body)));self.send_header("X-Lab","fixture")
        for n,v in headers:self.send_header(n,v)
        self.end_headers()
        if not head:self.wfile.write(body)
    def do_GET(self):
        if self.path=="/denied":return self.reply(401,headers=[("WWW-Authenticate",'Bearer realm="local-fixture"')])
        if self.path=="/forbidden":return self.reply(403)
        if self.path=="/redirect":return self.reply(302,headers=[("Location","http://localhost/ok")])
        if self.path=="/agent":return self.reply(200 if self.headers.get("User-Agent")=="fixture-client" else 400)
        if self.path=="/auth":return self.reply(200,b"valid") if self.headers.get("Authorization")=="Bearer fixture-only" else self.reply(401)
        if self.path=="/slow":time.sleep(.4)
        if self.path=="/big":return self.reply(200,b"x"*100)
        return self.reply(200,b"abcdef")
    def do_POST(self):self.reply(200,self.rfile.read(int(self.headers["Content-Length"])))
    def do_HEAD(self):self.reply(200,b"abcdef",head=True)
    def log_message(self,*args):pass
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    for name in ("trusted","untrusted"):
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1","-subj","/CN=localhost","-addext","subjectAltName=DNS:localhost","-keyout",str(p/(name+".key")),"-out",str(p/(name+".pem"))],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    srv=Server(("127.0.0.1",0),Handler)
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(str(p/"trusted.pem"),str(p/"trusted.key"));srv.socket=ctx.wrap_socket(srv.socket,server_side=True)
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    try:subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()),f"https://localhost:{srv.server_port}",str(p/"trusted.pem"),str(p/"untrusted.pem")],check=True,timeout=25)
    finally:srv.shutdown();srv.server_close()
