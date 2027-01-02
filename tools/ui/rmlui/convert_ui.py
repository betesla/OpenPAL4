"""Compile PAL4's original XML/imagesets to RML/RCSS, without CEGUI.

Original game assets and generated documents stay outside source control. Unknown
properties remain in the source map and are reported rather than discarded.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import html
import json
import re
import shutil
import subprocess
import tempfile
from collections import Counter
from pathlib import Path
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageFilter
from project_paths import RMLUI_ASSETS
from toolbar_icons import ToolbarIcons


COMPOSITE_HEADER_ORNAMENTS = {
    'CastWindow': 'set:biaoti0 image:3shang',
    'IntroductionWindow': 'set:biaoti0 image:5shang',
    'PalTestWindow': 'set:biaoti20 image:8shang',
}
MAIN_MENU_FOREGROUND = {
    'BtnNewGame': (56, 378), 'BtnLoadGame': (44, 472),
    'BtnExit': (108, 545), 'BtnPicture': (644, 514),
    'BtnMovie': (557, 0), 'BtnInfomation': (666, 44),
    'BtnAboutPal': (674, 115), 'BtnQuest': (616, 198),
}
MAIN_MENU_FRAME_LAYERS = (
    ('set:biaoti0 image:1youshang', (534, 0), (266, 325)),
    ('set:biaoti20 image:1youxia2', (589, 487), (211, 113)),
    ('set:biaoti0 image:1youxia', (635, 401), (165, 199)),
    ('set:biaoti0 image:1xia2', (233, 557), (59, 43)),
    ('set:biaoti0 image:1zuoxia', (0, 310), (234, 290)),
)
MAIN_MENU_LOGO = "set:biaoti30 image:LOGO"


def menu_foreground(frame: Image.Image, source_button: Image.Image,
                    modern_button: Image.Image, position: tuple[int, int]) -> Image.Image:
    """Extract the original frame visible through this state of the source button."""
    if frame.size != (800,600) or source_button.size != (132,55):
        raise ValueError('unexpected main menu source dimensions')
    scale=4; size=(132*scale,55*scale)
    x,y=position; crop=frame.convert('RGBA').crop((x,y,x+132,y+55)).resize(size,Image.Resampling.LANCZOS)
    source_alpha=source_button.convert('RGBA').getchannel('A').resize(size,Image.Resampling.LANCZOS)
    modern_alpha=modern_button.convert('RGBA').getchannel('A').resize(size,Image.Resampling.LANCZOS)
    mask=ImageChops.subtract(modern_alpha,source_alpha)
    crop.putalpha(ImageChops.multiply(crop.getchannel('A'),mask))
    return crop


def reconstruct_header_ornament(image: Image.Image) -> Image.Image:
    """Reconstruct the missing fixed-width source ornament, not a new artwork.

    Pillow resizes RGBA in premultiplied-alpha space, avoiding dark fringes.
    The source is deliberately supplied by the user's extracted ui.cpk.
    """
    if image.size != (800, 96):
        raise ValueError('unexpected composite header dimensions')
    return image.convert('RGBA').crop((82, 0, 400, 96)).resize((1272, 384), Image.Resampling.LANCZOS)


def reconstruct_menu_logo(image: Image.Image) -> Image.Image:
    """Refine the archive's brush strokes without sharpening its alpha fade."""
    if image.size != (165, 352):
        raise ValueError("unexpected main menu logo dimensions")
    high = image.convert("RGBa").resize((660, 1408), Image.Resampling.LANCZOS)
    *colors, alpha = high.split()
    # Refine only the stronger ink and crest details. The translucent cloud
    # and registration of the printed seal continue to come from the atlas.
    weight = alpha.point(lambda value: max(0, min(255, (value - 128) * 4)))
    detail = ImageFilter.UnsharpMask(radius=2.1, percent=70, threshold=2)
    refined = [ImageChops.darker(Image.composite(channel.filter(detail), channel, weight), alpha)
               for channel in colors]
    return Image.merge("RGBa", (*refined, alpha)).convert("RGBA")


def native_template_name(path: Path) -> str:
    text = path.read_text(encoding='utf-8-sig')
    definition = ET.fromstring(text)
    name = definition.get('name', '')
    # RmlUi Template::Load locates explicit closing head/body tags before
    # parsing XML. XML-valid self-closing tags fail at runtime.
    if (definition.tag != 'template' or not name or
            definition.find('head') is None or definition.find('body') is None or
            not re.search(r'</head\s*>', text) or not re.search(r'</body\s*>', text)):
        raise ValueError('invalid native RmlUi template: ' + path.name)
    return name


