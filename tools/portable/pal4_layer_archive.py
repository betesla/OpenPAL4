"""Read-only DataMaker parity with shared/saves/layer_archive.h; never decode a MOD payload."""
import struct
import zlib

MAGIC = b"P4LAY001"
MAX_SAVE = 64 << 20


def validate_layer_archive(raw):
    def require(valid, reason):
        if not valid:
            raise ValueError("分层存档损坏：" + reason)

    require(raw.startswith(MAGIC) and 12 <= len(raw) <= MAX_SAVE, "格式或长度")
    body = memoryview(raw)[:-4]
    require(zlib.crc32(body) == struct.unpack_from("<I", raw, len(body))[0], "整档 CRC32")
    offset = len(MAGIC)

    def number():
        nonlocal offset
        require(offset + 4 <= len(body), "字段截断")
        offset += 4
        return struct.unpack_from("<I", body, offset - 4)[0]

    def blob(limit):
        nonlocal offset
        size = number()
        require(size <= limit and offset + size <= len(body), "数据长度")
        offset += size
        return body[offset-size:offset]

    def text():
        value = bytes(blob(256))
        require(b"\0" not in value, "元数据含 NUL")
        return value

    world, lineage, snapshot, parent, _lock = (text() for _ in range(5))
    require(world and lineage and snapshot and snapshot != parent, "谱系")
    base = blob(MAX_SAVE)
    require(len(base) >= 4 + 0x34 and struct.unpack_from("<I", base)[0] <= len(base) - 4 - 0x34,
            "基础存档头")
    blob(1 << 20)  # embedded preview
    blob(64 << 10)  # private runtime state
    count = number()
    require(count <= 256, "层数")
    seen = set()
    for _ in range(count):
        package, author, _baseline = text(), text(), text()
        schema, deps = number(), number()
        require(package and author and schema and (package, author) not in seen, "层身份或版本")
        seen.add((package, author))
        require(deps <= 64, "依赖数")
        for _ in range(deps):
            require(text(), "空依赖")
        require(zlib.crc32(blob(8 << 20)) == number(), "层 CRC32")
    require(offset == len(body), "末尾多余字节")
