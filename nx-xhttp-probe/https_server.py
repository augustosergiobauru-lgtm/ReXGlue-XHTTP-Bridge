#!/usr/bin/env python3
"""Private test CA and HTTPS fixture for LAN only. No login, credentials or EA traffic."""
import argparse, http.server, ipaddress, os, pathlib, shutil, ssl, subprocess, tempfile, threading, time, sys
def openssl(*args):
    subprocess.run(["openssl",*map(str,args)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
def ca(root,name):
    openssl("req","-x509","-newkey","rsa:2048","-nodes","-days","2","-subj","/CN=NX local test "+name,"-addext","basicConstraints=critical,CA:TRUE","-addext","keyUsage=critical,keyCertSign,cRLSign","-keyout",root/(name+".key"),"-out",root/(name+".pem"))
def leaf(root,name,ip):
    openssl("req","-new","-newkey","rsa:2048","-nodes","-subj","/CN="+ip,"-keyout",root/(name+".key"),"-out",root/(name+".csr"))
    ext=root/(name+".ext");ext.write_text("basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\nsubjectAltName=IP:"+ip+"\n")
    openssl("x509","-req","-in",root/(name+".csr"),"-CA",root/"ca.pem","-CAkey",root/"ca.key","-set_serial","1" if name=="good" else "2","-days","2","-sha256","-extfile",ext,"-out",root/(name+".pem"))
class Handler(http.server.BaseHTTPRequestHandler):
    def answer(self,status,body,headers=()):
        self.send_response(status)
        self.send_header("Content-Length",str(len(body)))
        for k,v in headers:self.send_header(k,v)
        self.end_headers();self.wfile.write(body)
        print(status,self.command,self.path,flush=True)
    def do_GET(self):
        routes={"/health":(200,b"NX-XHTTP-OK"),"/denied":(401,b"DENIED"),"/forbidden":(403,b"FORBIDDEN")}
        if self.path=="/redirect":return self.answer(302,b"REDIRECT",[("Location","/health")])
        self.answer(*routes.get(self.path,(404,b"NOT FOUND")))
    def do_POST(self):
        self.connection.settimeout(5)
        n=int(self.headers.get("Content-Length","0"))
        if self.path!="/echo" or not 0<n<=128:return self.answer(400,b"BAD")
        self.answer(200,self.rfile.read(n))
    def log_message(self,*args):pass
class Server(http.server.ThreadingHTTPServer):
    def handle_error(self, request, address):
        if not isinstance(sys.exc_info()[1], (ssl.SSLError, BrokenPipeError, ConnectionResetError)):
            super().handle_error(request,address)
def serve(root,ip,port,name):
    s=Server((ip,port),Handler)
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(root/(name+".pem"), root/(name+".key"))
    s.socket=ctx.wrap_socket(s.socket,server_side=True,do_handshake_on_connect=False)
    return s
def main():
    p=argparse.ArgumentParser();p.add_argument("--ip",required=True);p.add_argument("--output",required=True);a=p.parse_args()
    ip=str(ipaddress.IPv4Address(a.ip))
    if not (ipaddress.IPv4Address(ip).is_private or ipaddress.IPv4Address(ip).is_loopback):raise SystemExit("Use a private LAN address")
    os.umask(0o077)
    out=pathlib.Path(a.output).expanduser();out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nx-tls-") as tmp:
        root=pathlib.Path(tmp);ca(root,"ca");ca(root,"other-ca");leaf(root,"good",ip);leaf(root,"wrong","192.0.2.1")
        with serve(root,ip,8443,"good") as good,serve(root,ip,8444,"wrong") as wrong:
            for n in ("ca.pem","other-ca.pem"):shutil.copyfile(root/n,out/n)
            (out/"host.txt").write_text(ip+"\n")
            for s in (good,wrong):threading.Thread(target=s.serve_forever,daemon=True).start()
            print("READY: HTTPS 8443 / wrong-host test 8444",flush=True);print("COPY FOLDER:",out,flush=True)
            try:
                while True:time.sleep(1)
            except KeyboardInterrupt:pass
            for s in (good,wrong):s.shutdown()
if __name__=="__main__":main()