def xml(path: Path) -> ET.Element:
    raw = path.read_bytes()
    try:
        text = raw.decode("utf-8-sig")
    except UnicodeDecodeError:
        text = raw.decode("gbk")
    text = re.sub(r'encoding\s*=\s*[\'"][^\'"]+[\'"]', 'encoding="UTF-8"', text, count=1)
    return ET.fromstring(text)


def safe_member(value: str) -> str:
    value = value.replace("\\", "/")
    if value.lower().startswith("gamedata/ui/"):
        value = value[len("gamedata/ui/"):]
    if not value or value.startswith("/") or ":" in value or ".." in value.split("/"):
        raise ValueError(f"unsafe UI member {value!r}")
    return value


def identity(value: str) -> str:
    # Names with slashes, spaces or Chinese characters must not collide.
    return "w-" + value.encode("utf-8").hex()


def numbers(value: str, count: int) -> list[float]:
    result = [float(n) for n in re.findall(r"[-+]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][-+]?\d+)?", value)]
    if len(result) != count:
        raise ValueError(f"expected {count} numbers: {value}")
    return result


def geometry(properties: dict, parent: tuple[float, float]) -> list[float]:
    if "UnifiedAreaRect" in properties:
        n = numbers(properties["UnifiedAreaRect"], 8)
        left, top = n[0] * parent[0] + n[1], n[2] * parent[1] + n[3]
        return [left, top, n[4] * parent[0] + n[5] - left, n[6] * parent[1] + n[7] - top]
    # Older resources may use relative Position/Size or absolute variants.
    position = numbers(properties.get("Position", "0 0"), 2)
    size = numbers(properties.get("Size", "1 1"), 2)
    if properties.get("MetricsMode", "Relative") == "Absolute":
        result = position + size
    else:
        result = [position[0]*parent[0], position[1]*parent[1], size[0]*parent[0], size[1]*parent[1]]
    for prop, index in [("AbsolutePosition", 0), ("AbsoluteSize", 2)]:
        if prop in properties:
            result[index:index+2] = numbers(properties[prop], 2)
    return result


STYLES = r'''
body { margin:0; width:100%; height:100%; font-family:pal4; font-size:12dp; color:#fff; background-color:transparent; overflow:hidden; }
#viewport { position:absolute; left:0; top:0; width:100%; height:100%; pointer-events:none; }
#canvas { position:absolute; width:800dp; height:600dp; left:50%; top:50%; margin-left:-400dp; margin-top:-300dp; pointer-events:none; }
.widget { position:absolute; z-index:0; box-sizing:border-box; margin:0; padding:0; border-width:0; background-color:transparent; pointer-events:none; overflow:visible; }
.widget.button,.widget.input,.widget.select,.widget.list,.widget.slider { pointer-events:auto; nav:auto; }
.widget .sprite,.widget .frame { position:absolute; pointer-events:none; }
.widget > .sprite { left:0; top:0; width:100%; height:100%; }
.widget > .content { position:absolute; left:0; top:0; width:100%; height:100%; pointer-events:none; white-space:pre-wrap; }
.widget .hover,.widget .pressed,.widget .disabled,.widget .selected { display:none; }
.has-hover:hover > .normal,.has-hover:focus > .normal { display:none; }
.has-hover:hover > .hover,.has-hover:focus > .hover { display:block; }
.has-pressed:active > .normal,.has-pressed:active > .hover { display:none; }
.has-pressed:active > .pressed { display:block; }
.has-selected.chosen > .normal,.has-selected.chosen > .hover { display:none; }
.has-selected.chosen > .selected { display:block; }
.has-disabled:disabled > .normal,.has-disabled:disabled > .hover,.has-disabled:disabled > .pressed,.has-disabled:disabled > .selected { display:none; }
.has-disabled:disabled > .disabled { display:block; }
.list { overflow-y:auto; overflow-x:hidden; }
.row { display:block; width:100%; min-height:20dp; padding:2dp 5dp; background-color:transparent; border-width:0; text-align:left; nav:vertical; }
.row:hover,.row:focus,.row.chosen { background-color:#719ca580; }
.list-content { width:100%; }
.entry { width:100%; height:100%; background-color:transparent; border-width:0; pointer-events:auto; }
.progress-fill { position:absolute; left:0; top:0; width:0%; height:100%; overflow:hidden; pointer-events:none; }
'''


class StockToolbar:
    """Keep buttons from the player's original atlas, not local HD masters."""
    members = {}

    def matches(self, _):
        return None


