"""Synthetic negative/contract tests. No game, GPU, adb, or local assets required."""
import json
from pathlib import Path
import struct
import tempfile
import unittest

from PIL import Image

from frame_audit import audit, bounds, check_index, encoded, evidence, material, sha, write
from audit_capture import bitmap

ASSET = '0000000000000001'
ZERO = '0' * 16
PC = dict(frames=[dict(serial=3, frame=42)], mode=None, pid=None)
STAMP = 'serial=3 frame=42 kind=sun'
HARDWARE = 'directional requested=query shader=rayQueryEXT draws=2 triangles=6 gpuQueries=17 gpuHits=12'
QUERY = (f'directional audit-frame {STAMP} shader=rayQueryEXT objects=primitive reason=ok ranges=2 '
         'actorPrefix=2 objectTriangles=4 masked=1 dropped=3 hits=12,0,0,0 static=3,0,0,0 unmapped=2,0,0,0')
ACTOR = (f'directional audit-range {STAMP} range=0 class=actor first=0 triangles=2 asset_fnv64={ZERO} '
         'atomic=0 hits=0,0,0,0 bounds=0,0,0:1,1,1')
OBJECT = (f'directional audit-range {STAMP} range=1 class=object first=2 triangles=4 asset_fnv64={ASSET} '
          'atomic=5 hits=7,0,0,0 bounds=2,2,2:3,3,3')
Q = '\n'.join((HARDWARE, QUERY, OBJECT, ACTOR))
SOFTWARE = ('directional requested=raster shader=raster draws=2 triangles=6 gpuQueries=0 gpuHits=0 '
            'rasterHulls=2 exactTriangles=8 exactOcclusions=4')
RASTER = f'directional audit-frame {STAMP} shader=raster objects=hull'
HULL = (f'directional audit-hull {STAMP} hull=0 asset_fnv64={ASSET} atomic=5 triangles=4 '
        'exactHits=4 bounds=0,0,0:1,1,1')
TWIN = HULL.replace('hull=0', 'hull=1').replace('exactHits=4', 'exactHits=0').replace('0,0,0:1,1,1', '2,2,2:3,3,3')
R = '\n'.join((SOFTWARE, RASTER, TWIN, HULL))


def joined(text=Q, **kwargs):
    return audit(PC, text, ASSET, kwargs.pop('expect', 'hardware'), **kwargs)['attributed']


