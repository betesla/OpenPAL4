"""Index PAL4 effect documents and dependencies without assuming a playback duration."""

import argparse
import collections
import json
import math
import pathlib
import struct


class Reader:
    def __init__(self, b):
        self.b = b
        self.p = 0

    def take(self, n):
        if n < 0 or self.p + n > len(self.b):
            raise ValueError("truncated")
        r = self.b[self.p : self.p + n]
        self.p += n
        return r

    def u(self):
        return struct.unpack("<I", self.take(4))[0]

    def s(self):
        return self.take(self.u()).decode("gb18030", errors="replace")

    def node(self, d=0):
        if d > 64:
            raise ValueError("depth")
        n = self.s()
        a = {}
        for _ in range(self.u()):
            t = self.u()
            k = self.s()
            if t == 0:
                v = struct.unpack("<b", self.take(1))[0]
            elif t == 1:
                v = struct.unpack("<i", self.take(4))[0]
            elif t == 2:
                v = struct.unpack("<f", self.take(4))[0]
            elif t == 3:
                v = self.s()
            elif t == 4:
                v = self.take(self.u()).hex()
            else:
                raise ValueError("type " + str(t))
            a[k] = v
        return {
            "name": n,
            "attributes": a,
            "children": [self.node(d + 1) for _ in range(self.u())],
        }


def read(p):
    r = Reader(p.read_bytes())
    r.take(8)  # Two version words precede the root.
    root = r.node()
    return root, r.p


def walk(node):
    yield node
    for child in node["children"]:
        yield from walk(child)


def inventory(directory):
    files = sorted(
        (p for p in directory.iterdir() if p.suffix.lower() in (".eft", ".hef")),
        key=lambda p: (p.suffix.lower(), p.stem.casefold()),
    )
    stems = {p.stem.casefold(): p.stem for p in files if p.suffix.lower() == ".eft"}
    records = []
    for p in files:
        record = {
            "id": p.stem,
            "type": p.suffix[1:].lower(),
            "file": p.name,
            "bytes": p.stat().st_size,
            "dependencies": [],
            "element_counts": {},
            "timing_fields": [],
        }
        try:
            root, consumed = read(p)
            if consumed != p.stat().st_size:
                raise ValueError("trailing bytes")
            record["root"] = root["name"]
            oxn = next((n for n in root["children"] if n["name"] == "OxnList"), None)
            record["element_counts"] = (
                dict(collections.Counter(n["name"] for n in oxn["children"]))
                if oxn
                else {}
            )
            for node in walk(root):
                for k, v in node["attributes"].items():
                    if k == "Attr_EffectObject_Label" and isinstance(v, str) and v:
                        record["dependencies"].append(
                            {
                                "id": v,
                                "file": stems.get(v.casefold()),
                                "kind": "eft",
                                "attribute": k,
                            }
                        )
                    if (
                        ("Time" in k or "Life" in k)
                        and isinstance(v, (int, float))
                        and math.isfinite(v)
                    ):
                        record["timing_fields"].append(
                            {"node": node["name"], "attribute": k, "value": v}
                        )
        except (ValueError, UnicodeError, struct.error) as e:
            record["error"] = str(e)
        records.append(record)
    return {"schema": "pal4-effect-inventory-v1", "effects": records}


def main():
    parser = argparse.ArgumentParser(
        description="Inventory PAL4 binary EFT and HEF documents without inferring duration."
    )
    parser.add_argument("directory", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path, required=True)
    args = parser.parse_args()
    data = inventory(args.directory)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(data, ensure_ascii=False, indent=2, allow_nan=False) + "\n",
        encoding="utf-8",
    )
    errors = sum("error" in x for x in data["effects"])
    print(f"{len(data['effects'])} files, {errors} parse errors")
    return int(errors > 0)


if __name__ == "__main__":
    raise SystemExit(main())
