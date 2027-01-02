"""Small synthetic source fixtures; never requires/distributes game data."""
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path
from PIL import Image, ImageChops

TOOLS=Path(__file__).resolve().parents[3]/"tools/ui/rmlui"
sys.path.insert(0,str(TOOLS))
from convert_ui import (Compiler, geometry, identity, safe_member, reconstruct_header_ornament,
                        reconstruct_menu_logo, menu_foreground, MAIN_MENU_FOREGROUND)
from layout_integrity import verify_layout_integrity
from project_paths import RMLUI_ASSETS


class ConversionTests(unittest.TestCase):
    def test_optional_toolbar_masters(self):
        # An unmodified checkout ships layouts, but no private toolbar artwork.
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            assets = root / "assets"
            assets.mkdir()
            source = root / "source"
            source.mkdir()
            self.fixture(source)
            compiler = Compiler(source, root / "compiled", assets=assets)
            self.assertIsNone(compiler.toolbar.matches("set:zuoxia0 image:daoju1"))
            self.assertFalse(compiler.stock_only)
            (assets / "toolbar").mkdir()
            with self.assertRaises(FileNotFoundError):
                Compiler(source, root / "invalid", assets=assets)

    def test_main_menu_foreground_covers_all_buttons_and_states(self):
        import xml.etree.ElementTree as ET
        layout=ET.parse(RMLUI_ASSETS/'layouts/MainWindow.rml').getroot()
        for name in MAIN_MENU_FOREGROUND:
            button=layout.find('.//button[@data-source-control="'+name+'"]')
            self.assertIsNotNone(button,name)
            for state in ('normal','hover','pressed','disabled'):
                self.assertTrue(any(img.get('src')==f'../skins/menu-foreground-{name}-{state}.tga'
                                    for img in button.findall('./img')),(name,state))
        self.assertEqual(len(MAIN_MENU_FOREGROUND),8)

    def test_main_menu_logo_preserves_original_alpha_fade(self):
        source = Image.new('RGBA', (165, 352), (81, 145, 179, 0))
        for opacity in range(256):
            source.paste((72, 38, 106, opacity), (20, opacity + 28, 110, opacity + 29))
        logo = reconstruct_menu_logo(source)
        self.assertEqual(logo.size, (660, 1408))
        original_fade = source.getchannel('A').resize(logo.size, Image.Resampling.LANCZOS)
        self.assertIsNone(ImageChops.difference(original_fade, logo.getchannel('A')).getbbox())

    def test_menu_foreground_only_fills_source_button_cutout(self):
        frame=Image.new('RGBA',(800,600),(20,180,120,255))
        old=Image.new('RGBA',(132,55),(0,0,0,255));old.paste((0,0,0,0),(90,10,110,30))
        modern=Image.new('RGBA',(264,116),(200,200,200,255))
        overlay=menu_foreground(frame,old,modern,(674,115))
        self.assertEqual(overlay.size,(528,220))
        self.assertEqual(overlay.getpixel((100,80))[3],0)
        self.assertEqual(overlay.getpixel((400,80)),(20,180,120,255))

    def test_composite_header_ornament_crops_and_preserves_alpha(self):
        source=Image.new('RGBA',(800,96),(0,0,0,0))
        source.paste((20,180,120,255),(82,0,400,96))
        result=reconstruct_header_ornament(source)
        self.assertEqual(result.size,(1272,384))
        self.assertEqual(result.getpixel((600,200)),(20,180,120,255))
        with self.assertRaises(ValueError):reconstruct_header_ornament(Image.new('RGBA',(799,96)))

    def test_generated_rml_and_styles_are_hashed_separately_from_source_xml(self):
        with tempfile.TemporaryDirectory() as directory:
            source=Path(directory)/'source';source.mkdir();self.fixture(source)
            output=Path(directory)/'compiled';manifest=Compiler(source,output).compile()
            self.assertTrue(verify_layout_integrity(output,manifest))
            row=manifest['layouts'][0]
            self.assertNotEqual(row['sha256'],row['rml_sha256'])
            path=output/row['rml'];path.write_bytes(path.read_bytes()+b'<!-- changed layout -->')
            with self.assertRaisesRegex(ValueError,'layout/style hash mismatch'):
                verify_layout_integrity(output,manifest)

    def test_poetry_text_is_authored_in_layout(self):
        import xml.etree.ElementTree as ET
        for index in range(2):
            authored=ET.parse(RMLUI_ASSETS/'layouts'/f'PoetryWindow{index}.rml').getroot()
            labels=[node for node in authored.iter('span') if 'poetry-glyph' in node.get('class','')]
            self.assertEqual(len(labels),28)
            self.assertTrue(all(len(node.text)==1 for node in labels))
            with tempfile.TemporaryDirectory() as temp:
                source=Path(temp)/'source';source.mkdir();self.fixture(source)
                original=ET.Element('GUILayout')
                def make_source(node,parent):
                    name=node.get('data-source-control')
                    if name:
                        target=ET.SubElement(parent,'Window',Type='OiramLook/StaticImage',Name=name)
                        ET.SubElement(target,'Property',Name='UnifiedAreaRect',Value='{{0,0},{0,0},{0,42},{0,44}}')
                        if node.get('data-replace-content')=='true':
                            ET.SubElement(target,'Property',Name='Image',Value='set:Test image:icon')
                        parent=target
                    for child in node:
                        if child.tag!='span':make_source(child,parent)
                make_source(authored.find('body'),original)
                ET.ElementTree(original).write(source/'layouts'/f'PoetryWindow{index}.xml')
                output=Path(temp)/'compiled';Compiler(source,output).compile()
                document=ET.parse(output/'layouts'/f'PoetryWindow{index}.rml')
                self.assertEqual(len(list(document.iter('img'))),0)
                letters=[node for node in document.iter('span') if 'poetry-glyph' in node.get('class','')]
                self.assertEqual([node.text for node in letters],[node.text for node in labels])
                self.assertEqual(len([node for node in document.iter() if node.get('data-name','').startswith('No')]),28)

    def test_nested_relative_geometry(self):
        self.assertEqual(geometry({"UnifiedAreaRect":"{{0.25,-10},{0.5,2},{0.75,10},{1,-2}}"},(400,200)),[90,102,220,96])

    def test_names_do_not_collide(self):
        self.assertEqual(len({identity(s) for s in ["a/b","a_b","a b","角色", "角色/"]}),5)

    def test_no_path_traversal(self):
        for name in ["../escape", "gamedata/ui/../../escape", "C:/x", "/x", "a/../x"]:
            with self.subTest(name=name),self.assertRaises(ValueError): safe_member(name)
        self.assertEqual(safe_member(r"gamedata\ui\imagesets\atlas.png"),"imagesets/atlas.png")

    def fixture(self,root):
        for directory in ["layouts","imagesets","fonts"]:(root/directory).mkdir()
        (root/"imagesets/test.imageset").write_text('<Imageset Name="Test" Imagefile="gamedata/ui/imagesets/test.png"><Image Name="icon" XPos="1" YPos="1" Width="2" Height="2" /></Imageset>')
        image=Image.new("RGBA",(4,4),(255,0,0,128));image.putpixel((1,1),(1,2,3,4));image.save(root/"imagesets/test.png")
        (root/"layouts/Test.xml").write_text('<GUILayout><Window Type="DefaultWindow" Name="Root"><Property Name="UnifiedAreaRect" Value="{{0,0},{0,0},{0,400},{0,300}}"/><Window Type="OiramLook/Button" Name="a/b"><Property Name="UnifiedAreaRect" Value="{{0.5,0},{0.5,0},{1,0},{1,0}}"/><Property Name="olNormalImage" Value="set:Test image:icon"/><Property Name="Text" Value="&lt;literal&gt; &amp; text"/><Property Name="Disabled" Value="True"/></Window></Window></GUILayout>')

    def test_parent_geometry_sprite_alpha_and_literal_text(self):
        with tempfile.TemporaryDirectory() as temp:
            source=Path(temp)/"source";source.mkdir();self.fixture(source)
            output=Path(temp)/"compiled"
            result=Compiler(source,output).compile()
            self.assertEqual((len(result["layouts"]),result["controls"],result["sprites"]),(1,2,1))
            self.assertEqual(result["issues"],[])
            controls=json.loads((output/"source-map.json").read_text())
            child=next(c for c in controls if c["name"]=="a/b")
            self.assertEqual(child["absolute_box"],[200,150,200,150])
            self.assertEqual(child["parent_id"],next(c["id"] for c in controls if c["name"]=="Root"))
            markup=(output/"layouts/Test.rml").read_text()
            self.assertIn('[data-name="a/b"]',markup)
            self.assertIn('href="../responsive.rcss"',markup)
            self.assertEqual(result['layout_model'],'rml-responsive-v1')
            self.assertTrue((output/'responsive.rcss').is_file())
            self.assertIn('&lt;literal&gt; &amp; text',markup)
            self.assertIn('disabled="disabled"',markup)
            image=Image.open(next((output/"sprites").glob("*.tga"))).convert("RGBA")
            self.assertEqual(image.getpixel((0,0)),(1,2,3,4))

    def test_static_image_background_aliases_are_rendered(self):
        # GameInfo uses StaticImage captions, while the game also writes a text
        # property which its image renderer does not display.
        import xml.etree.ElementTree as ET
        for property_name in ("BackgroundImage", "olBackgroundImage"):
            with self.subTest(property_name=property_name), tempfile.TemporaryDirectory() as temp:
                source=Path(temp)/"source";source.mkdir();self.fixture(source)
                path=source/"layouts/Test.xml";tree=ET.parse(path)
                image=ET.SubElement(tree.getroot().find("Window"),"Window",Type="OiramLook/StaticImage",Name="caption")
                ET.SubElement(image,"Property",Name="UnifiedAreaRect",Value="{{0,0},{0,0},{0,85},{0,13}}")
                ET.SubElement(image,"Property",Name=property_name,Value="set:Test image:icon")
                tree.write(path);output=Path(temp)/"compiled";Compiler(source,output).compile()
                caption=next(n for n in ET.parse(output/"layouts/Test.rml").iter() if n.get("data-name")=="caption")
                sprite=caption.find("img")
                self.assertIsNotNone(sprite)
                self.assertEqual(sprite.get("class"),"sprite normal")
                with Image.open(output/"layouts"/sprite.get("src")) as pixels:
                    self.assertEqual(pixels.convert("RGBA").getpixel((0,0)),(1,2,3,4))

    def test_frame_enabled_does_not_hide_static_image(self):
        import xml.etree.ElementTree as ET
        with tempfile.TemporaryDirectory() as temp:
            source=Path(temp)/"source";source.mkdir();self.fixture(source)
            path=source/"layouts/Test.xml";tree=ET.parse(path)
            cases={}
            for prefix in ("", "ol"):
                for flag in (None, "True", "False", "0"):
                    name=f"panel{prefix}{flag}"
                    cases[name]=flag in (None, "True")
                    image=ET.SubElement(tree.getroot().find("Window"),"Window",Type="OiramLook/StaticImage",Name=name)
                    ET.SubElement(image,"Property",Name="UnifiedAreaRect",Value="{{0,0},{0,0},{0,85},{0,13}}")
                    for prop in ("Image",prefix+"TopFrameImage",prefix+"TopLeftFrameImage"):
                        ET.SubElement(image,"Property",Name=prop,Value="set:Test image:icon")
                    if flag is not None:
                        ET.SubElement(image,"Property",Name="FrameEnabled",Value=flag)
            tree.write(path);output=Path(temp)/"compiled";Compiler(source,output).compile()
            layout=ET.parse(output/"layouts/Test.rml")
            for name,enabled in cases.items():
                panel=layout.find(f".//*[@data-name='{name}']")
                self.assertIsNotNone(panel.find("img[@class='sprite normal']"),name)
                self.assertEqual(len(panel.findall("./*[@class='frame']")),2 if enabled else 0,name)

    def test_missing_image_is_explicit(self):
        with tempfile.TemporaryDirectory() as temp:
            source=Path(temp)/"source";source.mkdir();self.fixture(source)
            (source/"imagesets/test.png").unlink()
            result=Compiler(source,Path(temp)/"compiled").compile()
            self.assertTrue(any(i["kind"]=="unresolved_sprite" for i in result["issues"]))

    def test_authored_loading_composes_source_controls_without_losing_names(self):
        import xml.etree.ElementTree as ET
        with tempfile.TemporaryDirectory() as temp:
            source=Path(temp)/'source';source.mkdir();self.fixture(source)
            path=source/'layouts/Test.xml';tree=ET.parse(path);root=tree.getroot().find('Window')
            for child in list(root):
                if child.tag=='Window':root.remove(child)
            def child(parent,name):
                node=ET.SubElement(parent,'Window',Type='OiramLook/StaticImage',Name=name)
                ET.SubElement(node,'Property',Name='UnifiedAreaRect',Value='{{0,0},{0,0},{0,800},{0,600}}')
                return node
            background=child(root,'ditu');bar=child(background,'blanklightfull');child(bar,'ImgMask')
            child(background,'blank');child(background,'ImgPoser')
            tree.write(source/'layouts/loading.xml');path.unlink()
            output=Path(temp)/'compiled';Compiler(source,output).compile()
            doc=ET.parse(output/'layouts/loading.rml')
            names=[node.get('data-name') for node in doc.iter() if node.get('data-name')]
            self.assertCountEqual(names,['Root','ditu','blanklightfull','ImgMask','blank','ImgPoser'])
            self.assertEqual(doc.find('.//*[@id="canvas"]').get('class'),'viewport-canvas')
            layer=doc.find('.//*[@class="source-layer"]')
            self.assertEqual([node.get('data-name') for node in layer],['blanklightfull','blank','ImgPoser'])


if __name__=="__main__":unittest.main()
