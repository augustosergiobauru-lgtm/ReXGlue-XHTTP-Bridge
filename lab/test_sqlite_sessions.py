import concurrent.futures
import pathlib
import sqlite3
import ssl
import subprocess
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from session_server import make_server
from sqlite_sessions import SQLiteSessions


class DurableSessions(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.path = self.root/"sessions.sqlite"
        self.now = 1000.0
        self.clock = lambda: self.now

    def store(self, ttl=30):
        return SQLiteSessions(self.path, ttl, self.clock)

    def test_restart_and_ephemeral_tokens(self):
        first=self.store()
        old=first.issue("owner", True)
        status, key=first.create(("owner", True))
        self.assertEqual(status,201)
        second=self.store()
        self.assertIsNone(second.authenticate("Bearer "+old))
        new=second.issue("owner", True)
        self.assertEqual(second.access(second.authenticate("Bearer "+new),key.decode())[0],200)
        with sqlite3.connect(self.path) as db:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM lab_session").fetchone()[0],1)
        self.assertNotIn(old.encode(),self.path.read_bytes())

    def test_scope_and_isolation(self):
        a=self.store()
        self.assertEqual(a.create(("reader",False))[0],403)
        key=a.create(("owner",True))[1].decode()
        self.assertEqual(a.access(("other",True),key)[0],404)
        self.assertEqual(a.access(("owner",False),key,True)[0],403)
        self.assertEqual(a.access(("owner",True),key,True)[0],204)
        self.assertEqual(self.store().access(("owner",True),key)[0],404)

    def test_expiry_survives_restart(self):
        key=self.store(ttl=5).create(("owner",True))[1].decode()
        self.now+=6
        self.assertEqual(self.store().access(("owner",True),key)[0],404)

    def test_concurrent_capacity(self):
        stores=[self.store() for _ in range(4)]
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            results=list(pool.map(lambda i: stores[i%4].create(("owner",True))[0],range(80)))
        self.assertEqual(results.count(201),64)
        self.assertEqual(results.count(429),16)

    def test_https_restart(self):
        cert=self.root/"ca.pem"; keyfile=self.root/"ca.key"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                        "-subj","/CN=localhost","-addext","subjectAltName=DNS:localhost",
                        "-keyout",str(keyfile),"-out",str(cert)],check=True,
                        stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        ctx=ssl.create_default_context(cafile=str(cert))
        def call(server, token, method, path):
            request=urllib.request.Request(f"https://localhost:{server.server_port}"+path,
              headers={"Authorization":"Bearer "+token},method=method)
            try:
                with urllib.request.urlopen(request,context=ctx,timeout=3) as response:
                    return response.status,response.read()
            except urllib.error.HTTPError as e:
                with e:
                    return e.code,e.read()
        def run(store, work):
            server=make_server(cert,keyfile,sessions=store)
            worker=threading.Thread(target=server.serve_forever,daemon=True);worker.start()
            try: return work(server,store)
            finally: server.shutdown();server.server_close();worker.join(3)
        def first(server,store):
            token=store.issue("owner",True)
            status,body=call(server,token,"POST","/v1/sessions")
            self.assertEqual(status,201)
            return token,body.decode()
        old, sid=run(self.store(),first)
        def second(server,store):
            path="/v1/sessions/"+sid
            owner=store.issue("owner",True);other=store.issue("other",True)
            self.assertEqual(call(server,old,"GET",path)[0],401)
            self.assertEqual(call(server,other,"GET",path)[0],404)
            self.assertEqual(call(server,owner,"GET",path)[0],200)
            self.assertEqual(call(server,owner,"DELETE",path)[0],204)
        run(self.store(),second)
        self.assertEqual(self.store().access(("owner",True),sid)[0],404)


if __name__=="__main__":
    unittest.main()
