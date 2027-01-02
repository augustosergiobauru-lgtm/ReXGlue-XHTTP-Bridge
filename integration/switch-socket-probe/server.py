"""Independent TCP diagnostic endpoint. No game protocol, credentials or accounts."""
import argparse
import ipaddress
import socket
import time

PORT = 28616
PING = b"REXNET1?"
PONG = b"REXNET1!"
LAN = tuple(ipaddress.ip_network(x) for x in ("127.0.0.0/8", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))

def allowed(ip):
    address = ipaddress.IPv4Address(ip)
    return any(address in network for network in LAN)

def exchange(conn):
    conn.settimeout(6)
    data = bytearray()
    while len(data) < 16:
        chunk = conn.recv(16 - len(data))
        if not chunk:
            raise ValueError("truncated request")
        data.extend(chunk)
    if data[:8] != PING:
        raise ValueError("unexpected protocol")
    response = PONG + data[8:]
    conn.sendall(response[:5])
    time.sleep(.12)
    conn.sendall(response[5:])
    conn.shutdown(socket.SHUT_WR)
    return bytes(data[8:]).hex()

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", required=True, help="Private IPv4 of the Termux phone")
    args = parser.parse_args()
    if not allowed(args.bind):
        parser.error("only explicit private IPv4 or loopback allowed")
    with socket.socket() as listener:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind((args.bind, PORT))
        listener.listen(4)
        print(f"LAB READY: {args.bind}:{PORT}", flush=True)
        while True:
            conn, peer = listener.accept()
            with conn:
                if not allowed(peer[0]):
                    continue
                try:
                    nonce = exchange(conn)
                    print(f"PASS: {peer[0]} nonce={nonce}", flush=True)
                except (OSError, ValueError) as e:
                    print(f"FAIL: {e}", flush=True)

if __name__ == "__main__":
    main()
