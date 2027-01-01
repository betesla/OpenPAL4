"""Attribute visual.wait presentations to directional GPU reports. No player or device access."""
import argparse
import json
import math
from pathlib import Path
import re
import struct
import sys

from audit_capture import evidence, HEX, MAX_U32, MIB, need, sha

KINDS = ('sun', 'points', 'bounce')
COUNTERS = dict(sun=[('gpuQueries', 'gpuHits')], points=[('pointQueries', 'pointHits')],
                bounce=[('reflectionQueries', 'reflectionHits'), ('indirectQueries', 'indirectHits'),
                        ('visibilityQueries', 'obstructions'), ('bouncePointQueries', 'bouncePointOccluded')])
REPORT = re.compile(r'\bdirectional (?:(points|bounce) )?(requested=\S+.*|audit-(?:frame|hull|range)\b.*)$')


def count(s):
    need(re.fullmatch('[0-9]{1,10}', s) and int(s) <= MAX_U32, 'invalid uint32 counter')
    return int(s)


def bounds(text):
    box = [[float(x) for x in side.split(',')] for side in text.split(':')]
    need(len(box) == 2 and all(len(a) == 3 and all(abs(v) <= 3.403e38 for v in a) for a in box)
         and all(x <= y for x, y in zip(*box)), 'invalid bounds')
    return box


def lanes(text, kind):
    values = list(map(count, text.split(',')))
    need(len(values) == 4 and (kind == 'bounce' or not any(values[1:])), 'invalid query lanes')
    return values


def material(path):
    need(0 < path.stat().st_size <= 128 * MIB, 'DFF size')
    data = path.read_bytes()
    h = 14695981039346656037
    for byte in data:
        h = (h ^ byte) * 1099511628211 & 0xffffffffffffffff
    need(h, 'unavailable asset fingerprint')
    return dict(asset=f'{h:016x}', sha256=sha(data))


def fields(line):
    result = {}
    for token in line.split():
        k, eq, v = token.partition('=')
        need(k and eq and v and k not in result, 'bad or repeated GPU field')
        result[k] = v
    return result


def parse(log, pid=None):
    # A submitting slot emits its ordinary counters immediately before its
    # keyed summary. Only the keyed detail rows can be reordered by key/index.
    frames, rows, counters = {}, {}, None
    for line in log.splitlines():
        m = REPORT.search(line)
        if not m:
            continue
        if pid:
            record = re.match(r'^\s*\d+\.\d+\s+(\d+)\s+\d+\s+', line)
            need(record and record[1] == pid, 'wrong process in Android epoch log')
        if m[2].startswith('requested='):
            counters = (m[1] or 'sun', fields(m[2]))
            continue
        label, _, tokens = m[2].partition(' ')
        v = fields(tokens)
        key = count(v['serial']), count(v['frame']), v['kind']
        need(key[0] and key[1] and key[2] in KINDS and not m[1], 'bad audit key')
        if label == 'audit-frame':
            need(key not in frames and counters and counters[0] == key[2], 'duplicate or unpaired submission')
            frames[key] = v, counters[1]
        else:
            rows.setdefault(key, []).append((label, v))
        counters = None
    need(rows.keys() <= frames.keys(), 'orphan GPU detail')
    return frames, rows


def item(row, index, hits):
    asset = row['asset_fnv64']
    need(re.fullmatch('[a-f0-9]{16}', asset) and (int(asset, 16) or not any(hits)),
         'hit without an asset fingerprint')
    return dict(index=index, asset=asset, atomic=count(row['atomic']), triangles=count(row['triangles']),
                bounds=bounds(row['bounds']), hits=hits)


def raster(counter, rows):
    n = count(counter['rasterHulls'])
    need(len(rows) == n <= 8 and all(k == 'audit-hull' for k, _ in rows), 'invalid hull set')
    items = []
    for i, (_, r) in enumerate(sorted(rows, key=lambda v: count(v[1]['hull']))):
        record = item(r, i, [count(r['exactHits'])])
        need(count(r['hull']) == i and (record['triangles'] or not record['hits'][0]),
             'duplicate, missing or empty hull with hits')
        items.append(record)
    need(sum(r['triangles'] for r in items) == count(counter['exactTriangles']) <= 128
         and sum(r['hits'][0] for r in items) == count(counter['exactOcclusions']),
         'raster exact counters mismatch')
    return items, dict(hulls=n, exactTriangles=count(counter['exactTriangles']),
                       exactOcclusions=count(counter['exactOcclusions']))


