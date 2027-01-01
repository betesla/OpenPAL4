import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from deploy_runtime_assets import deploy
from runtime_atlases import group_images
from PIL import Image


class DeploymentTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.assets = self.root/'converted'
        self.assets.mkdir()
        members = {'layouts/MainWindow.rml': '<rml/>', 'pal4.rcss': 'body{}',
                   'catalog.txt': 'MainWindow.xml\tlayouts/MainWindow.rml\n',
                   'sprites.txt': 'set:a image:b\tsprites/a.tga\n',
                   'sequences.txt': '', 'font-metrics.txt': 'system:13\tfonts/a.metrics.xml\n',
                   'sprites/a.tga': 'pixels', 'source-map.json': '{}',
                   'sprite-map.json': json.dumps({'set:a image:b': {'file': '../sprites/a.tga'}}),
                   'fonts/a.metrics.xml': '<SourceFontMetrics/>',
                   'fonts/a.ttf': 'original font must not be installed', 'fonts.txt': 'unused'}
        for name, value in members.items():
            path = self.assets/name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(value, encoding='utf-8')
        self.manifest = dict(format=1, design_size=[800, 600],
                             layouts=[dict(xml='MainWindow.xml', rml='layouts/MainWindow.rml')], sequences=[],
                             fonts=[dict(name='system', size='13', file='fonts/a.ttf', metrics_file='fonts/a.metrics.xml',
                                         metrics_sha256=hashlib.sha256(b'<SourceFontMetrics/>').hexdigest())])
        self.write_manifest()
        self.destination = self.root/'install/ui/rmlui'

    def write_manifest(self):
        (self.assets/'manifest.json').write_text(json.dumps(self.manifest), encoding='utf-8')

    def declare_layout_style_hashes(self):
        self.manifest['layout_style_hashes_version']=1
        self.manifest['layouts'][0]['rml_sha256']=hashlib.sha256((self.assets/'layouts/MainWindow.rml').read_bytes()).hexdigest()
        self.manifest['stylesheets']=['pal4.rcss']
        self.manifest['stylesheet_sha256']={'pal4.rcss':hashlib.sha256((self.assets/'pal4.rcss').read_bytes()).hexdigest()}
        self.write_manifest()

    def test_changed_generated_layout_or_style_cannot_publish(self):
        self.declare_layout_style_hashes()
        for member in ('layouts/MainWindow.rml','pal4.rcss'):
            with self.subTest(member=member):
                path=self.assets/member;original=path.read_bytes();path.write_bytes(original+b' changed')
                with self.assertRaisesRegex(ValueError,'layout/style hash mismatch'):
                    deploy(self.assets,self.destination)
                self.assertFalse(self.destination.exists());path.write_bytes(original)
        receipt=deploy(self.assets,self.destination)
        self.assertEqual(receipt['members']['layouts/MainWindow.rml'],self.manifest['layouts'][0]['rml_sha256'])

    def test_new_hash_contract_cannot_silently_omit_layout_or_style(self):
        self.declare_layout_style_hashes()
        value=self.manifest['layouts'][0].pop('rml_sha256');self.write_manifest()
        with self.assertRaisesRegex(ValueError,'Missing generated RML hash'):
            deploy(self.assets,self.destination)
        self.manifest['layouts'][0]['rml_sha256']=value
        self.manifest['stylesheet_sha256']={};self.write_manifest()
        with self.assertRaisesRegex(ValueError,'Incomplete stylesheet hashes'):
            deploy(self.assets,self.destination)

    def test_complete_deployment_without_exported_fonts_and_no_overwrite(self):
        receipt = deploy(self.assets, self.destination)
        self.assertTrue((self.destination/'layouts/MainWindow.rml').is_file())
        self.assertFalse((self.destination/'fonts.txt').exists())
        self.assertFalse((self.destination/'fonts/a.ttf').exists())
        for member, digest in receipt['members'].items():
            self.assertEqual(hashlib.sha256((self.destination/member).read_bytes()).hexdigest(), digest)
        with self.assertRaises(FileExistsError):
            deploy(self.assets, self.destination)
        self.assertEqual(json.loads((self.destination/'deployment.json').read_text()), receipt)

    def test_missing_sprite_does_not_publish_partial_install(self):
        (self.assets/'sprites/a.tga').unlink()
        with self.assertRaises(ValueError):
            deploy(self.assets, self.destination)
        self.assertFalse(self.destination.exists())

    def test_atlas_preserves_layout_and_excludes_cpu_and_rect_sources(self):
        rml = self.assets/'layouts/MainWindow.rml'
        rml.write_text('<rml><body><img src="../sprites/a.tga"/>'
                       '<pal4-state-image src-normal="../skins/blend.tga"/>'
                       '<img src="../skins/crop.tga" rect="0 0 4 4"/></body></rml>', encoding='utf-8')
        (self.assets/'skins').mkdir()
        self.manifest['project_images'] = []
        for name in ['sprites/a.tga', 'skins/blend.tga', 'skins/crop.tga']:
            source = self.assets/name
            Image.new('RGBA', (16, 12), (50, 40, 80, 210)).save(source)
            if name.startswith('skins/'):
                self.manifest['project_images'].append(dict(file=name, sha256=hashlib.sha256(source.read_bytes()).hexdigest()))
        self.declare_layout_style_hashes()
        receipt = deploy(self.assets, self.destination, atlas_size=256)
        self.assertEqual((receipt['atlas_format'], receipt['packed_images'], receipt['atlas_pages']), (1, 1, 1))
        self.assertEqual((self.destination/'layouts/MainWindow.rml').read_bytes(), rml.read_bytes())
        self.assertEqual((self.destination/'atlases.txt').read_text(encoding='utf-8'),
                         'sprites/a.tga\tskins/atlases/stock-0.tga\t2 2 16 12\n')
        self.assertFalse((self.destination/'sprites/a.tga').exists())
        self.assertIn('skins/blend.tga', receipt['members'])
        self.assertIn('skins/crop.tga', receipt['members'])
        for member, digest in receipt['members'].items():
            self.assertEqual(hashlib.sha256((self.destination/member).read_bytes()).hexdigest(), digest)

    def test_quest_art_is_separate_from_shared_list_controls(self):
        mission = 'layouts/MissionWindow.rml'
        smith = 'layouts/SmithWindow.rml'
        arrow, art = 'skins/hd-arrow.tga', 'skins/hd-quest-z_90100.tga'
        (self.assets/mission).write_text(
            f'<div data-skin-up="../{arrow}" data-quest-z_90100="../{art}" data-quest-z_90101="../{art}"/>',
            encoding='utf-8')
        (self.assets/smith).write_text(f'<div data-skin-up="../{arrow}"/>', encoding='utf-8')
        groups = group_images(self.assets, [mission, smith, arrow, art])
        self.assertEqual(groups, {'inventory': [arrow], 'quest': [art]})

    def test_oversized_atlas_sprite_does_not_publish(self):
        Image.new('RGBA', (255, 8)).save(self.assets/'sprites/a.tga')
        with self.assertRaisesRegex(ValueError, 'padding'):
            deploy(self.assets, self.destination, atlas_size=256)
        self.assertFalse(self.destination.exists())

    def test_shared_skin_is_hash_checked_and_deployed(self):
        path=self.assets/'skins/page-header.tga';path.parent.mkdir();path.write_bytes(b'private-skin-fixture')
        self.manifest['project_images']=[{'file':'skins/page-header.tga','sha256':hashlib.sha256(path.read_bytes()).hexdigest()}]
        self.write_manifest();path.write_bytes(b'tampered')
        with self.assertRaises(ValueError):deploy(self.assets,self.destination)
        self.assertFalse(self.destination.exists())
        path.write_bytes(b'private-skin-fixture');receipt=deploy(self.assets,self.destination)
        self.assertIn('skins/page-header.tga',receipt['members'])

    def test_declared_responsive_stylesheet_is_required_and_deployed(self):
        self.manifest['stylesheets']=['pal4.rcss','responsive.rcss'];self.write_manifest()
        with self.assertRaises(ValueError):deploy(self.assets,self.destination)
        (self.assets/'responsive.rcss').write_text('.screen{width:100%;}',encoding='utf-8')
        receipt=deploy(self.assets,self.destination)
        self.assertIn('responsive.rcss',receipt['members'])

    def test_stale_catalog_cannot_publish_an_incomplete_install(self):
        (self.assets/'sprites.txt').write_text('set:a image:b\tsprites/absent.tga\n', encoding='utf-8')
        with self.assertRaises(ValueError):
            deploy(self.assets, self.destination)
        self.assertFalse(self.destination.exists())

    def test_native_template_is_required_hash_checked_and_deployed(self):
        path=self.assets/'templates/picture.rml';path.parent.mkdir()
        content=b'<template name="art"><head/><body/></template>'
        path.write_bytes(content)
        self.manifest['templates']=[dict(name='art',file='templates/picture.rml',sha256=hashlib.sha256(content).hexdigest())]
        self.write_manifest();path.write_bytes(b'changed')
        with self.assertRaises(ValueError):deploy(self.assets,self.destination)
        self.assertFalse(self.destination.exists())
        path.write_bytes(content);receipt=deploy(self.assets,self.destination)
        self.assertIn('templates/picture.rml',receipt['members'])
        self.assertEqual((self.destination/'templates/picture.rml').read_bytes(),content)

    def test_metrics_changed_and_foreign_layout_are_rejected(self):
        (self.assets/'fonts/a.metrics.xml').write_text('changed', encoding='utf-8')
        with self.assertRaises(ValueError):
            deploy(self.assets, self.destination)
        (self.assets/'fonts/a.metrics.xml').write_text('<SourceFontMetrics/>', encoding='utf-8')
        self.manifest['layouts'][0]['rml'] = 'layouts/../../foreign.rml'
        self.write_manifest()
        with self.assertRaises(ValueError):
            deploy(self.assets, self.destination)
        self.assertFalse(self.destination.exists())


if __name__ == '__main__':
    unittest.main()
