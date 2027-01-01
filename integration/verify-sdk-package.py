#!/usr/bin/env python3
"""Verify the public SDK host package, never title data or generated code."""
import argparse
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path

PIN="8695245484c6520319bf0694491c223954b60bee"
REQUIRED={"rexglue.exe","rexruntime.dll","provenance.json","SDK-LICENSE.txt","PORT-LICENSE.txt","THIRD_PARTY_NOTICES.md","SHA256SUMS.txt"}

def verify(path, digest):
    if path.stat().st_size>50*1024*1024:
        raise ValueError("unexpectedly large SDK archive")
    actual=hashlib.sha256(path.read_bytes()).hexdigest()
    if actual!=digest:
        raise ValueError("archive SHA256 mismatch")
    with zipfile.ZipFile(path) as z:
        entries=z.infolist()
        names={i.filename for i in entries}
        if names!=REQUIRED or len(entries)!=len(REQUIRED) or sum(i.file_size for i in entries)>100*1024*1024:
            raise ValueError("unexpected archive contents")
        if z.testzip() is not None:
            raise ValueError("archive CRC mismatch")
        manifest={}
        for line in z.read("SHA256SUMS.txt").decode("utf-8-sig").splitlines():
            m=re.fullmatch(r"([0-9a-fA-F]{64})  ([A-Za-z0-9_.-]+)",line)
            if not m or m[2] in manifest: raise ValueError("invalid manifest")
            manifest[m[2]]=m[1].lower()
        if set(manifest)!=REQUIRED-{"SHA256SUMS.txt"}:
            raise ValueError("incomplete manifest")
        for name,digest in manifest.items():
            if hashlib.sha256(z.read(name)).hexdigest()!=digest:
                raise ValueError("member SHA256 mismatch: "+name)
        for name in ("rexglue.exe","rexruntime.dll"):
            data=z.read(name)
            if data[:2]!=b"MZ" or len(data)<64:
                raise ValueError("not a Windows PE: "+name)
            pe=struct.unpack_from("<I",data,0x3c)[0]
            if pe>len(data)-6 or data[pe:pe+4]!=b"PE\0\0" or struct.unpack_from("<H",data,pe+4)[0]!=0x8664:
                raise ValueError("not a Windows x86-64 PE: "+name)
        provenance=json.loads(z.read("provenance.json").decode("utf-8-sig"))
        if provenance.get("upstream_revision")!=PIN or provenance.get("upstream")!="https://github.com/Spawnn-7/FIFA-16-nx":
            raise ValueError("unexpected SDK provenance")
        return {"status":"verified_public_sdk_package","archive_sha256":actual,"members_verified":len(manifest),"upstream_revision":PIN,"workflow_run":provenance.get("workflow_run"),"title_build":"not_attempted"}

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path)
    parser.add_argument("--sha256",required=True)
    args=parser.parse_args()
    print(json.dumps(verify(args.archive,args.sha256.lower()),indent=2))
