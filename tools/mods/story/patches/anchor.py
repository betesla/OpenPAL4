"""Prepare a numeric literal patch from a local AngelScript 2.2 void entry.

This is a drafting helper, not an alternative VM or an installation authority.
The native importer parses the complete module, rechecking shape and operands.
"""
import argparse
import json
import math
from pathlib import Path
import re
import struct

SOURCE = Path(__file__).resolve().parents[4]/"game/core/scripting"


def require(ok, why):
    if not ok:
        raise ValueError(why)


def describe(operation):
    catalog = (SOURCE/"game_function_catalog.inc").read_text(encoding="utf8")
    rows = re.findall(r'PAL4_GAME_FUNCTION\((\d+), "void (\w+)\(([^)]*)\)"\)',catalog)
    hits = [(int(index), [x.strip() for x in args.split(",")]) for index,name,args in rows if name==operation]
    require(len(hits)==1,"Expected a unique void service")
    index, types = hits[0]
    require(all(t in ("int","double","float","bool") for t in types),
            "Drafting supports numeric literals only; author string anchors in JSON")
    return index, types


def instructions(data, entry):
    source = (SOURCE/"csb.cpp").read_text(encoding="utf8")
    table = re.search(r'123> sizes=\{([^}]*)\};',source)
    require(table is not None,"CSB width table changed")
    widths = [int(x) for x in table[1].split(",")]
    require(len(widths)==123 and len(data)>=4 and struct.unpack_from("<I",data)[0]==len(data)-4,
            "Expected a complete CSB 2.2 member")
    header = struct.pack("<I",len(entry))+entry.encode("ascii")+struct.pack("<BIIII",0,69,0,0,0)
    require(data.count(header)==1,"Expected one void entry without arguments")
    offset = data.index(header)+len(header)
    _, size = struct.unpack_from("<II",data,offset)
    offset += 8
    require(0<size<=16<<20,"Unexpected function size")
    pc = 0
    while pc<size:
        require(offset<len(data) and data[offset]<len(widths),"Unknown instruction")
        code = data[offset]
        width = widths[code]
        require(offset+width-3<=len(data) and pc+width<=size,"Truncated instruction")
        operand = data[offset+1:offset+width-3]
        yield pc,code,operand
        pc += width
        offset += width-3


def draft(path, entry, operation, occurrence, replacement):
    require(path.stat().st_size<=64<<20,"CSB too large")
    module = path.stem.upper()
    require(all(re.fullmatch(r"[A-Za-z_0-9]{1,80}",s) for s in (module,entry)), "Invalid identifier")
    index,types = describe(operation)
    calls=[]
    jumps=set()
    cue=None
    seq=[]
    for pc,code,bits in instructions(path.read_bytes(),entry):
        require(code!=85, "Indexed jump in target")
        if code in (14,15,16,91,92,93,94):
            jumps.add(pc+8+int.from_bytes(bits,"little",signed=True))
        if code==108:
            cue=pc
            seq=[]
        elif code==97 and int.from_bytes(bits,"little",signed=True)==-index:
            calls.append((cue,pc,seq))
            seq=[]
            cue=None
        elif cue is not None and len(seq)<=len(types):
            seq.append((code,bits))
    require(0<=occurrence<len(calls),f"Occurrence not found ({len(calls)} calls)")
    start,end,seq=calls[occurrence]
    require(start is not None and len(seq)==len(types) and not any(start<j<=end for j in jumps),
            "Not a standalone literal statement")
    require(isinstance(replacement,list) and len(replacement)==len(types),"Wrong argument count")
    old=[]
    changed=False
    for kind,(code,bits),new in zip(types,reversed(seq),replacement):
        require(code==66 if kind=="double" else code in (2,63),"Dynamic argument")
        if code==63:
            bits=bytes(4)
        fmt={"int":"<i","bool":"<i","float":"<f","double":"<d"}[kind]
        value=struct.unpack(fmt,bits)[0]
        if kind=="bool":
            require(value in (0,1) and type(new) is bool,"Expected a boolean")
            value=bool(value)
        elif kind=="int":
            require(type(new) is int and -(1<<31)<=new<(1<<31),"Expected a signed integer")
        else:
            require(type(new) in (int,float) and math.isfinite(new) and math.isfinite(value),"Expected finite numeric args")
        delta=struct.pack(fmt,new)!=bits
        require(not delta or code!=63,"Implicit zero cannot be changed")
        changed |= delta
        old.append(value)
    require(changed,"Patch would be a no-op")
    return {"format":1,"edits":[dict(module=module,entry=entry,op=operation,occurrence=occurrence,
                                  count=len(calls),expected=old,args=replacement)]}


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csb",type=Path)
    parser.add_argument("entry")
    parser.add_argument("service")
    parser.add_argument("args",type=json.loads,help="new JSON argument list, in source order")
    parser.add_argument("--occurrence",type=int,default=0)
    a=parser.parse_args()
    try:
        print(json.dumps(draft(a.csb,a.entry,a.service,a.occurrence,a.args),indent=2))
    except (ValueError,struct.error,OverflowError) as error:
        parser.error(str(error))
