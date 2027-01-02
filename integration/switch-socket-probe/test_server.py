import socket
import threading
import unittest
from server import exchange, allowed, PING, PONG

class Lab(unittest.TestCase):
    def test_fragmented_and_eof(self):
        a,b = socket.socketpair()
        got=[]
        with a,b:
            def worker():
                got.append(exchange(a))
            t=threading.Thread(target=worker)
            t.start()
            b.settimeout(3)
            nonce=b'12345678'
            b.sendall(PING[:3]); b.sendall(PING[3:]+nonce)
            data=b''
            while True:
                chunk=b.recv(3)
                if not chunk: break
                data+=chunk
            t.join(3)
            self.assertEqual(data,PONG+nonce)
            self.assertEqual(got,[nonce.hex()])
            self.assertFalse(t.is_alive())
    def test_real_tcp(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0)); listener.listen(1)
            listener.settimeout(3)
            got=[]
            def worker():
                conn,_=listener.accept()
                with conn: got.append(exchange(conn))
            t=threading.Thread(target=worker)
            t.start()
            with socket.create_connection(listener.getsockname(), timeout=3) as client:
                client.sendall(PING+b"abcdefgh")
                data=b""
                while True:
                    chunk=client.recv(5)
                    if not chunk: break
                    data+=chunk
            t.join(3)
            self.assertEqual(data,PONG+b"abcdefgh")
            self.assertEqual(got,[b"abcdefgh".hex()])
            self.assertFalse(t.is_alive())
    def test_bad_magic(self):
        a,b = socket.socketpair()
        with a,b:
            b.sendall(b'not-lab!12345678')
            with self.assertRaises(ValueError): exchange(a)
    def test_truncated(self):
        a,b = socket.socketpair()
        with a,b:
            b.sendall(PING); b.shutdown(socket.SHUT_WR)
            with self.assertRaises(ValueError): exchange(a)
    def test_private_only(self):
        for ip in ('192.168.0.1','10.0.0.1','172.31.1.2','127.0.0.1'):
            self.assertTrue(allowed(ip))
        for ip in ('8.8.8.8','0.0.0.0','172.32.0.1','169.254.0.1'):
            self.assertFalse(allowed(ip))

if __name__=='__main__': unittest.main()