class Reports(unittest.TestCase):
    def test_nonsequential_retirement(self):
        self.assertTrue(joined(Q.replace('frame=42', 'frame=99')+'\n'+Q))
        self.assertTrue(joined(Q, key=(3, 42)))
        for part in ('serial=3', 'frame=42'):
            with self.subTest(part=part), self.assertRaises(ValueError):
                joined(Q.replace(part, part+'1'))
        with self.assertRaises(ValueError):
            joined(Q, key=(4, 42))
        for bad in (Q+'\n'+Q, Q+'\n'+OBJECT, Q.replace(ACTOR, ''), Q.replace(QUERY, ''),
                    Q.replace('class=actor', 'class=actor class=actor'), Q.replace('serial=3', 'serial=4294967296')):
            with self.assertRaises(ValueError):
                joined(bad)

    def test_disjoint_ranges(self):
        for a, b in [('first=2', 'first=1'), ('first=2', 'first=3'), ('range=1', 'range=0'),
                     ('ranges=2', 'ranges=3'), ('actorPrefix=2', 'actorPrefix=1'),
                     ('objectTriangles=4', 'objectTriangles=5'), ('triangles=4', 'triangles=0'),
                     ('class=object', 'class=actor'), ('hits=7', 'hits=4294967296'),
                     ('hits=7', 'hits=6'), ('gpuHits=12', 'gpuHits=11'), (ASSET, ZERO),
                     ('2,2,2:', '5,2,2:'), ('2,2,2:', 'NaN,2,2:'), ('2,2,2:', '1,2:'),
                     ('reason=ok', 'reason=range-limit'), ('objects=primitive', 'objects=unavailable')]:
            with self.subTest(a=a), self.assertRaises(ValueError):
                joined(Q.replace(a, b))
        with self.assertRaises(ValueError):
            joined(Q.replace('first=2 triangles=4', 'first=2 triangles=65535')
                   .replace('objectTriangles=4', 'objectTriangles=65535'))

    def test_capacity_is_announced(self):
        def report(n):
            header = QUERY.replace('ranges=2', f'ranges={n}').replace('objectTriangles=4', f'objectTriangles={n+2}')
            rows = [HARDWARE, header, OBJECT, ACTOR]
            for i in range(2, n):
                rows.append(OBJECT.replace('range=1', f'range={i}').replace('first=2', f'first={i+4}')
                            .replace('triangles=4', 'triangles=1').replace('hits=7', 'hits=0').replace(ASSET, ZERO))
            return '\n'.join(rows)
        with self.assertRaises(ValueError):
            joined(report(9))
        for n in (9, 512):
            self.assertTrue(joined(report(n).replace('reason=ok', 'reason=ok rangeLimit=512')))
        with self.assertRaises(ValueError):
            joined(report(513).replace('reason=ok', 'reason=ok rangeLimit=512'))

    def test_lanes(self):
        bounce = (Q.replace('kind=sun', 'kind=bounce').replace('hits=12,0', 'hits=5,7')
                  .replace('hits=7,0', 'hits=0,7').replace('directional requested', 'directional bounce requested')
                  .replace('gpuQueries=17 gpuHits=12', 'reflectionQueries=10 reflectionHits=5 indirectQueries=10 '
                           'indirectHits=7 visibilityQueries=1 obstructions=0 bouncePointQueries=2 bouncePointOccluded=0'))
        self.assertTrue(joined(bounce, kind='bounce', lane=1))
        self.assertFalse(joined(bounce, kind='bounce', lane=0))
        with self.assertRaises(ValueError):
            joined(lane=1)
        with self.assertRaises(ValueError):
            joined(bounce, kind='bounce', lane=4)
        self.assertTrue(joined(Q.replace('kind=sun', 'kind=points').replace('directional requested',
                               'directional points requested').replace('gpu', 'point'), kind='points'))

    def test_hw_and_fallback(self):
        box = bounds('0,0,0:1,1,1')
        fallback = R.replace('requested=raster', 'requested=query')
        self.assertFalse(joined(fallback, box=box))
        self.assertFalse(joined(fallback, box=box, expect='raster'))
        self.assertTrue(joined(fallback, box=box, expect='fallback'))
        self.assertFalse(joined(Q, expect='fallback'))
        unavailable = HARDWARE+'\n'+QUERY.replace('primitive reason=ok', 'unavailable reason=range-limit')
        self.assertFalse(joined(unavailable))
        with self.assertRaises(ValueError):
            joined(R.replace('gpuQueries=0', 'gpuQueries=1'), expect='raster')
        with self.assertRaises(ValueError):
            joined(Q.replace('requested=query', 'requested=raster'))

    def test_instances_including_zero_hit_twins(self):
        self.assertTrue(joined(atomic=5, triangles=4))
        self.assertFalse(joined(atomic=7))
        self.assertFalse(joined(Q.replace(ZERO, ASSET)))
        self.assertTrue(joined(Q.replace(ZERO, ASSET), box=bounds('2,2,2:3,3,3')))
        self.assertFalse(joined(R, expect='raster', atomic=5, triangles=4))
        self.assertTrue(joined(R, expect='raster', box=bounds('0,0,0:1,1,1')))
        self.assertFalse(joined(R, expect='raster', box=bounds('2,2,2:3,3,3')))
        with self.assertRaises(ValueError):
            joined(R, expect='raster', tolerance=float('inf'))
        for bad in (R.replace('hull=1', 'hull=8'), R.replace('hull=1', 'hull=0'), R.replace(TWIN, ''),
                    R.replace('exactOcclusions=4', 'exactOcclusions=5'),
                    R.replace('triangles=4', 'triangles=65').replace('exactTriangles=8', 'exactTriangles=130')):
            with self.assertRaises(ValueError):
                joined(bad, expect='raster')


