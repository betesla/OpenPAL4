"""Read paired_frames/visual.wait artifacts, never start a player or touch a device."""
import hashlib
import io
import json
import re
import struct
from pathlib import Path

from PIL import Image

MAX_U32 = 0xFFFFFFFF
HEX = re.compile('[0-9a-f]{64}')
MIB = 1 << 20


def need(value, reason):
    if not value:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def unique(pairs):
    obj = dict(pairs)
    need(len(obj) == len(pairs), 'duplicate JSON field')
    return obj


def decode(data):
    def reject(x):
        raise ValueError('invalid JSON number: ' + x)
    return json.loads(data, object_pairs_hook=unique, parse_constant=reject)


def local(root, name):
    # Reject traversal even if normalizing it would land back in the evidence directory.
    path = root / name
    need(path.is_relative_to(root) and '..' not in path.parts, 'not a capture path')
    rel = path.relative_to(root)
    need(rel.parts and all(':' not in part and '\\' not in part for part in rel.parts),
         'unsafe capture path')
    for parent in [path, *path.parents]:
        if parent == root:
            break
        need(not parent.is_symlink() and not (getattr(parent.lstat(), 'st_file_attributes', 0) & 0x400),
             'linked evidence')
    need(path.resolve(strict=True) == path and path.is_file(), 'image outside capture')
    return path


def bitmap(data, size):
    """Check SDL's uncompressed RGB and V4 BGRA BMP layouts including row stride."""
    need(len(data) >= 54 and data[:2] == b'BM', 'not a BMP')
    length, reserved, offset, dib, w, h, planes, bits, compression, n = struct.unpack_from(
        '<IIIIiiHHII', data, 2)
    need(length == len(data) and reserved == 0 and offset == 14 + dib and planes == 1,
         'bad BMP header or pixel offset')
    need((dib, bits, compression) in ((40, 24, 0), (40, 32, 0), (108, 32, 3)), 'wrong BMP layout')
    need(w > 0 and h != 0 and [w, abs(h)] == size and w * abs(h) <= 24_000_000,
         'BMP dimensions disagree with presentation')
    pixels = ((w * bits + 31) // 32) * 4 * abs(h)
    need(n in (0, pixels) and offset + pixels == length, 'truncated or padded BMP')
    if dib == 108:
        need(struct.unpack_from('<4I', data, 54) == (0xFF0000, 0xFF00, 0xFF, 0xFF000000),
             'wrong BMP channel masks')
    with Image.open(io.BytesIO(data)) as image:
        need(image.format == 'BMP' and list(image.size) == size, 'wrong BMP')
        return image.convert('RGB')


def number(x, positive=False):
    need(type(x) is int and int(positive) <= x <= MAX_U32, 'not a frame counter')
    return x


def evidence(captures, platform, lockfile):
    """Return a reproducible byte manifest plus the exact log bytes parsed by the caller."""
    root = Path(captures).resolve(strict=True)
    need(root.is_dir() and platform in ('pc', 'android'), 'bad capture root/platform')
    files = {}

    def blob(name, limit=16 * MIB):
        path = local(root, name)
        need(0 < path.stat().st_size <= limit, 'file size out of range: ' + path.name)
        data = path.read_bytes()
        tag = path.relative_to(root).as_posix()
        checksum = sha(data)
        need(files.setdefault(tag, checksum) == checksum, 'capture changed during check')
        return data

    need(0 < lockfile.stat().st_size <= 16 * MIB, 'bad profile.lock size')
    raw = lockfile.read_bytes()
    lock, package = sha(raw), decode(raw)
    need(package['base'] in package['packages'], 'missing base in profile.lock')
    samples = decode(blob('samples.json'))
    need(isinstance(samples, list) and 0 < len(samples) <= 4096, 'invalid sample count')
    mobile = platform == 'android'
    mode = pid = None
    if mobile:
        meta = decode(blob('receipt.json'))
        session = decode(blob('last-session.json'))
        need(meta['status'] == 'same-frame-captured' and number(meta['count']) == len(samples)
             and meta['lock'] == session['lockSha256'] == lock and session['status'] == 'mounted'
             and session['packages'] == package['packages'], 'stale Android session')
        mode, pid = meta['mode'], str(meta['pid'])
        need(mode in ('raster', 'query') and re.fullmatch('[1-9][0-9]*', pid)
             and HEX.fullmatch(meta['slot']), 'invalid Android mode, PID or slot')
    else:
        need(decode(blob('preview.json'))['lock'] == lock, 'wrong preview lock')
        events = [decode(x) for x in blob('hits.jsonl').splitlines() if x.strip()]
        opens = [event for event in events if event.get('event') == 'open']
        start = samples[0]['reply']
        need(len(opens) == 1 and opens[0]['lock'] == start['lockSha256'] == lock
             and start.get('lock', package) == package, 'not the mounted PC lock')
        generation = number(opens[0]['generation'], True)
    frames, seen, last = [], set(), -1
    for sample in samples:
        row = sample if mobile else sample['reply']
        frame = number(row['frame'])
        need(frame > last, 'nonmonotonic visual frames')
        last = frame
        if not mobile:
            need(number(row['generation'], True) == generation and row.get('lockSha256', lock) == lock
                 and row.get('lock', package) == package, 'PC generation changed')
            if not row.get('capture'):
                continue
            need(row['paused'] is True and row['capture'] == f'frame-{frame}.bmp', 'wrong PC presentation')
            source = row['capture']
        else:
            need(row['lock'] == lock and str(row['pid']) == pid, 'different Android process/lock')
            source = row['source']
        serial = number(row['sceneSerial'], True)
        number(frame, True)
        view = row['visual']
        size = view['image']
        need(row['scene']['ready'] is True and view['schema'] == 1 and view['truncated'] is False
             and view['camera'] and type(size) is list and len(size) == 2
             and all(type(x) is int and 0 < x <= 16384 for x in size), 'invalid visual.wait sample')
        path = local(root, source)
        need(path not in seen, 'reused source bitmap')
        seen.add(path)
        data = blob(path, 100 * MIB)
        raw_sha = sha(data)
        for obj in [sample, row]:
            for key in ('sourceSha256', 'captureSha256'):
                if key in obj:
                    need(obj[key] == raw_sha, 'source hash mismatch')
        rgb = bitmap(data, size)
        if mobile:
            png = local(root, row['image'])
            need(png.name == 'frame.png' and png.parent.name == 'observation'
                 and path == png.parent.parent / 'source.bmp', 'mixed observations')
            obs = decode(blob(png.parent / 'receipt.json'))
            need(all(row[k] == obs[k] for k in ('image', 'frame', 'sceneSerial', 'sceneFrame', 'scene', 'visual')),
                 'stale observation')
            encoded = blob(png, 100 * MIB)
            need(sha(encoded) == row['imageSha256'] and row['sourceSha256'] == raw_sha, 'Android image digest')
            with Image.open(io.BytesIO(encoded)) as img:
                need(img.format == 'PNG' and img.size == rgb.size and not img.is_animated
                     and img.convert('RGB').tobytes() == rgb.tobytes(), 'PNG is not the original BMP')
        frames.append(dict(serial=serial, frame=frame, image=path.relative_to(root).as_posix(),
                           sha256=raw_sha, size=size))
    need(frames, 'no raw presentations')
    log = blob('process.log' if mobile else 'stderr.txt', 128 * MIB)
    return dict(schema=1, platform=platform, lock=lock, mode=mode, pid=pid,
                frames=frames, files=files), log.decode('utf8', errors='replace')
