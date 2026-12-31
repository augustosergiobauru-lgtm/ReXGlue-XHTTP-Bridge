"""Read-only SDK export/mapping metadata audit of an owner-provided NRO.

No extraction or distribution of game code. Requires Python 3 and NumPy.
Output addresses are file-relative ARM64 offsets or mapped guest addresses,
not runtime host addresses. Mapping candidates must be reviewed independently;
direct branch counts do not prove execution or exclude indirect references.
"""
import argparse
import bisect
import hashlib
import json
import mmap
import re
import struct
import numpy as np


def sx(v, n):
    return v - (1 << n) if v & (1 << (n-1)) else v


def audit(path):
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        def u32(off):
            return struct.unpack_from("<I", m, off)[0]

        def u64(off):
            return struct.unpack_from("<Q", m, off)[0]

        if len(m) < 0x80 or m[16:20] != b"NRO0":
            raise ValueError("not an NRO0 file")
        text, size = u32(0x20), u32(0x24)
        if text % 4 or size % 4 or text + size > len(m):
            raise ValueError("invalid text span")
        mod = u32(4)
        if m[mod:mod+4] != b"MOD0":
            raise ValueError("missing MOD0")
        dyn = mod + u32(mod+4)
        tags = {}
        for i in range(256):
            tag, value = struct.unpack_from("<QQ", m, dyn+i*16)
            if tag == 0:
                break
            tags[tag] = value
        else:
            raise ValueError("unterminated dynamic table")
        if tags.get(37) != 8 or 36 not in tags or 35 not in tags or tags[35] % 8:
            raise ValueError("unsupported RELR format")
        if tags[36]+tags[35] > len(m):
            raise ValueError("truncated RELR table")
        relocs = set()
        base = 0
        for i in range(tags[36], tags[36]+tags[35], 8):
            v = u64(i)
            if v & 1:
                relocs.update(base+(j-1)*8 for j in range(1,64) if v & (1<<j))
                base += 63*8
            else:
                relocs.add(v)
                base = v+8
        mappings = {}
        for loc in relocs:
            if loc < 8 or loc+8 > len(m):
                continue
            host, guest = u64(loc), u64(loc-8)
            if text <= host < text+size and host % 4 == 0 and 0x80000000 <= guest < 0xa0000000 and guest % 4 == 0:
                mappings.setdefault(host, []).append((guest,loc))
        keys = sorted(mappings)
        exports = {}
        for match in re.finditer(rb"NetDll_XHttp[A-Za-z]+\x00", m):
            name = match.group()[:-1].decode()
            o = match.start()
            rec = o-10
            if rec < 0 or rec % 8 or rec not in relocs or m[o-2:o] != b"\x00\x01":
                continue
            addr = u64(rec)
            if not text <= addr < text+size-12:
                continue
            a,b,c = struct.unpack_from("<III", m, addr)
            # SDK public ExportRecord + ADRP/ADD x0; tail B to common stub.
            if (a&0x9f00001f)!=0x90000000 or (b&0xffc003ff)!=0x91000000 or (c&0xfc000000)!=0x14000000:
                continue
            ptr=(addr&~4095)+(sx(((a>>5)&0x7ffff)<<2|((a>>29)&3),21)<<12)+((b>>10)&4095)
            if ptr != rec+8:
                continue
            dest=addr+8+4*sx(c&0x3ffffff,26)
            exports[addr]={"name":name,"record":rec,"export_arm64":addr,"stub_target":dest,
                           "direct_to_export":[],"mapped_thunks":[]}
        if not exports:
            raise ValueError("no matching public SDK export records")
        def branches(targets):
            dests = np.array(list(targets),dtype=np.int64)
            found = {k:[] for k in targets}
            for off in range(text,text+size,4*1024*1024):
                n=min(4*1024*1024,text+size-off)
                arr=np.frombuffer(m,dtype="<u4",count=n//4,offset=off)
                ii=np.flatnonzero((arr&0x7c000000)==0x14000000)
                words=arr[ii]
                imm=(words&0x03ffffff).astype(np.int64)
                imm[imm>=0x02000000]-=0x04000000
                dst=off+ii.astype(np.int64)*4+imm*4
                for j in np.flatnonzero(np.isin(dst,dests)):
                    found[int(dst[j])].append({"offset":off+int(ii[j])*4,"kind":"BL" if int(words[j])&0x80000000 else "B"})
                del arr
            return found
        for addr,sites in branches(exports).items():
            e=exports[addr]
            e["direct_to_export"]=sites
            for site in sites:
                if site["kind"]!="B":continue
                i=bisect.bisect_right(keys,site["offset"])-1
                if i<0:continue
                k=keys[i]
                if site["offset"]-k>64 or len(mappings[k])!=1:continue
                g,rec=mappings[k][0]
                e["mapped_thunks"].append({"arm64":k,"guest_candidate":g,"mapping_record":rec})
        all_thunks={t["arm64"] for e in exports.values() for t in e["mapped_thunks"]}
        callers=branches(all_thunks) if all_thunks else {}
        for e in exports.values():
            for t in e["mapped_thunks"]:
                t["direct_callers"]=callers[t["arm64"]]
        return {"sha256":hashlib.sha256(m).hexdigest(),"size":len(m),"text_size":size,
                "export_count":len(exports),"exports":sorted(exports.values(),key=lambda e:e["name"])}


if __name__ == "__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("nro")
    print(json.dumps(audit(parser.parse_args().nro),indent=2))
