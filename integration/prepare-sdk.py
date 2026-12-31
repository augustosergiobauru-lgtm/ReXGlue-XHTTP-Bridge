"""Prepare a DISPOSABLE, pinned copy of the SDK; never run on original game files."""
import argparse, hashlib, pathlib, sys
parser=argparse.ArgumentParser()
parser.add_argument("--sdk-copy",required=True,type=pathlib.Path)
args=parser.parse_args()
root=args.sdk_copy.resolve()
if not root.name=="sdk":
    sys.exit("Expected a disposable directory named sdk")
h=root/"include/rex/system/xmemory.h"
net=root/"src/kernel/xam/xam_net.cpp"
def blob_sha(p):
    b=p.read_bytes()
    return hashlib.sha1(b"blob "+str(len(b)).encode()+b"\0"+b).hexdigest()
for p,want in [(h,"5ab632823cdc2880921b63ff534b93028fd4ae20"),(net,"c7a57bfc7234a283b85335013e38356cb1b407e8")]:
    got=blob_sha(p)
    if got!=want: sys.exit(f"Unexpected public SDK version: {p.name}: {got}")
s=h.read_text()
anchor="  uint32_t heap_base() const { return heap_base_; }"
add="""
// Host I/O lease for ordinary guest-virtual buffers only. Do not hold across
// scheduler waits or title teardown. Virtual mapping mutation already takes
// heap_mutex_; QueryRangeAccess may recursively take it on the same thread.
  std::unique_lock<std::recursive_mutex> AcquireExperimentalVirtualIoLease() {
    if (heap_type_ != HeapType::kGuestVirtual) return {};
    return std::unique_lock<std::recursive_mutex>(heap_mutex_);
  }
"""
assert s.count(anchor)==1
s=s.replace(anchor,anchor+"\n"+add)
orig=net.read_text()
out=orig
names=("Startup","Shutdown","Open","CloseHandle","Connect","SetStatusCallback","OpenRequest","SendRequest","ReceiveResponse","QueryHeaders","ReadData","WriteData","QueryOption","SetOption","DoWork","CrackUrl")
for n in names:
    line=f"REX_EXPORT_STUB(__imp__NetDll_XHttp{n});"
    assert out.count(line)==1
    out=out.replace(line,f"#if !defined(REX_XHTTP_EXPERIMENTAL_BINDING)\n{line}\n#endif")
# Check restricted exports remain byte-identical.
for n in ("QueryAuthSchemes","SetCredentials"):
    line=f"REX_EXPORT_STUB(__imp__NetDll_XHttp{n});"
    assert orig.count(line)==out.count(line)==1
h.write_text(s);net.write_text(out)
print("Prepared exact pinned SDK copy: 16 guarded XHTTP stubs, 1 virtual-heap lease. Original source untouched.")
