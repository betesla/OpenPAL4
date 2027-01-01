"""Offline conversion of original-path sound banks, with no audio synthesis or download."""
from hashlib import sha256
import json
import re
from converters.installed import check, write
from converters.voice_source import SOUND, members


def bank(files, project, store, *, expected):
    sizes = {"mp3": 0, "wav": 0}
    resources = {}
    store.mkdir(parents=True, exist_ok=True)
    for key, data in files:
        match = re.fullmatch(r"palsound/([a-z0-9_-]+)\.(mp3|wav)", key)
        check(match and 0 < len(data) <= 64 << 20, "unexpected bank member " + key)
        stream = "stream/" + key
        check(stream not in resources, "duplicate resource: " + key)
        sizes[match[2]] += 1
        chunks = []
        width = 4 << 20
        for pos in range(0, len(data), width):
            part = data[pos:pos + width]
            digest = sha256(part).hexdigest()
            dest = store / digest
            if not dest.exists():
                with dest.open("xb") as f:
                    f.write(part)
            check(not dest.is_symlink() and dest.read_bytes() == part, "corrupt bank block")
            chunks.append(digest)
        path = f"content/b/{len(resources)}.json"
        write(project / path, dict(schema=1, size=len(data), chunkSize=width, chunks=chunks))
        resources[stream] = path
    check(sizes == expected, "incomplete bank: " + str(sizes))
    return resources


def source(archive, row):
    check(not row.get("unverified") and all(row.get(k) for k in ("sourceKey","feedSha256","size","sha256")),
          "verify original signed update metadata before converting")
    for path, data in members(archive, SOUND, row, {}):
        if path.startswith("gamedata/"):
            yield path[9:], data
        else:
            check(path.endswith((".txt", ".md")), "unexpected non-bank member " + path)


def edition(archive, temp, upstream):
    row = upstream[SOUND]
    project = temp / "projects" / SOUND
    resources = bank(source(archive, row), project, temp / "store", expected={"mp3": 6569, "wav": 532})
    spec = dict(format=1, role="extension", hostApi="^1.0.0", resources=resources, id=SOUND,
                requires={"capabilities": ["vk.resource.overlay@1"]})
    for k in ("name", "version", "author", "description"):
        spec[k] = row[k]
    write(project / "mod.json", spec)
    return SOUND, project, row
