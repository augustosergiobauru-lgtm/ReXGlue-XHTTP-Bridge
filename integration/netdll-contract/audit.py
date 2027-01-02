"""Inventory generic SDK networking surface (public source only, no title)."""
import argparse, hashlib, json, pathlib, re

EXPECTED = {
    "src/kernel/xam/xam_net.cpp": "c7a57bfc7234a283b85335013e38356cb1b407e8",
    "src/kernel/xam/select_set.h": "118578b1197c1245402b2541b999b2cf961e65d5",
    "include/rex/kernel/xam/wsa_wait_rule.h": "44f12d9b8f4883752b44c355978cdcc8cdbdc6ed",
}
NAMES = (
    "WSAStartup", "WSACleanup", "socket", "closesocket", "connect", "shutdown",
    "send", "recv", "select", "ioctlsocket", "setsockopt", "getsockopt",
    "getsockname", "getpeername", "WSAGetLastError", "WSARecv", "WSASend",
    "WSARecvFrom", "WSASendTo", "WSAGetOverlappedResult", "XNetStartup",
    "XNetDnsLookup", "XNetDnsRelease", "XNetConnect", "XNetGetConnectStatus",
)
NOTES = {
    "XNetStartup": "startup bookkeeping; no real XNet initialization established",
    "WSAStartup": "POSIX branch fills limited information; not a network authentication result",
    "XNetDnsLookup": "placeholder: result status is nonzero error; no DNS resolution",
    "getsockname": "limited synthesized local address; not verified against actual peer",
    "WSARecvFrom": "overlapped path limited to offline sockets",
    "WSASendTo": "registered; asynchronous host semantics not verified",
    "WSAGetOverlappedResult": "registered; host overlapped operations not established",
    "socket": "guest network permission/default remains unchanged",
    "select": "guest handle sets and timing path not executed by v1",
}
def audit(root):
    for rel, want in EXPECTED.items():
        data=(root/rel).read_bytes()
        sha=hashlib.sha1(b"blob "+str(len(data)).encode()+b"\0"+data).hexdigest()
        if sha!=want: raise ValueError(f"unexpected SDK version: {rel}: {sha}")
    s=(root/"src/kernel/xam/xam_net.cpp").read_text()
    rows=[]
    for name in NAMES:
        implemented=re.search(r"REX_EXPORT\(__imp__NetDll_"+re.escape(name)+r"\s*,",s)
        stub=re.search(r"REX_EXPORT_STUB\(__imp__NetDll_"+re.escape(name)+r"\s*\)",s)
        if bool(implemented)==bool(stub): raise ValueError(f"ambiguous export {name}")
        match=implemented or stub
        rows.append({"export":"NetDll_"+name,
                     "registration":"stub" if stub else "entry",
                     "source_line":s.count("\n",0,match.start())+1,
                     "runtime_verified":False,
                     "note":NOTES.get(name,"stub" if stub else "registered; not full runtime evidence")})
    for anchor in ("dns->status = 1;", "REXCVAR_DEFINE_BOOL(guest_network, false,", "if (!socket->offline() || !OverlappedExactOn())"):
        if anchor not in s: raise ValueError(f"missing audit anchor: {anchor}")
    return {"scope":"Generic public SDK, not title imports or protocol",
            "sdk_pin":"8695245484c6520319bf0694491c223954b60bee",
            "export_count":len(rows),"entries":sum(x["registration"]=="entry" for x in rows),
            "stubs":sum(x["registration"]=="stub" for x in rows),"exports":rows}
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("sdk",type=pathlib.Path)
    a=p.parse_args()
    print(json.dumps(audit(a.sdk),indent=2))
