import hashlib
import hmac
import http.server
import re
import secrets
import ssl
import threading
import time


class Sessions:
    def __init__(self, ttl=30.0):
        self.ttl = ttl
        self.lock = threading.Lock()
        self.principals = {}
        self.sessions = {}

    def issue(self, subject, can_create):
        token = secrets.token_urlsafe(32)
        with self.lock:
            self.principals[hashlib.sha256(token.encode()).digest()] = (subject, can_create)
        return token

    def authenticate(self, header):
        if not header or not re.fullmatch(r"Bearer [A-Za-z0-9_-]{43}", header):
            return None
        digest = hashlib.sha256(header[7:].encode()).digest()
        with self.lock:
            for key, principal in self.principals.items():
                if hmac.compare_digest(key, digest):
                    return principal
        return None

    def prune(self):
        now = time.monotonic()
        for key in list(self.sessions):
            if self.sessions[key][1] <= now:
                del self.sessions[key]

    def create(self, principal):
        if not principal[1]:
            return 403, b"forbidden"
        with self.lock:
            self.prune()
            if len(self.sessions) >= 64:
                return 429, b"capacity"
            key = secrets.token_hex(16)
            self.sessions[key] = (principal[0], time.monotonic() + self.ttl)
            return 201, key.encode("ascii")

    def access(self, principal, key, delete=False):
        with self.lock:
            self.prune()
            entry = self.sessions.get(key)
            # A different principal cannot discover another user's session.
            if entry is None or entry[0] != principal[0]:
                return 404, b"not found"
            if delete:
                del self.sessions[key]
                return 204, b""
            return 200, b"active"


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *_args):
        pass  # Do not print headers, bearer tokens, session IDs or URLs.

    def reply(self, code, body=b"", extra=()):
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        if code == 401:
            self.send_header("WWW-Authenticate", 'Bearer realm="local-session-lab"')
        for key, value in extra:
            self.send_header(key, value)
        self.end_headers()
        if body:
            self.wfile.write(body)

    def handle_request(self, method):
        self.connection.settimeout(3)
        auth = self.headers.get_all("Authorization") or []
        principal = self.server.sessions.authenticate(auth[0] if len(auth) == 1 else None)
        if principal is None:
            return self.reply(401, b"unauthorized")
        lengths = self.headers.get_all("Content-Length") or []
        if self.headers.get("Transfer-Encoding") or lengths not in ([], ["0"]):
            return self.reply(400, b"unexpected body")
        if method == "POST" and self.path == "/v1/sessions":
            return self.reply(*self.server.sessions.create(principal))
        if method == "GET" and self.path == "/v1/redirect":
            return self.reply(302, b"redirect", (("Location", "/v1/sessions"),))
        m = re.fullmatch(r"/v1/sessions/([0-9a-f]{32})", self.path)
        if m and method in ("GET", "DELETE"):
            if method == "DELETE" and not principal[1]:
                return self.reply(403, b"forbidden")
            return self.reply(*self.server.sessions.access(principal, m[1], method == "DELETE"))
        return self.reply(404, b"not found")

    def do_POST(self):
        self.handle_request("POST")

    def do_GET(self):
        self.handle_request("GET")

    def do_DELETE(self):
        self.handle_request("DELETE")


"""Optional durable storage for the original loopback session lab.

Lab tokens remain process-local; only session IDs, lab subjects and expiry are
persisted. No title identity, protocol, credentials or network routes.
"""
from contextlib import closing
from pathlib import Path
import math
import os
import secrets
import sqlite3
import time


