"""Local art-kit tests with synthetic, redistributable pixels."""
from io import BytesIO
import json
from pathlib import Path
import sys
import tempfile
import unittest
from xml.etree import ElementTree
from zipfile import ZipFile

from PIL import Image

TOOLS = Path(__file__).resolve().parents[3]/'tools'
sys.path.insert(0, str(TOOLS/'ui/rmlui'))
sys.path.insert(0, str(TOOLS/'portable'))
from atlas_pages import AtlasWriter, skyline
from hd_live_art import bind_live_art
from pack_hd_ui import compile_sprites, kit_data
from pal4_data_package import validate_ui_atlas


def png(color):
    stream = BytesIO()
    Image.new('RGBA', (4, 2), color).save(stream, 'PNG')
    return stream.getvalue()


class AtlasTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_only_images_under_live_labels_are_rebound(self):
        writer = AtlasWriter(self.root)
        layout = dict(xml='Demo.xml', rml='Demo.rml')
        states = dict(normal='set:s image:blank')
        controls = [dict(layout='Demo.xml', name=name, states=states) for name in ('live', 'other')]
        (self.root/'source-map.json').write_text(json.dumps(controls))
        (self.root/'sprite-map.json').write_text(json.dumps({states['normal']:dict(file='../sprites/a.tga')}))
        path = self.root/'Demo.rml'
        path.write_text('<rml><button class="modern-button" data-name="live">'
                        '<img class="sprite normal" src="../buttons/normal.tga"/>'
                        '<span class="content settings-label">Settings</span>'
                        '<span class="content picture-label">Gallery</span></button>'
                        '<button class="modern-button" data-name="other">'
                        '<img class="sprite normal" src="../buttons/normal.tga"/></button></rml>')
        bindings, _ = bind_live_art(self.root, dict(layouts=[layout]), writer, {'s|blank':{}})
        self.assertEqual(bindings, {'s|blank':['Demo.xml:live:normal']})
        doc = ElementTree.parse(path)
        self.assertEqual([e.get('src') for e in doc.iter('img')], ['../sprites/a.tga', '../buttons/normal.tga'])
        self.assertEqual([e.text for e in doc.iter('span')], ['Settings', 'Gallery'])

    def test_boundaries_and_duplicate_pixels(self):
        page = AtlasWriter(self.root)
        image = Image.new('RGBA', (3, 2), (50, 60, 70, 128))
        image.putpixel((2, 1), (0, 70, 20, 0))
        page.group('test', [(image, [('buttons/a.tga', (2, 1))]), (image, [('buttons/b.tga', (3, 2))])])
        self.assertEqual(len(page.finish()), 1)
        path, x, y, w, h, lw, lh = page.index['buttons/a.tga']
        self.assertEqual((w, h, lw, lh), (3, 2, 2, 1))
        self.assertEqual(page.index['buttons/b.tga'][:5], (path, x, y, w, h))
        with Image.open(self.root/path) as saved:
            self.assertEqual(saved.getpixel((x-1, y-1)), image.getpixel((0, 0)))
            self.assertEqual(saved.getpixel((x+w, y+h)), image.getpixel((2, 1)))
        manifest = dict(texture_atlas=dict(version=1, index='sprites/atlas.txt', pages=page.pages),
                        project_images=[dict(file=k) for k in page.index])
        (self.root/'manifest.json').write_text(json.dumps(manifest))
        (self.root/'sprite-map.json').write_text('{}')
        files = {p.relative_to(self.root).as_posix():p for p in self.root.rglob('*') if p.is_file()}
        self.assertEqual(validate_ui_atlas(files), set(page.index))
        index = files['sprites/atlas.txt']
        index.write_text(index.read_text().replace('\t1\t1\t3\t2', '\t9\t1\t3\t2'))
        with self.assertRaises(ValueError):
            validate_ui_atlas(files)

    def test_packing_has_no_overlap_even_at_borders(self):
        images = {i:Image.new('RGBA', (1+i*13%17, 1+i*7%11)) for i in range(80)}
        seen = set()
        for (w, h), items in skyline(images, 32):
            self.assertLessEqual(max(w, h), 32)
            occupied = set()
            for key, x, y in items:
                self.assertNotIn(key, seen)
                seen.add(key)
                image = images[key]
                self.assertLess(x+image.width, w)
                self.assertLess(y+image.height, h)
                for i in range(x-1, x+image.width+1):
                    for j in range(y-1, y+image.height+1):
                        self.assertNotIn((i, j), occupied)
                        occupied.add((i, j))
        self.assertEqual(seen, images.keys())

    def test_only_blank_art_used_and_placeholder_retains_source(self):
        source = self.root/'imagesets'
        source.mkdir()
        (source/'x.imageset').write_text(
            '<Imageset Name="s" Imagefile="gamedata/ui/imagesets/x.png">'
            '<Image Name="a" XPos="2" YPos="1" Width="2" Height="1"/>'
            '<Image Name="b" XPos="0" YPos="0" Width="2" Height="1"/></Imageset>')
        sprites = {f'set:s image:{key}':dict(file=f'../sprites/{key}.tga', size=[2, 1],
                   atlas='imagesets/x.png', region=box) for key, box in [('a',[2,1,2,1]), ('b',[0,0,2,1])]}
        (self.root/'sprite-map.json').write_text(json.dumps(sprites))
        writer = AtlasWriter(self.root)
        Image.new('RGBA', (2, 1), 'red').save(self.root/'sprites/b.tga')
        ref = dict(key='s|a', atlas='imagesets/hd.png', box=[0,0,4,2], id='0018', file='01 高清部件/0018.png', ref='02 中文参考/0018.png')
        with ZipFile(self.root/'kit.zip', 'w') as archive:
            archive.writestr('kit/位置与译文.json', json.dumps([ref]))
            archive.writestr('kit/08 无字图集/切片清单.csv',
                '资源键,图集文件,X,Y,宽,高,名称,部件编号\ns|a,imagesets/hd.png,0,0,4,2,按钮,0018\n'
                's|b,imagesets/hd.png,0,0,4,2,透明占位,\n')
            archive.writestr('kit/08 无字图集/ui/imagesets/hd.png', png('black'))
            archive.writestr('kit/'+ref['ref'], png('green'))
            archive.writestr('kit/'+ref['file'], png('blue'))
        with ZipFile(self.root/'kit.zip') as archive:
            report = compile_sprites(writer, self.root, self.root, archive, kit_data(archive), {'s|a':['demo:button:normal']}, set())
        writer.finish()
        self.assertEqual(report['retained'], {'s|b':'placeholder'})
        self.assertNotIn('pal4-ui:imagesets/x.png?2,1,2,1,0', writer.index)
        for key, expected in [('a',(0,0,255,255)), ('b',(255,0,0,255))]:
            name, x, y, *_ = writer.index[f'sprites/{key}.tga']
            with Image.open(self.root/name) as page:
                self.assertEqual(page.getpixel((x,y)), expected)
