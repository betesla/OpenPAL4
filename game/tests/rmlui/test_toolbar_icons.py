"""Approved source recipe and generated frame boundaries, without game data."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from project_paths import RMLUI_ASSETS
from toolbar_icons import ToolbarIcons,palette


class ToolbarIconTests(unittest.TestCase):
    def test_disabled_palette_preserves_every_coverage_value(self):
        image=Image.new('RGBA',(256,1));image.putdata([(10,210,8,a) for a in range(256)])
        result=palette(image,'#79bce9','#e6f6ff',.15)
        self.assertEqual(list(result.getchannel('A').getdata()),list(range(256)))
        self.assertTrue(all(b>g>r for r,g,b,a in result.getdata()))

    def test_shared_masters_build_four_matching_padded_frames(self):
        with tempfile.TemporaryDirectory() as temp:
            out=Path(temp);icons=ToolbarIcons(RMLUI_ASSETS/'toolbar',out)
            source=icons.definition
            self.assertEqual(source['glow_strength'],1)
            self.assertEqual(len({s['background'] for f in source['families'].values() for s in f['states'].values()}),1)
            for family,f in source['families'].items():
                for state in '234':self.assertNotIn('shadow',f['states'][state])
                self.assertEqual(f['states']['4']['body'],f['states']['1']['body'])
            markup=ET.fromstring(icons.markup('set:zuoxia0 image:duanzao1'))
            self.assertEqual(markup.tag,'pal4-state-image');self.assertEqual(markup.get('duration'),'0.15')
            for name in ['normal','hover','pressed','disabled']:
                frame=Image.open(out/markup.get('src-'+name).removeprefix('../'))
                self.assertEqual(frame.size,tuple(n+128 for n in source['families']['duanzao']['size']))
                self.assertEqual(frame.getchannel('A').getextrema(),(0,255))
            self.assertEqual(len(icons.members),4)
            icons.markup('set:zuoxia0 image:duanzao3')
            self.assertEqual(len(icons.members),4,'selected and pressed must reuse the same cache')

    def test_master_edits_require_a_new_pinned_recipe(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);source=RMLUI_ASSETS/'toolbar'
            recipe=json.loads((source/'toolbar.json').read_text(encoding='utf-8'))
            name=recipe['families']['duanzao']['states']['1']['body']
            (root/'toolbar.json').write_text(json.dumps(recipe),encoding='utf-8')
            (root/name).write_bytes(b'corrupt master')
            with self.assertRaisesRegex(ValueError,'hash mismatch'):
                ToolbarIcons(root,root/'out').load(name)


if __name__=='__main__':unittest.main()
