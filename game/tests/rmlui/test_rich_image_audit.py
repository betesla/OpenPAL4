import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from audit_rich_images import audit


class RichImageAuditTests(unittest.TestCase):
    def fixture(self, root):
        (root/'imagesets').mkdir()
        image = Image.new('RGBA', (2, 2), 'white')
        image.save(root/'imagesets/art.png')
        (root/'imagesets/art.imageset').write_text('<Imageset Name="art" Imagefile="gamedata/ui/imagesets/art.png"><Image Name="word" XPos="0" YPos="0" Width="2" Height="2"/></Imageset>')
        (root/'consumers.tsv').write_text('table\trecord\tfield\tmarkup\nTutorial\t1\tSTRING\t<image set=art name=word/>\n')
        (root/'static.json').write_text(json.dumps(dict(asset_manifest_sha256='manifest', rich_image_definitions=[
            dict(table='Tutorial', source='set:art image:word', text='确认', layout='layouts/Tutorial.rml')])))
        (root/'reviews.json').write_text(json.dumps(dict(entries=[dict(source='set:art image:word',
            rgba_sha256=hashlib.sha256(image.tobytes()).hexdigest(), kind='text')])))

    def run_audit(self, root):
        return audit(root, root/'consumers.tsv', root/'static.json', root/'reviews.json')

    def test_dynamic_words_require_declared_replacement_for_actual_consumer_table(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); self.fixture(root)
            self.assertEqual(self.run_audit(root)['status'], 'passed')
            (root/'consumers.tsv').write_text('table\trecord\tfield\tmarkup\nOther\t1\tSTRING\t<image set=art name=word/>\n')
            result = self.run_audit(root)
            self.assertEqual(result['unresolved'][0]['status'], 'unreplaced-text')
            self.assertFalse(result['full_text_migration_verified'])

    def test_changed_pixels_invalidate_review(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); self.fixture(root)
            Image.new('RGBA', (2, 2), 'black').save(root/'imagesets/art.png')
            self.assertEqual(self.run_audit(root)['unresolved'][0]['status'], 'unreviewed-or-changed-pixels')

    def test_outside_atlas_crop_cannot_be_reviewed_as_padded_pixels(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); self.fixture(root)
            path = root/'imagesets/art.imageset'
            path.write_text(path.read_text().replace('Width="2"', 'Width="3"'))
            with self.assertRaisesRegex(ValueError, 'invalid original rich crop'):
                self.run_audit(root)


if __name__ == '__main__':
    unittest.main()