class SQLiteSessions(Sessions):
    def __init__(self, path, ttl=30.0, clock=time.time):
        if not math.isfinite(ttl) or not 0 < ttl <= 3600:
            raise ValueError("invalid lab session TTL")
        super().__init__(ttl)
        self.path = Path(path)
        self.clock = clock
        # A local lab database must reside in the caller's private directory.
        # Do not change permissions of a preexisting file or follow symlinks.
        if self.path.is_symlink():
            raise ValueError("database symlink is not allowed")
        try:
            fd = os.open(self.path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except FileExistsError:
            if not self.path.is_file() or self.path.is_symlink():
                raise ValueError("database must be a regular file")
            if os.name == "posix" and self.path.stat().st_mode & 0o077:
                raise ValueError("database must have private permissions")
        else:
            os.close(fd)
        with closing(self.connect()) as db, db:
            db.execute("CREATE TABLE IF NOT EXISTS lab_session ("
                       "id TEXT PRIMARY KEY, subject TEXT NOT NULL, expires REAL NOT NULL)")
            db.execute("CREATE INDEX IF NOT EXISTS lab_session_expiry ON lab_session(expires)")

    def connect(self):
        return sqlite3.connect(self.path, timeout=5.0)

    def prune(self, db, now):
        db.execute("DELETE FROM lab_session WHERE expires <= ?", (now,))

    def create(self, principal):
        if not principal[1]:
            return 403, b"forbidden"
        # The DB transaction serializes cap check + insert across processes.
        with closing(self.connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            now = self.clock()
            self.prune(db, now)
            if db.execute("SELECT COUNT(*) FROM lab_session").fetchone()[0] >= 64:
                return 429, b"capacity"
            key = secrets.token_hex(16)
            db.execute("INSERT INTO lab_session VALUES (?, ?, ?)",
                       (key, principal[0], now + self.ttl))
            return 201, key.encode("ascii")

    def access(self, principal, key, delete=False):
        if delete and not principal[1]:
            return 403, b"forbidden"
        with closing(self.connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            self.prune(db, self.clock())
            entry = db.execute("SELECT subject FROM lab_session WHERE id = ?", (key,)).fetchone()
            if entry is None or entry[0] != principal[0]:
                return 404, b"not found"
            if delete:
                db.execute("DELETE FROM lab_session WHERE id = ?", (key,))
                return 204, b""
            return 200, b"active"

import argparse
import sys
import ipaddress
import subprocess
import tempfile
import zipfile
import shutil

class MobileHandler(Handler):
    def setup(self):
        self.request.settimeout(6)
        self.request.do_handshake()
        super().setup()

    def reply(self, code, body=b"", extra=()):
        super().reply(code,body,extra)
        print(self.command if self.command in ('POST','GET','DELETE') else 'HTTP',code,flush=True)

class MobileServer(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        print("Falha de conexao. Confira relogio, certificado e Wi-Fi.",flush=True)

def run(ip, output, seconds=900):
    addr=ipaddress.IPv4Address(ip)
    if not any(addr in ipaddress.ip_network(net) for net in
               ("192.168.0.0/16","10.0.0.0/8","172.16.0.0/12","127.0.0.0/8")):
        raise ValueError("Use apenas seu IPv4 de rede local")
    if not shutil.which('openssl'):
        raise SystemExit("No Termux execute pkg install openssl-tool")
    with tempfile.TemporaryDirectory(dir=Path.home()) as d:
        root=Path(d)
        key=root/'private.key'
        cert=root/'lab.pem'
        subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','2',
                        '-subj','/CN=sessions.test','-addext','subjectAltName=DNS:sessions.test',
                        '-addext','basicConstraints=critical,CA:TRUE',
                        '-keyout',str(key),'-out',str(cert)],check=True,stderr=subprocess.DEVNULL)
        context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.minimum_version=ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(cert,key)
        with MobileServer((str(addr),28617),MobileHandler) as srv:
            srv.socket=context.wrap_socket(srv.socket,server_side=True,do_handshake_on_connect=False)
            srv.sessions=SQLiteSessions(root/'sessions.sqlite',ttl=120)
            token=srv.sessions.issue("lab",True)
            base="switch/ReXGlue-Sessions/"
            with zipfile.ZipFile(output,'x') as z:
                if sys.argv[0].endswith('.pyz'):
                    with zipfile.ZipFile(sys.argv[0]) as package:
                        app=package.read('ReXGlue-Sessions.nro')
                        if app[16:20]!=b'NRO0':
                            raise ValueError("NRO invalido")
                        z.writestr(base+'ReXGlue-Sessions.nro',app)
                z.writestr(base+'lab.txt',token+'\n')
                z.writestr(base+'server.txt',str(addr)+'\n')
                z.write(cert,base+'lab.pem')
            print("PRONTO",addr,"porta 28617. Extraia",output,"na raiz do SD. Valido por",seconds,"segundos.",flush=True)
            srv.timeout=0.5
            end=time.monotonic()+seconds
            try:
                while time.monotonic()<end:
                    srv.handle_request()
            except KeyboardInterrupt:
                pass
            finally:
                srv.server_close()
                output.unlink(missing_ok=True)
                print("Encerrado. Configuracao expirada.",flush=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument('--bind',required=True)
    args=parser.parse_args()
    try:
        run(args.bind,Path.cwd()/("Sessao-"+secrets.token_hex(3)+".zip"))
    except OSError as error:
        raise SystemExit("Confira IP do Wi-Fi, porta e permissoes: "+str(error))
