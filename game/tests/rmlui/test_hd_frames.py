"""Semantic checks for the optional HD layout pass, with no game assets."""
from pathlib import Path
import sys
import unittest
from xml.etree import ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from hd_frames import THEMES, ending, movie, replace_faces, theme
from hd_live_art import blank_face
from convert_ui import Compiler


class FrameTest(unittest.TestCase):
    def test_score_band_waits_for_animated_rank_panel(self):
        doc = ET.fromstring('''<div data-name="Root"><div data-name="PanelScoreMark" style="left:40%;"/>
            <div data-name="PanelScoreLv"><img/><span>Rank</span></div>
            <div data-name="zuo"/><div data-name="PanelProp"/></div>''')
        ending(doc, lambda key,*args:key)
        self.assertIsNone(doc.find("./div[@class='hd-frame']"))
        rank = doc.find("./div[@data-name='PanelScoreLv']")
        self.assertIn('width:100vw;', rank.find("./div[@class='hd-frame']").get('style'))
        self.assertEqual(rank.find('span').text, 'Rank')
        self.assertEqual(doc[0].get('style'), 'left:40%;z-index:1;')

    def test_segmented_progress_uses_skin_and_clips_lit_tiles(self):
        compiler = Compiler.__new__(Compiler)
        compiler.sprite = lambda value: dict(file=value, size=(8,12)) if value else None
        props = {'ol'+k+'Image':k for k in ('ContainerLeft', 'ContainerMiddle', 'ContainerRight',
                                             'DimSegment', 'BrightSegment')}
        doc = ET.fromstring('<div>'+compiler.progress_layers(dict(props, CurrentProgress='.65'), 96)+'</div>')
        fill = doc.find(".//*[@class='progress-fill']")
        self.assertIn('width:65%;', fill.get('style'))
        self.assertIn('clip:always;', fill.get('style'))
        self.assertEqual(len(fill.findall("img[@src='BrightSegment']")), 10)
        self.assertEqual(len(doc.findall(".//img[@src='DimSegment']")), 10)
        self.assertEqual(len(doc.findall(".//img[@src='ContainerLeft']")), 1)
        self.assertIn('width:0%;', compiler.progress_layers({}, 96))

    def test_eight_regions_and_live_children_survive(self):
        all_keys = set()
        for page, number in THEMES.items():
            doc = ET.fromstring('''<rml><div data-name="Root"><div data-name="di">
                <div data-name="shang"><div class="page-header-right">
                <img src="legacy"/><span class="page-heading">Title</span></div>
                <button data-name="Tab"/></div>
                <div data-name="youxia" data-layout-owned="left top">
                <img src="optional"/><button data-name="BtnClose"/></div>
                <div data-name="zuoxia"><img src="legacy"/></div>
                </div></div></rml>''')
            theme(doc, number, lambda k,v:k)
            frame = doc.find(".//*[@class='hd-frame']")
            keys = {n.get('src') for n in frame.iter('img')}
            self.assertEqual(len(keys), 8, page)
            all_keys.update(keys)
            self.assertTrue(all('pointer-events:none;' in n.get('style') for n in frame.iter()))
            self.assertIn('width:100%', frame[2].get('style'))
            self.assertIn('right:0;', frame[5].get('style'))
            self.assertEqual(doc.find('.//span').text, 'Title')
            self.assertEqual([n.get('data-name') for n in doc.iter('button')], ['Tab','BtnClose'])
            self.assertIsNone(doc.find(".//*[@src='legacy']"))
            owner = doc.find(".//*[@data-name='youxia']")
            self.assertEqual(owner.get('data-layout-owned'), 'left top' if number==1 else 'left top image')
            self.assertEqual(owner.find('img') is not None, number==1)
        self.assertEqual(len(all_keys), 56)

    def test_movie_uses_nonoverlapping_caps_not_a_scaled_backdrop(self):
        doc = ET.fromstring('''<rml><div data-name="di"><div data-name="shang"/>
            <div data-name="zuo"/><div data-name="you"/><div data-name="xia"/>
            <button data-name="BtnPause"/></div></rml>''')
        crops = []
        def use(key, part, crop):
            crops.append(crop)
            return part
        movie(doc, use)
        self.assertEqual(len(crops), 8)
        for i, (x,y,r,b) in enumerate(crops):
            self.assertTrue(0 <= x < r <= 1920 and 0 <= y < b <= 1080)
            self.assertFalse(x <= 960 < r and y <= 540 < b)
            for xx,yy,rr,bb in crops[:i]:
                self.assertTrue(x>=rr or xx>=r or y>=bb or yy>=b)
        self.assertIsNotNone(doc.find(".//*[@data-name='BtnPause']"))

    def test_minimap_rails_do_not_take_ownership_of_map_content(self):
        doc = ET.fromstring('''<div data-name="ImgMinimap">
            <img class="frame" src="a"/><div class="frame"><img src="b"/></div></div>''')
        replace_faces(doc, 'minimap', {'a':'zhujiemian0|zyixiakuang1','b':'zhujiemian0|zyixiakuang7'},
                      lambda key,*args:key)
        self.assertEqual([i.get('src') for i in doc.iter('img')],
                         ['duihuakuang0|aitherHudMinimapFrame1','duihuakuang0|aitherHudMinimapFrame7'])
        self.assertNotIn('image', doc.get('data-layout-owned',''))

    def test_blank_faces_are_exact_not_prefix_guesses(self):
        self.assertEqual(blank_face('biaoti20|xiayiyeno'), 'biaoti0|galleryHD_xiayiyeno')
        self.assertEqual(blank_face('maimai0|anniunew1'), 'biaoti20|quizHD_anniunew1')
        for key in ('maimai0|anniu10','other|anniu1','gy0|you'):
            self.assertEqual(blank_face(key), key)
