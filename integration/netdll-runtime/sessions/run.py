"""Local integration only. Pass a built netdll-tls or native binary."""
import pathlib, tempfile, subprocess, threading, sys
from session_server import make_server
from sqlite_sessions import SQLiteSessions

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    cert, key = root/'localhost.pem', root/'localhost.key'
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1',
                    '-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost',
                    '-keyout',str(key),'-out',str(cert)],check=True,stderr=subprocess.DEVNULL)
    sessions = SQLiteSessions(root/'lab.sqlite')
    server = make_server(cert,key,sessions=sessions)
    worker = threading.Thread(target=server.serve_forever,daemon=True)
    worker.start()
    try:
        subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()), str(server.server_port),
                        str(cert),'--sessions'],input=sessions.issue('local-lab',True)+'\n',
                       text=True,check=True,timeout=25)
        with sessions.connect() as db:
            if db.execute('SELECT count(*) FROM lab_session').fetchone()[0]:
                raise RuntimeError('session still in database')
        print('PASS SQLite cleanup')
    finally:
        server.shutdown()
        server.server_close()
        worker.join()
