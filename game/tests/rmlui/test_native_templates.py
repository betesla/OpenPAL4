from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools/ui/rmlui'))
from convert_ui import native_template_name


class NativeTemplateTests(unittest.TestCase):
    def test_runtime_requires_explicit_header_and_body_closing_tags(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'art.rml'
            for markup in ('<head/><body></body>', '<head></head><body/>'):
                path.write_text('<template name="art">' + markup + '</template>', encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'invalid native RmlUi template'):
                    native_template_name(path)
            path.write_text('<template name="art"><head></head><body></body></template>', encoding='utf-8')
            self.assertEqual(native_template_name(path), 'art')


if __name__ == '__main__':
    unittest.main()
