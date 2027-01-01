"""Read-only receipt audit for PC/Android DATs. No game path or guest execution."""
import argparse
import hashlib
import json
from pathlib import Path
import zlib


def require(condition, error):
    if not condition:
        raise ValueError(error)


class Reader:
    def __init__(self, data):
        self.data = memoryview(data)
        self.pos = 0

    def take(self, size):
        self.pos += size
        require(self.pos <= len(self.data), "truncated field")
        return self.data[self.pos-size:self.pos]

    def word(self, size=4, signed=False):
        return int.from_bytes(self.take(size), "little", signed=signed)

    def count(self, cap=256):
        n = self.word()
        require(n <= cap, "field limit")
        return n

    def blob(self, cap=8 << 20):
        return self.take(self.count(cap))

    def text(self):
        return bytes(self.blob(256)).decode("utf-8")

    def checked(self):
        payload = self.blob()
        require(zlib.crc32(payload) == self.word(), "payload checksum")
        return payload

    def finish(self):
        require(len(self.data) == self.pos, "trailing bytes")


def receipts(payload, owner, schema):
    count = None
    if schema == 2:
        outer = Reader(payload)
        require(outer.take(8) == b"P4VEN002", "expected wallet v2")
        count = outer.count(100000)
        payload = outer.blob()
        outer.finish()
    r = Reader(payload)
    require(r.take(4) == b"P4L2" and r.text() == owner, "wrong ledger identity")
    rows = {}
    for _ in range(r.count(100000)):
        key, world, op = r.text(), r.text(), r.text()
        generation = r.word(8)
        require(world == "pal4.base" and key and key not in rows and op and r.word() == 0, "invalid debit")
        amount = -r.word(8, signed=True)
        require(0 < amount <= 500000 and r.word() == 0, "not a venue debit")
        rows[key] = dict(operation=op, generation=generation, amount=amount)
    r.finish()
    require(count is None or count == len(rows), "wrong receipt count")
    return rows


def entry(r, owner, namespace=None):
    baseline, schema = r.text(), r.word()
    deps = [r.text() for _ in range(r.count(64))]
    payload = r.checked()
    row = dict(schema=schema, baseline=baseline, dependencies=deps,
               bytes=len(payload), sha256=hashlib.sha256(payload).hexdigest())
    if namespace is None and (baseline, schema) == ("pal4.records:1", 1):
        inner = Reader(payload)
        require(inner.take(8) == b"P4REC001", "expected record directory")
        directory = row["records"] = []
        keys = set()
        for _ in range(inner.count()):
            space, instance = inner.text(), inner.text()
            require((space, instance) not in keys, "duplicate record")
            keys.add((space, instance))
            directory.append(dict(namespace=space, instance=instance, **entry(inner, owner, space)))
        inner.finish()
    if namespace in (None, "wallet") and baseline == "venue.1" and schema in (1, 2):
        row["receipts"] = receipts(payload, owner, schema)
    return row


def audit(data):
    require(len(data) <= 64 << 20 and len(data) >= 12, "archive length")
    r = Reader(data)
    require(r.take(8) == b"P4LAY001" and zlib.crc32(data[:-4]) == int.from_bytes(data[-4:], "little"),
            "not a valid P4LAY001")
    result = {k: r.text() for k in ("world", "lineage", "snapshot", "parent", "lock")}
    result["baseSha256"] = hashlib.sha256(r.blob(64 << 20)).hexdigest()
    r.blob(1 << 20)
    r.blob(64 << 10)
    layers = result["layers"] = []
    for _ in range(r.count()):
        owner, author = r.text(), r.text()
        layers.append(dict(owner=owner, author=author, **entry(r, owner)))
    r.take(4)
    r.finish()
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--owner")
    parser.add_argument("--receipts", type=int)
    parser.add_argument("--debit", type=int)
    parser.add_argument("--require", action="append", default=[], help="required namespace")
    args = parser.parse_args()
    require(args.file.stat().st_size <= 64 << 20, "oversized archive")
    result = audit(args.file.read_bytes())
    print(json.dumps(result, ensure_ascii=False, indent=2))
    if args.receipts is None and args.debit is None and not args.require:
        return
    layers = [x for x in result["layers"] if x["owner"] == args.owner]
    require(len(layers) == 1, "select one unambiguous --owner")
    records = layers[0].get("records", [layers[0]])
    names = {x.get("namespace") for x in records}
    require(set(args.require) <= names, "missing namespace")
    rows = [v for x in records for v in x.get("receipts", {}).values()]
    require(args.receipts is None or len(rows) == args.receipts, "receipt count mismatch")
    require(args.debit is None or sum(x["amount"] for x in rows) == args.debit, "debit mismatch")


if __name__ == "__main__":
    main()