class Compiler:
    def __init__(self, source: Path, output: Path, font_metrics_tool: Path | None = None, *, stock_only=False, assets=None):
        self.source, self.output = source, output
        self.stock_only = stock_only
        self.assets = Path(assets) if assets is not None else RMLUI_ASSETS
        self.font_metrics_tool = font_metrics_tool.resolve() if font_metrics_tool else None
        if self.font_metrics_tool and not self.font_metrics_tool.is_file():
            raise FileNotFoundError(self.font_metrics_tool)
        self.maps, self.sprites, self.issues = [], {}, []
        self.toolbar=StockToolbar() if stock_only else ToolbarIcons(self.assets/'toolbar',output)
        self.types, self.properties = Counter(), Counter()
        self.font_definitions = {}
        self.sets = {}
        self.files = {str(p.relative_to(source)).replace("\\", "/").lower(): p for p in source.rglob("*") if p.is_file()}
        for path in sorted(source.rglob("*.imageset")):
            root = xml(path)
            self.sets[root.get("Name")] = (path, root, {i.get("Name"): i.attrib for i in root.findall("Image")})
        for path in sorted((source/"fonts").glob("*.font")):
            root=xml(path)
            self.font_definitions[root.get("Name", "").lower()]=root

    def resolve(self, member: str) -> Path:
        member = safe_member(member)
        try:
            return self.files[member.lower()]
        except KeyError:
            raise FileNotFoundError(member) from None

    def sprite(self, reference: str) -> dict | None:
        match = re.fullmatch(r"set:(\S+)\s+image:(\S+)", reference or "")
        if not match:
            return None
        if reference in self.sprites:
            return self.sprites[reference]
        try:
            path, definition, images = self.sets[match[1]]
            entry = images[match[2]]
            atlas_path = self.resolve(definition.get("Imagefile"))
            with Image.open(atlas_path) as source:
                x, y, w, h = [int(entry.get(n, 0)) for n in ("XPos", "YPos", "Width", "Height")]
                if w <= 0 or h <= 0 or x < 0 or y < 0 or x+w > source.width or y+h > source.height:
                    raise ValueError("sprite region outside atlas")
                crop = source.convert("RGBA").crop((x, y, x+w, y+h))
                name = hashlib.sha256(reference.encode()).hexdigest()[:24] + ".tga"
                crop.save(self.output / "sprites" / name)
                result = {"file": "../sprites/" + name, "size": [w, h], "offset": [int(entry.get("XOffset", 0)), int(entry.get("YOffset", 0))],
                          "source": reference, "imageset": str(path.relative_to(self.source)).replace("\\", "/"),
                          "atlas": str(atlas_path.relative_to(self.source)).replace("\\", "/"), "region": [x,y,w,h],
                          "pixel_sha256": hashlib.sha256(crop.tobytes()).hexdigest()}
                self.sprites[reference] = result
                return result
        except (KeyError, FileNotFoundError, ValueError, OSError) as error:
            self.issues.append({"kind":"unresolved_sprite", "reference":reference, "error":str(error)})
            return None

    @staticmethod
    def image(sprite: dict | None, kind: str, style: str = "") -> str:
        if not sprite:
            return ""
        return f'<img class="{kind}" src="{sprite["file"]}" style="{style}" />'

    def progress_layers(self, properties, width):
        """Keep the end caps fixed. Session::SetProgress clips the lit tiles."""
        value = max(0, min(1, float(properties.get("CurrentProgress", "0"))))
        # Absolute tiles do not create scrollable overflow in RmlUi. Force
        # the scissor even at zero width or every segment appears lit.
        fill = f'<div class="progress-fill" style="clip:always;z-index:1;width:{value*100:.9g}%;">'
        left, middle, right, dim, lit = (
            self.sprite(properties.get("ol"+part+"Image", ""))
            for part in ("ContainerLeft", "ContainerMiddle", "ContainerRight", "DimSegment", "BrightSegment"))
        if not all((left, middle, right, dim, lit)):
            return fill + '</div>'
        lw, rw = left['size'][0], right['size'][0]
        span = max(0, width-lw-rw)
        count = max(1, round(span / lit['size'][0]))
        step = span/count
        def tiles(sprite):
            return ''.join(self.image(sprite, 'frame',
                           f'left:{i*step:.7g}dp;top:0;width:{step:.7g}dp;height:100%;')
                           for i in range(count))
        return (self.image(left, 'frame', f'left:0;top:0;width:{lw}dp;height:100%;') +
                self.image(right, 'frame', f'right:0;top:0;width:{rw}dp;height:100%;') +
                f'<div class="frame" style="left:{lw}dp;right:{rw}dp;top:0;height:100%;">' +
                self.image(middle, 'frame', 'left:0;top:0;width:100%;height:100%;') +
                tiles(dim) + fill + tiles(lit) + '</div></div>')

    def control(self, node: ET.Element, layout: str, parent_size=(800., 600.), parent_id="", parent_position=(0.,0.)) -> str:
        name, typ = node.attrib["Name"], node.attrib["Type"]
        p = {n.attrib["Name"]:n.attrib.get("Value", "") for n in node.findall("Property")}
        box = geometry(p, parent_size)
        x,y,w,h = box
        key = identity(layout + "/" + parent_id + "/" + name)
        self.types[typ] += 1
        self.properties.update(p.keys())
        suffix = typ.rsplit("/",1)[-1].lower()
        kind = "button" if suffix in {"button","menubutton","checkbox","radiobutton"} else "list" if "list" in suffix else "slider" if "slider" in suffix else "select" if "combobox" in suffix else "input" if suffix == "editbox" else "progress" if "progress" in suffix else "text" if any(v in suffix for v in ["text", "editbox"]) else "image"
        if suffix in {"formattext", "formateditbox", "scenarioeditbox", "multilineeditbox"}:
            self.issues.append({"kind":"custom_text_controller", "layout":layout,"control":name,"type":typ})
        if p.get("PreciseHitTest") == "True":
            self.issues.append({"kind":"alpha_hit_test", "layout":layout,"control":name})
        style = f'left:{x:.9g}dp;top:{y:.9g}dp;width:{max(0,w):.9g}dp;height:{max(0,h):.9g}dp;'
        if p.get("Visible") == "False": style += "display:none;"
        if "Alpha" in p: style += f'opacity:{float(p["Alpha"]):.9g};'
        if p.get("AlwaysOnTop") == "True": style += "z-index:5;"
        if p.get("ClippedByParent") == "True": style += "overflow:hidden;"
        font_name=p.get("Font","system").lower()
        font=self.font_definitions.get(font_name)
        if font is not None and font.get("Type")=="Dynamic":
            style += f'font-family:pal4-{font_name};font-size:{float(font.get("Size","13")):.9g}dp;'
        if "LineSpaceExtent" in p and font is not None and font.get("Type")=="Dynamic":
            style += f'line-height:{float(font.get("Size","13"))+float(p["LineSpaceExtent"]):.9g}dp;'
        alignment = p.get("HorzFormatting", "")
        if "Right" in alignment: style += "text-align:right;"
        elif "Cent" in alignment: style += "text-align:center;"
        colour = p.get("NormalTextColour") or p.get("TextColours", "").split(":")[-1]
        if re.fullmatch(r"[\da-fA-F]{8}", colour): style += f"color:#{colour[2:]}{colour[:2]};"
        layers = ""
        states = {}
        normal_images = ["olNormalImage", "Image"]
        if suffix == "staticimage":
            normal_images += ["olBackgroundImage", "BackgroundImage"]
        normal_images += ["olClientBrushImage"]
        for state, props in [("normal", normal_images), ("hover", ["olHighlightImage"]), ("pressed", ["olPushedImage"]), ("disabled", ["olDisabledImage"]), ("selected", ["olSelectedImage"])]:
            sprite = next((self.sprite(p[k]) for k in props if k in p), None)
            if sprite:
                states[state] = sprite["source"]
                if not self.toolbar.matches(sprite['source']):layers += self.image(sprite, "sprite " + state)
        toolbar=next((ref for ref in states.values() if self.toolbar.matches(ref)),None)
        if toolbar:layers=self.toolbar.markup(toolbar)+layers
        # Resolve *all* image references, including scroll/list/slider skins.
        for value in p.values():
            if value.startswith("set:"): self.sprite(value)
        # StaticImage inherits a frame skin even when the XML disables its
        # rendering. The normal Image (e.g. kuang7) remains independent.
        frame_enabled = p.get("FrameEnabled", "true").strip().lower() not in {"false", "0"}
        frames = {pos:self.sprite(p.get("ol"+pos+"FrameImage", p.get(pos+"FrameImage", "")))
                  for pos in ["TopLeft","TopRight","BottomLeft","BottomRight","Top","Bottom","Left","Right"]
                  if frame_enabled}
        for pos, sprite in frames.items():
            if not sprite: continue
            sw, sh = sprite["size"]
            if pos in {"Top", "Bottom"}:
                left, right = frames[pos+"Left"], frames[pos+"Right"]
                lw, rw = left["size"][0] if left else 0, right["size"][0] if right else 0
                shape = f'left:{lw}dp;right:{rw}dp;height:{sh}dp;'+("top:0;" if pos=="Top" else "bottom:0;")
            elif pos in {"Left", "Right"}:
                top, bottom = frames["Top"+pos], frames["Bottom"+pos]
                th, bh = top["size"][1] if top else 0, bottom["size"][1] if bottom else 0
                shape = f'top:{th}dp;bottom:{bh}dp;width:{sw}dp;'+("left:0;" if pos=="Left" else "right:0;")
            else:
                shape = f'width:{sw}dp;height:{sh}dp;'+("left:0;" if "Left" in pos else "right:0;")+("top:0;" if "Top" in pos else "bottom:0;")
            # A replaced img with auto width/height keeps its intrinsic size,
            # even with both opposite offsets set. Stretch a normal container
            # between the corners, then fill that box with the source pixels.
            if pos in {"Top", "Bottom", "Left", "Right"}:
                layers += f'<div class="frame" style="{shape}">{self.image(sprite, "frame-image", "width:100%;height:100%;")}</div>'
            else:
                layers += self.image(sprite, "frame", shape)
        text = html.escape(p.get("Text", ""))
        if kind == "slider":
            content = f'<input class="entry" type="range" min="0" max="{html.escape(p.get("MaxValue","1"),quote=True)}" step="0.01" value="{html.escape(p.get("CurrentValue","0"),quote=True)}" />'
        elif kind == "select":
            content = '<select class="entry"></select>'
        elif kind == "input":
            content = f'<input class="entry" type="text" value="{html.escape(p.get("Text", ""), quote=True)}" />'
        else:
            content = f'<span class="content">{text}</span>'
        if kind == "progress":
            content += self.progress_layers(p, w)
        classes = f"widget {kind}" + "".join(" has-"+state for state in states if state!="normal")
        if toolbar:classes+=' toolbar-icon'
        children = "".join(self.control(n, layout, (w,h), key, (parent_position[0]+x,parent_position[1]+y)) for n in node.findall("Window"))
        self.maps.append({"id":key,"layout":layout,"name":name,"type":typ,"kind":kind,"parent_id":parent_id,
                          "local_box":box,"absolute_box":[parent_position[0]+x,parent_position[1]+y,w,h],"properties":p,"states":states})
        tag = "button" if kind=="button" else "div"
        attrs = ' disabled="disabled"' if p.get("Disabled")=="True" else ""
        self.style_rules.append('[data-name='+json.dumps(name,ensure_ascii=False)+'] {'+style+'}')
        self.current_styles[name]=style
        return f'<{tag} id="{key}" class="{classes}" data-name="{html.escape(name,quote=True)}" data-type="{html.escape(typ,quote=True)}" data-font="{html.escape(font_name,quote=True)}" data-sequence="{html.escape(p.get("SegImage",""),quote=True)}"{attrs}>{layers}{content}{children}</{tag}>'

    def document(self, layout, body):
        # Author-owned RML composes source controls; it contains no game images
        # or duplicated source geometry. RmlUi itself resolves its RCSS layout.
        authored=self.assets/'layouts'/Path(layout).with_suffix('.rml')
        if not self.stock_only and authored.is_file():
            template=ET.parse(authored).getroot()
            default_source=template.get('data-source-layout',layout)
            used=set()
            def expand(node):
                reference=node.get('data-source-control')
                if reference:
                    source_layout=node.get('data-source-layout',default_source)
                    if source_layout not in self.source_documents:raise ValueError('missing authored source layout: '+source_layout)
                    source=ET.fromstring('<source>'+self.source_documents[source_layout]+'</source>')
                    controls={item.get('data-name'):item for item in source.iter() if item.get('data-name')}
                    target_name=node.get('data-name',reference)
                    if reference not in controls or target_name in used:
                        raise ValueError('missing or repeated source control in authored layout: '+target_name)
                    used.add(target_name);result=copy.deepcopy(controls[reference])
                    result.attrib.update({k:v for k,v in node.attrib.items() if k not in ('data-source-control','data-source-layout')})
                    if target_name!=reference:
                        result.set('id',identity(layout+'/'+target_name))
                    # Imported controls retain their source defaults in CSS,
                    # below the author-owned responsive stylesheet in cascade.
                    for item in result.iter():
                        name=item.get('data-name')
                        original=reference if item is result else name
                        if name and original in self.source_styles[source_layout]:
                            self.style_rules.append('[data-name='+json.dumps(name,ensure_ascii=False)+'] {'+self.source_styles[source_layout][original]+'}')
                    if node.get('data-replace-content')=='true':
                        for child in list(result):result.remove(child)
                        for child in node:result.append(expand(child))
                    elif len(node):
                        for child in list(result):
                            if child.get('data-name'):result.remove(child)
                        for child in node:result.append(expand(child))
                    return result
                result=ET.Element(node.tag,node.attrib);result.text=node.text
                for child in node:result.append(expand(child))
                return result
            document=expand(template)
        else:
            document=ET.fromstring(f'<rml><head/><body><div id="viewport"><div id="canvas">{body}</div></div></body></rml>')
        head=document.find('head')
        if head is None:raise ValueError('authored layout requires head')
        ET.SubElement(head,'title').text=layout
        ET.SubElement(head,'link',{'type':'text/rcss','href':'../pal4.rcss'})
        ET.SubElement(head,'style').text='\n'.join(self.style_rules)
        ET.SubElement(head,'link',{'type':'text/rcss','href':'../responsive.rcss'})
        return ET.tostring(document,encoding='unicode')

    def compile(self):
        for name in ["layouts","sprites","fonts","sequences","templates"]: (self.output/name).mkdir(parents=True,exist_ok=True)
        layouts=[]
        self.source_documents={};self.source_styles={};layout_rules={}
        for path in sorted((self.source/"layouts").glob("*.xml")):
            layout=path.name
            self.style_rules=[]
            self.current_styles={}
            before=len(self.maps)
            root=xml(path)
            body="".join(self.control(n,layout) for n in root.findall("Window"))
            self.source_documents[layout]=body;self.source_styles[layout]=dict(self.current_styles)
            layout_rules[layout]=list(self.style_rules)
            out=Path(layout).stem+".rml"
            layouts.append({"xml":layout,"rml":"layouts/"+out,"controls":len(self.maps)-before,"sha256":hashlib.sha256(path.read_bytes()).hexdigest()})
        if not layouts: raise ValueError("no original layouts found")
        for row in layouts:
            self.style_rules=list(layout_rules[row['xml']])
            (self.output/row['rml']).write_text(self.document(row['xml'],self.source_documents[row['xml']]),encoding='utf-8')
        for authored in ([] if self.stock_only else sorted((self.assets/'layouts').glob('*.rml'))):
            source_name=authored.with_suffix('.xml').name
            if source_name in self.source_documents:continue
            template=ET.parse(authored).getroot()
            if template.get('data-source-layout') not in self.source_documents:continue
            self.style_rules=[];member='layouts/'+authored.name
            (self.output/member).write_text(self.document(source_name,''),encoding='utf-8')
            layouts.append({'xml':source_name,'rml':member,'controls':0,'authored':True,'sha256':hashlib.sha256(authored.read_bytes()).hexdigest()})
        fonts=[]
        for path in sorted((self.source/"fonts").glob("*.font")):
            definition=xml(path)
            member=definition.get("Filename", definition.get("FileName", ""))
            if not member: continue
            try:
                font=self.resolve(member if "/" in member or "\\" in member else "fonts/"+member)
                if font.suffix.lower() not in {".ttf",".ttc",".otf"}:
                    self.issues.append({"kind":"bitmap_font","font":path.name,"member":member});continue
                filename=hashlib.sha256(font.read_bytes()).hexdigest()[:24]+font.suffix.lower()
                shutil.copyfile(font,self.output/"fonts"/filename)
                fonts.append({"name":definition.get("Name"),"family":"pal4-"+definition.get("Name").lower(),"file":"fonts/"+filename,"size":definition.get("Size"),"definition":path.name})
                if self.font_metrics_tool:
                    source_hash = hashlib.sha256(font.read_bytes()).hexdigest()
                    size = int(definition.attrib["Size"])
                    metrics_file = f"fonts/{source_hash[:24]}-{size}.metrics.xml"
                    target = self.output/metrics_file
                    # The executable refuses existing outputs. Work in a fresh
                    # directory, then publish validated, source-bound metadata.
                    with tempfile.TemporaryDirectory(dir=self.output/"fonts") as temporary:
                        exported = Path(temporary)/"metrics.xml"
                        subprocess.run([str(self.font_metrics_tool), str(font.resolve()), str(size), str(exported)],
                                       check=True, timeout=180, stdout=subprocess.DEVNULL,
                                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                        metrics = ET.parse(exported).getroot()
                        if metrics.tag != "SourceFontMetrics" or metrics.get("FreeType") != "2.3.1" or metrics.get("Size") != str(size):
                            raise ValueError("unexpected source font metrics output")
                        metrics.set("SourceSha256", source_hash)
                        ET.ElementTree(metrics).write(target, encoding="utf-8", xml_declaration=True)
                    fonts[-1].update(metrics_file=metrics_file, metrics_sha256=hashlib.sha256(target.read_bytes()).hexdigest())
            except FileNotFoundError:
                self.issues.append({"kind":"missing_font","font":path.name,"member":member})
        sequences=[]
        for path in sorted((self.source/"sequence_images").glob("*.seqimage")):
            definition=xml(path)
            for frame in definition.findall("ImageFrame"):
                self.sprite("set:"+frame.attrib["Imageset"]+" image:"+frame.attrib["Image"])
            (self.output/"sequences"/path.name).write_text(ET.tostring(definition,encoding="unicode"),encoding="utf-8")
            sequences.append({"name":definition.attrib["Name"],"file":"sequences/"+path.name})
        required_sequences={c["properties"]["SegImage"] for c in self.maps if c["properties"].get("SegImage")}
        for name in required_sequences-{s["name"] for s in sequences}:
            self.issues.append({"kind":"missing_sequence","name":name})
        (self.output/"pal4.rcss").write_text(STYLES,encoding="utf-8")
        stylesheets=['pal4.rcss']
        for stylesheet in sorted((self.assets/'layouts').glob('*.rcss')):
            shutil.copyfile(stylesheet,self.output/stylesheet.name);stylesheets.append(stylesheet.name)
        project_assets=self.assets
        custom_fonts=[];project_images=[]
        for path in ([] if self.stock_only else sorted((project_assets/'fonts').glob('*.ttf'))):
            member='fonts/'+path.name;shutil.copyfile(path,self.output/member)
            custom_fonts.append({'file':member,'family':path.stem,'sha256':hashlib.sha256(path.read_bytes()).hexdigest()})
        for directory in (() if self.stock_only else ('buttons','skins')):
            for path in sorted((project_assets/directory).glob('*.png')):
                # Keep editable PNG masters; both renderers use RGBA TGA.
                member=directory+'/'+path.with_suffix('.tga').name;(self.output/directory).mkdir(exist_ok=True)
                with Image.open(path) as image:image.convert('RGBA').save(self.output/member)
                project_images.append({'file':member,'sha256':hashlib.sha256((self.output/member).read_bytes()).hexdigest()})
        # Derive the missing ornament from the locally supplied original atlas;
        # never ship the original full header or replace the existing HD corner.
        for page, reference in COMPOSITE_HEADER_ORNAMENTS.items():
            sprite = self.sprites.get(reference)
            if not sprite:
                if any(row['xml'] == page+'.xml' for row in layouts):
                    raise ValueError('missing original composite header: '+reference)
                continue
            member = f'skins/page-header-ornament-{page}.tga'
            (self.output/'skins').mkdir(exist_ok=True)
            with Image.open(self.output/sprite['file'].removeprefix('../')) as source:
                reconstruct_header_ornament(source).save(self.output/member)
            project_images.append({'file':member,'sha256':hashlib.sha256((self.output/member).read_bytes()).hexdigest(),
                                   'source':reference,'reconstruction':'4x-lanczos-rgba','source_crop':[82,0,318,96]})
        menu_rows={r['name']:r for r in self.maps if r['layout']=='MainWindow.xml' and r['name'] in MAIN_MENU_FOREGROUND}
        if any(row['xml'] == 'MainWindow.xml' for row in layouts):
            logo = self.sprites.get(MAIN_MENU_LOGO)
            if logo is None:
                raise ValueError('missing original main menu logo')
            member = 'skins/main-menu-logo-hd.tga'
            path = self.output/member
            path.parent.mkdir(exist_ok=True)
            with Image.open(self.output/logo['file'].removeprefix('../')) as original:
                reconstruct_menu_logo(original).save(path)
            project_images.append({'file':member,'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),
                                   'source':MAIN_MENU_LOGO,'source_pixel_sha256':logo['pixel_sha256'],
                                   'reconstruction':'4x-premultiplied-lanczos-ink-detail'})
        if menu_rows and not self.stock_only:
            if set(menu_rows)!=set(MAIN_MENU_FOREGROUND):
                raise ValueError('incomplete original main menu foreground')
            frame=Image.new('RGBA',(800,600))
            for frame_ref,position,expected_size in MAIN_MENU_FRAME_LAYERS:
                frame_sprite=self.sprites.get(frame_ref)
                if not frame_sprite:raise ValueError('missing original menu frame '+frame_ref)
                with Image.open(self.output/frame_sprite['file'].removeprefix('../')) as im:layer=im.convert('RGBA')
                if layer.size!=expected_size:raise ValueError('unexpected menu frame dimensions '+frame_ref)
                if frame_ref=='set:biaoti0 image:1xia2':layer=layer.resize((58,43),Image.Resampling.LANCZOS)
                frame.alpha_composite(layer,position)
            for name,position in MAIN_MENU_FOREGROUND.items():
                for state in ('normal','hover','pressed','disabled'):
                    reference=menu_rows[name]['states'].get(state); sprite=self.sprites.get(reference)
                    if not sprite:raise ValueError('missing original menu button state '+name+' '+state)
                    with Image.open(self.output/sprite['file'].removeprefix('../')) as im:original_button=im.convert('RGBA')
                    # MainWindow explicitly uses the normal face for disabled.
                    face_state='normal' if state=='disabled' else state
                    with Image.open(project_assets/'buttons'/f'{face_state}.png') as im:modern_button=im.convert('RGBA')
                    member=f'skins/menu-foreground-{name}-{state}.tga'
                    menu_foreground(frame,original_button,modern_button,position).save(self.output/member)
                    project_images.append({'file':member,'sha256':hashlib.sha256((self.output/member).read_bytes()).hexdigest(),
                                           'source':[item[0] for item in MAIN_MENU_FRAME_LAYERS],
                                           'mask_source':reference,'reconstruction':'4x-lanczos-rgba'})
        (self.output/'custom-fonts.txt').write_text(''.join(row['file']+'\t'+row['family']+'\n' for row in custom_fonts),encoding='utf-8')
        project_images.extend(self.toolbar.members.values())
        manifest={"format":1,"design_size":[800,600],"layouts":layouts,"fonts":fonts,"sequences":sequences,"types":dict(self.types),"property_counts":dict(self.properties),
                  "controls":len(self.maps),"sprites":len(self.sprites),"issues":self.issues,
                  "acceptance":{"layout_conversion":True,"gameplay_integration":False,"original_visual_parity":False}}
        templates=[];template_names=set()
        for path in sorted((self.assets/'templates').glob('*.rml')):
            name=native_template_name(path)
            if name in template_names:
                raise ValueError('invalid or duplicate native RmlUi template: '+path.name)
            template_names.add(name);member='templates/'+path.name
            shutil.copyfile(path,self.output/member)
            templates.append({'name':name,'file':member,'sha256':hashlib.sha256(path.read_bytes()).hexdigest()})
        manifest['templates']=templates
        manifest['stylesheets']=stylesheets
        for row in layouts:
            row['rml_sha256']=hashlib.sha256((self.output/row['rml']).read_bytes()).hexdigest()
        manifest['layout_style_hashes_version']=1
        manifest['stylesheet_sha256']={member:hashlib.sha256((self.output/member).read_bytes()).hexdigest() for member in stylesheets}
        manifest['layout_model']='rml-responsive-v1'
        manifest['custom_fonts']=custom_fonts;manifest['project_images']=project_images
        if self.toolbar.members:manifest['toolbar_icons']={'revision':self.toolbar.definition['revision'],'glow_strength':1.0,'transition_seconds':.15,'cache':'program-composed-premultiplied-state-frames'}
        for name,value in [("manifest.json",manifest),("source-map.json",self.maps),("sprite-map.json",self.sprites)]:
            (self.output/name).write_text(json.dumps(value,ensure_ascii=False,indent=2),encoding="utf-8")
        (self.output/"catalog.txt").write_text("".join(a["xml"]+"\t"+a["rml"]+"\n" for a in layouts),encoding="utf-8")
        (self.output/"fonts.txt").write_text("".join(a["file"]+"\t"+a["family"]+"\n" for a in fonts),encoding="utf-8")
        (self.output/"font-metrics.txt").write_text("".join(a["name"]+":"+str(int(a["size"]))+"\t"+a["metrics_file"]+"\n" for a in fonts if "metrics_file" in a),encoding="utf-8")
        (self.output/"sequences.txt").write_text("".join(a["name"]+"\t"+a["file"]+"\n" for a in sequences),encoding="utf-8")
        (self.output/"sprites.txt").write_text("".join(reference+"\t"+sprite["file"].removeprefix("../")+"\n" for reference,sprite in sorted(self.sprites.items())),encoding="utf-8")
        return manifest


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--font-metrics-tool",type=Path,help="Optional standalone source-font metrics converter; never used by the game runtime")
    parser.add_argument("--stock-only",action="store_true",help="Use player-local original images, not locally installed custom PNGs or fonts")
    args=parser.parse_args()
    if args.source.resolve()==args.output.resolve(): parser.error("source and output must differ")
    manifest=Compiler(args.source,args.output,args.font_metrics_tool,stock_only=args.stock_only).compile()
    print(json.dumps({"layouts":len(manifest["layouts"]),"controls":manifest["controls"],"sprites":manifest["sprites"],"issues":len(manifest["issues"])},ensure_ascii=False))


if __name__=="__main__": main()
