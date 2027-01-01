"""Start ephemeral localhost HTTPS, issue local test credentials, run C++ bridge."""
import os
import pathlib
import subprocess
import sys
import tempfile
import threading
from session_server import make_server


def cert(root, name):
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                    "-days", "1", "-subj", "/CN=localhost",
                    "-addext", "subjectAltName=DNS:localhost",
                    "-keyout", str(root/(name+".key")), "-out", str(root/(name+".pem"))],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def main():
    with tempfile.TemporaryDirectory() as temp:
        root = pathlib.Path(temp)
        cert(root, "trusted")
        cert(root, "untrusted")
        server = make_server(root/"trusted.pem", root/"trusted.key", ttl=3.0)
        credentials = root/"credentials.txt"
        fd = os.open(credentials, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w") as f:
            for subject, role in (("owner", True), ("other", True), ("reader", False)):
                f.write(server.sessions.issue(subject, role)+"\n")
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()),
                            f"https://localhost:{server.server_port}",
                            str(root/"trusted.pem"), str(root/"untrusted.pem"), str(credentials)],
                           check=True, timeout=30)
        finally:
            server.shutdown()
            server.server_close()
            thread.join(timeout=5)


if __name__ == "__main__":
    main()
