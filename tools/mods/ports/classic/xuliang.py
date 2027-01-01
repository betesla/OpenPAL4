"""M01: create a local, version-locked M19 overlay, never touch the player's CPK."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
BASELINE = "98741fd8977c63808834b2fa01c40336cf3d0f7e9e24acc9e9269b5d6c6f4490"
KEY = "vfs/m19.csb"
MOD = "classic.xuliang"
# AngelScript 2.2: expanded instruction widths, matching game/core/scripting/csb.cpp.
WIDTH = (
    6,6,8,4,6,4,4,6,6,4,4,4,8,6,8,8,
    8,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
    6,8,12,4,4,4,4,4,4,4,4,4,4,4,4,4,
    4,4,4,4,4,4,4,4,4,4,6,8,8,8,8,8,
    8,8,8,8,8,8,8,8,8,8,8,8,4,12,8,6,
    6,6,8,4,4,4,6,6,4,4,8,
)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def call_operand(data, expected):
    # Not a general CSB reader. Restrict decoding to the unique no-argument
    # void func2001 on a pinned module, and walk compact instruction boundaries.
    header = struct.pack("<I8sBIIII", 8, b"func2001", 0, 69, 0, 0, 0)
    if data.count(header) != 1 or struct.unpack_from("<I", data)[0] != len(data) - 4:
        raise ValueError("M19.func2001: missing/ambiguous declaration or invalid outer length")
    offset = data.index(header) + len(header)
    func_id, remaining = struct.unpack_from("<II", data, offset)
    if func_id != 6 or not 0 < remaining <= len(data) * 4:
        raise ValueError("M19.func2001: unexpected function identity or size")
    offset += 8
    code, positions = [], []
    while remaining:
        if offset >= len(data) or data[offset] >= len(WIDTH):
            raise ValueError("unknown/truncated opcode")
        op = data[offset]
        width = WIDTH[op]
        if remaining < width or offset + width - 3 > len(data):
            raise ValueError("invalid instruction boundary")
        code.append((op, int.from_bytes(data[offset+1:offset+width-3], "little", signed=True)))
        positions.append(offset+1)
        remaining -= width
        offset += width-3
    # global_mvar == 161100, BC_JNZ; BC_PSHC4 operands are pushed right-to-left.
    if code[2:4] != [(99, -1), (95, 161100)] or code[4][0] != 16:
        raise ValueError("M19.func2001: unexpected story guard")
    calls = [i for i, insn in enumerate(code) if insn == (97, -92)]
    if len(calls) != 1 or code[calls[0]-3:calls[0]] != [(108, 0), (2, 1), (2, expected)]:
        raise ValueError("M19.func2001: expected one anchored giAddCombatMonster(old, 1)")
    return positions[calls[0]-1]


def patch(original):
    if sha(original) != BASELINE:
        raise ValueError("M19.csb differs from the tested baseline; do not shadow another patch")
    pos = call_operand(original, 2573)
    result = original[:pos] + struct.pack("<I", 2726) + original[pos+4:]
    if call_operand(result, 2726) != pos or len(original) != len(result):
        raise ValueError("patched instruction failed verification")
    return result, dict(module="M19", entry="func2001", story=161100, op="giAddCombatMonster",
                        old=[2573, 1], new=[2726, 1], operandOffset=pos,
                        input=sha(original), output=sha(result), bytes=len(result))


def build(args):
    if args.csb.stat().st_size != 115518:
        raise ValueError("not the supported M19.csb")
    data, report = patch(args.csb.read_bytes())
    if not args.output:
        return report
    if not args.host or not args.key or args.output.suffix != ".p4mod":
        raise ValueError("building requires --host, --key and a .p4mod output")
    if args.output.resolve().is_relative_to(HERE.parents[3]):
        raise ValueError("local game material must stay outside the source tree")
    args.output.parent.mkdir(exist_ok=True, parents=True)
    manifest = dict(format=1, id=MOD, role="extension", version="1.0.0", hostApi="^1.0.0",
                    requires={"packages":{"pal4.base":"^1.0.0"}}, resources={KEY:"content/m19.csb"})
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        project = Path(tmp)
        (project/"content").mkdir()
        (project/"content/m19.csb").write_bytes(data)
        (project/"mod.json").write_text(json.dumps(manifest), encoding="utf-8")
        raw = subprocess.check_output([sys.executable, "-B", HERE.parents[1]/"build.py",
                                       project, args.output, "--key", args.key, "--host", args.host])
        report["package"] = json.loads(raw)["data"]
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("csb", type=Path, help="local original M19.csb taken from script.cpk")
    for flag in ("output", "key", "host"):
        p.add_argument("--"+flag, type=Path)
    print(json.dumps(build(p.parse_args()), indent=2))
