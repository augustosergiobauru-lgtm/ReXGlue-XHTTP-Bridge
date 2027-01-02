"""Original, local HTTPS session service. Not an EA/Xbox/Nintendo service.

Tokens are granted by this service only, not substituted for platform identity.
This is a loopback interoperability lab, not a production authentication system.
"""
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


def make_server(certificate, private_key, ttl=30.0, sessions=None):
    # Intentionally loopback-only: no externally reachable service.
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.sessions = Sessions(ttl) if sessions is None else sessions
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(str(certificate), str(private_key))
    server.socket = context.wrap_socket(server.socket, server_side=True)
    return server