class Captures(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve() / 'capture'
        self.root.mkdir()
        self.lock = self.root.parent/'profile.lock'
        self.package = dict(base='base', packages={'base': {'digest': 'f'*64}})
        self.hash = write(self.lock, self.package)
        self.im = Image.new('RGB', (3, 2), (5, 6, 9))
        self.meta = dict(scene={'ready': True}, sceneFrame=10, frame=42, sceneSerial=3,
                         visual=dict(schema=1, truncated=False, image=[3, 2], camera={'source': 'scene'}))

    def pc(self):
        self.img = self.root/'frame-42.bmp'
        self.im.save(self.img)
        write(self.root/'preview.json', dict(lock=self.hash))
        (self.root/'hits.jsonl').write_text(json.dumps(dict(event='open', lock=self.hash, generation=1))+'\n',
                                           encoding='utf8')
        (self.root/'stderr.txt').write_text(Q, encoding='utf8')
        return [dict(reply=dict(**self.meta, capture=self.img.name, generation=1, paused=True, lockSha256=self.hash))]

    def android(self):
        sub = self.root/'sample/observation'
        sub.mkdir(parents=True)
        self.bmp = sub.parent/'source.bmp'
        self.png = sub/'frame.png'
        self.im.save(self.bmp)
        self.im.save(self.png)
        row = dict(**self.meta, image='sample/observation/frame.png')
        write(sub/'receipt.json', row)
        write(self.root/'receipt.json', dict(count=1, status='same-frame-captured', lock=self.hash,
                                            pid='177', slot='a'*64, mode='query'))
        write(self.root/'last-session.json', dict(status='mounted', lockSha256=self.hash,
                                                 packages=self.package['packages']))
        (self.root/'process.log').write_text('\n'.join('123.0 177 193 I PAL4: '+line for line in Q.splitlines()),
                                            encoding='utf8')
        return [dict(**row, source='sample/source.bmp', lock=self.hash, pid=177,
                     sourceSha256=sha(self.bmp.read_bytes()), imageSha256=sha(self.png.read_bytes()))]

    def capture(self, samples, platform='pc'):
        (self.root/'samples.json').write_bytes(encoded(samples))
        return evidence(self.root, platform, self.lock)

    def test_hashes_and_lock(self):
        rows = self.pc()
        idx, log = self.capture(rows)
        report = self.root.parent/'index.json'
        pin = write(report, idx)
        check_index(report, pin, idx)
        self.assertTrue(audit(idx, log, ASSET, 'hardware')['attributed'])
        for change in [dict(generation=2), dict(lockSha256='e'*64), dict(frame=True), dict(capture='../frame-42.bmp')]:
            with self.assertRaises(ValueError):
                self.capture([dict(reply={**rows[0]['reply'], **change})])
        with self.assertRaises(ValueError):
            self.capture(rows*2)
        self.im.putpixel((0, 0), (55, 0, 0))
        self.im.save(self.img)
        with self.assertRaises(ValueError):
            check_index(report, pin, self.capture(rows)[0])
        self.lock.write_bytes(self.lock.read_bytes()+b' ')
        with self.assertRaises(ValueError):
            self.capture(rows)

    def test_bitmap(self):
        self.pc()
        data = self.img.read_bytes()
        bitmap(data, [3, 2])
        for offset, n in [(2, 1024), (10, 65), (14, 41), (18, 65535), (22, 0), (26, 2), (30, 3), (34, 1)]:
            damaged = bytearray(data)
            struct.pack_into('<I', damaged, offset, n)
            with self.assertRaises(ValueError):
                bitmap(damaged, [3, 2])
        with self.assertRaises(ValueError):
            bitmap(data[:54], [3, 2])

    def test_mobile(self):
        rows = self.android()
        idx, log = self.capture(rows, 'android')
        self.assertTrue(audit(idx, log, ASSET, 'hardware')['attributed'])
        with self.assertRaises(ValueError):
            audit(idx, log.replace(' 177 ', ' 179 '), ASSET, 'hardware')
        for change in [dict(pid=88), dict(lock='f'*64), dict(sourceSha256='1'*64), dict(imageSha256='1'*64),
                       dict(sceneSerial=2), dict(source='../source.bmp'), dict(image=str(self.lock))]:
            with self.assertRaises(ValueError):
                self.capture([{**rows[0], **change}], 'android')
        self.im.putpixel((0, 0), (12, 13, 14))
        self.im.save(self.png)
        rows[0]['imageSha256'] = sha(self.png.read_bytes())
        with self.assertRaises(ValueError):
            self.capture(rows, 'android')

    def test_symlink(self):
        rows = self.pc()
        external = self.root.parent/'valid.bmp'
        self.img.rename(external)
        try:
            self.img.symlink_to(external)
        except OSError:
            self.skipTest('symlink creation is not available')
        with self.assertRaises(ValueError):
            self.capture(rows)

    def test_fnv(self):
        sample = self.root.parent/'fixture'
        sample.write_bytes(b'a')
        self.assertEqual(material(sample)['asset'], 'af63dc4c8601ec8c')


if __name__ == '__main__':
    unittest.main()
