"""Split one resource into a signed-package descriptor and external SHA-256 blocks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile


def checked(path: Path, *, directory=False, optional=False):
    """Reject links, including Windows junctions. Inspect existing ancestors too."""
    for current in (*reversed(path.parents), path):
        try:
            info = current.lstat()
        except FileNotFoundError:
            if optional:
                return None
            raise
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f"Links are not allowed: {current}")
        if current != path or directory:
            if not stat.S_ISDIR(info.st_mode):
                raise ValueError(f"Not a directory: {current}")
        elif not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            raise ValueError(f"Expected a regular, unlinked file: {current}")
    return info


def publish(path: Path, data: bytes):
    stream = tempfile.NamedTemporaryFile(dir=path.parent, prefix=".stream-", delete=False)
    temp = Path(stream.name)
    try:
        with stream:
            stream.write(data)
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


def split(source: Path, descriptor: Path, store: Path, chunk_size: int = 4 << 20):
    if not 65536 <= chunk_size <= 8 << 20 or chunk_size & (chunk_size - 1):
        raise ValueError("chunk-size must be a power of two between 65536 and 8388608")
    if any(".." in path.parts for path in (source, descriptor, store)):
        raise ValueError("Use explicit paths without '..'")
    source, descriptor, store = (path.absolute() for path in (source, descriptor, store))
    info = checked(source)
    if info.st_size > chunk_size * 65536:
        raise ValueError("More than 65536 chunks; increase --chunk-size or split the asset")
    if source == descriptor or descriptor.is_relative_to(store) or source.is_relative_to(store):
        raise ValueError("Keep the input, descriptor and external block store separate")
    checked(descriptor, optional=True)
    checked(store, directory=True, optional=True)
    for folder in (store, descriptor.parent):
        folder.mkdir(parents=True, exist_ok=True)
        checked(folder, directory=True)

    hashes, seen = [], set()
    written = physical = 0
    with source.open("rb") as stream:
        remaining = info.st_size
        while remaining:
            length = min(remaining, chunk_size)
            data = stream.read(length)
            if len(data) != length:
                raise ValueError("Input truncated while splitting")
            remaining -= length
            digest = hashlib.sha256(data).hexdigest()
            hashes.append(digest)
            if digest in seen:
                continue
            seen.add(digest)
            physical += length
            target = store / digest
            existing = checked(target, optional=True)
            if existing is None:
                publish(target, data)
                written += length
            elif existing.st_size != length or target.read_bytes() != data:
                raise ValueError(f"Corrupt existing block: {target}")
        if stream.read(1) or os.fstat(stream.fileno()).st_mtime_ns != info.st_mtime_ns:
            raise ValueError("Input changed while splitting")
    spec = dict(schema=1, size=info.st_size, chunkSize=chunk_size, chunks=hashes)
    publish(descriptor, json.dumps(spec, separators=(",", ":")).encode("ascii"))
    return dict(size=info.st_size, chunks=len(hashes), unique=len(seen),
                physicalBytes=physical, writtenBytes=written)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("descriptor", type=Path)
    parser.add_argument("store", type=Path)
    parser.add_argument("--chunk-size", type=int, default=4 << 20)
    args = parser.parse_args()
    try:
        print(json.dumps(split(args.input, args.descriptor, args.store, args.chunk_size)))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
