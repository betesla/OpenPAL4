"""Read back the exact archive authenticated by a native acceptance plan."""
import hashlib
import json
import struct


def check(ok):
    if not ok:
        raise ValueError("signed test package does not match the plan or archive layout")


def signed_assets(lib,lock,owner):
    # The native plan has already checked the envelope. Inspect exactly its bytes,
    # not the independently editable author project, for the structural tests.
    data = (lib/(owner+".p4mod")).read_bytes()
    check(hashlib.sha256(data).hexdigest()==lock["packages"][owner]["digest"])
    check(data.startswith(b"P4MOD1\r\n"))
    files = {}
    pos = 12
    for _ in range(struct.unpack_from("<I",data,8)[0]):
        size,length = struct.unpack_from("<II",data,pos)
        pos += 8
        name = data[pos:pos+size].decode("ascii")
        pos += size
        files[name] = data[pos:pos+length]
        pos += length
    check(pos+64==len(data))
    return {k:files[v] for k,v in json.loads(files["mod.json"])["resources"].items()}