def query(summary, rows, kind, gpu_hits):
    limit = count(summary.get('rangeLimit', '8'))
    need(limit in (8, 512) and len(rows) == count(summary['ranges']) <= limit and
         all(k == 'audit-range' for k, _ in rows), 'incomplete or excessive query map')
    prefix = count(summary['actorPrefix'])
    tail = count(summary['objectTriangles'])
    need(prefix + tail <= 65536, 'excessive BLAS')
    total, static, unmapped = [lanes(summary[k], kind) for k in ('hits', 'static', 'unmapped')]
    need(gpu_hits == total[:len(gpu_hits)], 'hardware totals mismatch')
    actual = [s + u for s, u in zip(static, unmapped)]
    cursor, items = 0, []
    for i, (_, r) in enumerate(sorted(rows, key=lambda v: count(v[1]['range']))):
        hits = lanes(r['hits'], kind)
        record = item(r, i, hits)
        start = count(r['first'])
        need(count(r['range']) == i and start == cursor and record['triangles'] > 0,
             'range gaps, overlap or duplicate')
        cursor += record['triangles']
        need((r['class'] == 'actor' and cursor <= prefix)
             or (r['class'] == 'object' and start >= prefix), 'invalid actor prefix')
        items.append(dict(**record, first=start, group=r['class']))
        actual = [x + y for x, y in zip(actual, hits)]
    need(cursor == prefix + tail and actual == total, 'BLAS coverage or lane totals mismatch')
    return items, dict(total=total, static=static, unmapped=unmapped, rangeLimit=limit,
                       actorPrefix=prefix, objectTriangles=tail, masked=count(summary['masked']),
                       dropped=count(summary['dropped']))


def submission(pair, rows, kind, mode):
    f, c = pair
    shader, request = f['shader'], c['requested']
    path = {('query', 'rayQueryEXT'): 'hardware', ('raster', 'raster'): 'raster',
            ('query', 'raster'): 'fallback'}.get((request, shader))
    need(path and c['shader'] == shader and (not mode or request == mode), 'wrong submission path')
    need(count(c['draws']) and count(c['triangles']), 'empty draw')
    hits = []
    for issued, hit in COUNTERS[kind]:
        q, n = count(c[issued]), count(c[hit])
        need(q >= n and (path == 'hardware' or q == 0), 'invalid shader counters')
        hits.append(n)
    info = dict(path=path, requested=request, shader=shader, objects=f['objects'], gpuHits=hits)
    if f['objects'] == 'unavailable':
        need(not rows, 'unavailable mapping has details')
        if path == 'hardware':
            info.update(rangeLimit=count(f.get('rangeLimit', '8')), ranges=count(f['ranges']),
                        actorPrefix=count(f['actorPrefix']), objectTriangles=count(f['objectTriangles']))
        return [], dict(**info, unavailable=f.get('reason', 'no-hulls'))
    if path == 'hardware':
        need(f['objects'] == 'primitive' and f['reason'] == 'ok', 'not a primitive report')
        items, totals = query(f, rows, kind, hits)
    else:
        need(f['objects'] == 'hull' and 'reason' not in f, 'not a raster report')
        items, totals = raster(c, rows)
    return items, dict(**info, totals=totals)


def audit(index, log, asset, expect, kind='sun', lane=0, atomic=None, triangles=None, box=None,
          tolerance=.001, key=None):
    need(expect in ('hardware', 'raster', 'fallback') and kind in KINDS
         and 0 <= lane < (4 if kind == 'bounce' and expect == 'hardware' else 1), 'invalid path/lane')
    need(math.isfinite(tolerance) and tolerance >= 0 and (atomic is None or 0 <= atomic <= MAX_U32)
         and (triangles is None or 0 < triangles <= 65536), 'bad selector')
    need(re.fullmatch('[0-9a-f]{16}', asset) and int(asset, 16), 'invalid FNV64')
    frames, rows = parse(log, index.get('pid'))
    reports = []
    for capture in index['frames']:
        pair = capture['serial'], capture['frame']
        if key and key != pair:
            continue
        stamp = (*pair, kind)
        need(stamp in frames, f'missing same-frame audit: {stamp}')
        objects, info = submission(frames[stamp], rows.get(stamp, []), kind, index.get('mode'))
        candidates = [o for o in objects if o['asset'] == asset and o['triangles'] > 0]
        selected = [o for o in candidates if (atomic is None or atomic == o['atomic'])
                    and (triangles is None or triangles == o['triangles'])
                    and (box is None or all(abs(x-y) <= tolerance for a, b in zip(box, o['bounds'])
                                            for x, y in zip(a, b)))]
        chosen = selected[0] if len(selected) == 1 else None
        if info['path'] != expect:
            status = 'wrong-path'
        elif 'unavailable' in info:
            status = 'unavailable'
        elif len(selected) > 1:
            status = 'ambiguous'
        elif not chosen:
            status = 'absent'
        else:
            status = 'hit' if chosen['hits'][lane] else 'zero'
        reports.append(dict(**capture, **info, candidates=candidates,
                            selected=chosen['index'] if chosen else None, status=status))
    need(reports, 'requested capture not found')
    ok = any(f['status'] == 'hit' for f in reports) and not any(
        f['status'] in ('wrong-path', 'ambiguous', 'unavailable') for f in reports)
    return dict(attributed=ok, expect=expect, kind=kind, lane=lane, frames=reports)


def encoded(value):
    return json.dumps(value, indent=2, sort_keys=True, allow_nan=False).encode() + b'\n'


def check_index(path, expected, index):
    need(path.stat().st_size <= 32*MIB and sha(path.read_bytes()) == expected
         and sha(encoded(index)) == expected, 'capture index, source or log changed')


def write(path, value):
    data = encoded(value)
    with path.open('xb') as f:
        f.write(data)
    return sha(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['seal', 'verify'])
    parser.add_argument('--platform', required=True, choices=['pc', 'android'])
    for name in ('captures', 'lock', 'index'):
        parser.add_argument('--'+name, required=True, type=Path)
    parser.add_argument('--index-sha')
    parser.add_argument('--out', type=Path)
    parser.add_argument('--dff', type=Path)
    parser.add_argument('--expect', choices=['hardware', 'raster', 'fallback'])
    parser.add_argument('--kind', choices=KINDS, default='sun')
    for name in ('atomic', 'triangles', 'serial', 'frame'):
        parser.add_argument('--'+name, type=int)
    parser.add_argument('--lane', type=int, default=0)
    parser.add_argument('--bounds', type=bounds)
    parser.add_argument('--tolerance', type=float, default=.001)
    a = parser.parse_args()
    index, log = evidence(a.captures, a.platform, a.lock)
    if a.command == 'seal':
        print(write(a.index, index))
        return
    need(a.out and a.dff and a.expect and a.index_sha and HEX.fullmatch(a.index_sha),
         'verify requires --out, --dff, --expect and --index-sha')
    check_index(a.index, a.index_sha, index)
    need((a.serial is None) == (a.frame is None), 'serial and frame must be selected together')
    key = None if a.serial is None else (a.serial, a.frame)
    model = material(a.dff)
    result = audit(index, log, model['asset'], a.expect, a.kind, a.lane, a.atomic, a.triangles,
                   a.bounds, a.tolerance, key)
    result.update(model=model, indexSha256=a.index_sha, lock=index['lock'], platform=a.platform,
                  selector=dict(atomic=a.atomic, triangles=a.triangles, bounds=a.bounds, tolerance=a.tolerance))
    write(a.out, result)
    print('frames:', len(result['frames']), 'unique positive frames:',
          sum(row['status'] == 'hit' for row in result['frames']))
    need(result['attributed'], 'not a unique verified object hit; inspect report')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, TypeError, AttributeError, IndexError, OSError, OverflowError, struct.error) as e:
        sys.exit('FAIL: '+str(e))
