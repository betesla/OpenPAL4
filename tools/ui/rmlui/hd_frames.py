"""2.0.7 frame bindings. Use the project's widgets, never import a kit layout."""
from collections import defaultdict
import hashlib
from io import BytesIO
import json
from xml.etree import ElementTree as ET

from PIL import Image

from deploy_runtime_assets import digest
from hd_live_art import kit_key


# Two gallery views share one skin. Our extra information page uses the same
# plain plaque as Load, with its own independent heading.
THEMES = {'MainWindow': 1, 'loadWindow': 2, 'moviePreviewWindow': 3, 'CastWindow': 4,
          'IntroductionWindow': 5, 'PalTestWindow': 6, 'picturePreviewWindow': 8,
          'PictureViewWindow': 8, 'olInfo': 2}
SHEETS = {1:'Abiaoti40', 2:'AloadWindow', 3:'AmoviePreviewWindow', 4:'ACastWindow',
          5:'AlntroductionWindow', 6:'APalTestWindow', 8:'ApicturePreviewWindow'}
EDGES = {'L':'left:0;top:0;width:25dp;height:100%;',
         'R':'right:0;top:0;width:25dp;height:100%;',
         'T':'left:0;top:0;width:100%;height:8.889dp;',
         'B':'left:0;bottom:0;width:100%;height:8.889dp;'}
OLD = 'zuoshang shang shangzhong youshang youzhong youxia youxia1 xia xia2 zuoxia zuozhong'.split()


def widget(doc, name):
    node = doc.find(".//*[@data-name='"+name+"']")
    if node is None:
        raise ValueError('missing frame widget: '+name)
    return node


def own_image(node):
    owned = node.get('data-layout-owned', '').split()
    if 'image' not in owned:
        node.set('data-layout-owned', ' '.join(owned+['image']))


def retire(node):
    # Keep the control itself (including nested close buttons, tabs and text).
    own_image(node)
    for child in list(node):
        if child.tag == 'img' or child.get('class') == 'frame':
            node.remove(child)
        elif child.get('class', '').startswith('page-header-'):
            for image in child.findall('img'):
                child.remove(image)


def layer(parent, style='left:0;top:0;width:100%;height:100%;'):
    node = ET.Element('div', {'class':'hd-frame', 'style':'position:absolute;pointer-events:none;'+style})
    parent.insert(0, node)
    return node


def piece(parent, src, style):
    # Non-replaced wrappers allow auto width between two anchored ends.
    box = ET.SubElement(parent, 'div', style='position:absolute;pointer-events:none;'+style)
    ET.SubElement(box, 'img', src=src, style='position:absolute;pointer-events:none;'
                  'left:0;top:0;width:100%;height:100%;')


def theme(doc, number, use):
    parent = widget(doc, 'di' if doc.find(".//*[@data-name='di']") is not None else 'Root')
    for node in list(parent):
        name = node.get('data-name')
        if name in OLD and not (number == 1 and name == 'youxia'):
            retire(node)
    frame = layer(parent)
    # dp sizes in the kit's 600-high design space, not 16:9 percentages.
    sizes = {'TL':(82,107), 'TR':(400,106), 'BL':(72,105), 'BR':(85,174)}
    if number == 1:
        sizes = {'TL':(72,106), 'TR':(309,371), 'BL':(332,292), 'BR':(96,83)}
    elif number == 4:
        sizes['TL'] = (400,107)
    elif number in (5,6):
        sizes.update(TL=(640,108), TR=(386 if number == 5 else 387,106), BL=(72,106))
    elif number == 3:
        sizes['TR'] = (400,104)
    elif number == 8:
        sizes['TL'] = (82,106)
    for part in [*EDGES, *sizes]:
        sheet = SHEETS[1 if part in ('L','R') else number]
        key = f'{sheet}|Sample{number:02}{part}'
        if part in EDGES:
            style = EDGES[part]
        else:
            w, h = sizes[part]
            style = ('top:0;' if part[0]=='T' else 'bottom:0;') + ('left:0;' if part[1]=='L' else 'right:0;')
            style += f'width:{w}dp;height:{h}dp;'
            if part == 'TL' and number in (5,6):
                style += 'max-width:60%;'
        piece(frame, use(key, 'outer-'+part), style)


def movie(doc, use):
    parent = widget(doc, 'di')
    for name in ('shang','zuo','you','xia'):
        retire(widget(parent, name))
    frame = layer(parent)
    # The movie surface stays transparent. Preserve the asymmetric bottom-right
    # transport ornament; do not stretch the X or the stepped corners.
    key = 'AMoviePlayWindow|AMoviePlayWindow'
    for side, y, anchor, cap in [('top',0,'top:0;',72), ('bottom',972,'bottom:0;',576)]:
        for x, end, style in [(0,72,'left:0;width:40dp;'),
                              (72,1920-cap,f'left:40dp;right:{cap/1.8:g}dp;'),
                              (1920-cap,1920,f'right:0;width:{cap/1.8:g}dp;')]:
            piece(frame, use(key, side+str(x), (x,y,end,y+108)), anchor+'height:60dp;'+style)
    for side, x in [('left',0),('right',1848)]:
        piece(frame, use(key, side, (x,108,x+72,972)), f'{side}:0;width:40dp;top:60dp;bottom:60dp;')


def band(parent, use, sheet, height, anchor, left, right, width='100%'):
    frame = layer(parent, f'left:0;{anchor}:0;width:{width};height:{height}dp;')
    # The 1921-pixel canvas includes the last edge pixel.
    for x, end, style in [(0,left,f'left:0;width:{left/1.8:g}dp;'),
                          (left,1921-right,f'left:{left/1.8:g}dp;right:{right/1.8:g}dp;'),
                          (1921-right,1921,f'right:0;width:{right/1.8:g}dp;')]:
        piece(frame, use(sheet+'|'+sheet, anchor+str(x), (x,0,end,round(height*1.8))),
              'top:0;height:100%;'+style)


def ending(doc, use):
    # The 102dp rank widget appears *after* the victory banner. Its decoration
    # follows its visibility/animation but spans the viewport, not the widget.
    rank = widget(doc, 'PanelScoreLv')
    retire(rank)
    band(rank, use, 'ACombatEndingWindow', 125, 'top', 360, 54, '100vw')
    mark = widget(doc, 'PanelScoreMark')
    mark.set('style', mark.get('style','')+'z-index:1;')
    for name in ('zuo','PanelProp'):
        panel = widget(doc, name)
        retire(panel)
        frame = layer(panel)
        for part, style in {2:'top:0;height:17dp;', 9:'top:17dp;bottom:17dp;', 6:'bottom:0;height:17dp;'}.items():
            piece(frame, use('ACombatEndingWindow|rewardBand'+str(part), name), 'left:0;width:100%;'+style)


# Bind only these reviewed, non-lettered additions by existing source face,
# scoped to the original page. Do not repoint shared dynamic URI aliases.
def aliases(page):
    result = {}

    def bind(source, dest, names):
        for name in names.split():
            result[source+'|'+name] = dest+name

    if page in ('loadWindow','savewindow','SystemSetting'):
        bind('kuang0','biaoti20|loadHD_', 'kuang13')
        bind('kuang20','biaoti20|loadHD_', 'kuang12')
        bind('gy0','biaoti20|loadHD_', 'huawen2 tiao1 tiao2')
        bind('jingquedianji0','biaoti20|loadHD_', 'anniuqun anniuqun2 anniuqun3 huali')
        result['kuang0|kuang11'] = 'zi0|sysHD_kuang11' if page=='SystemSetting' else 'biaoti20|loadHD_kuang11'
    if page in ('CastWindow','IntroductionWindow','TutorialWindow','xinshoujiaoxue'):
        bind('biaoti0','biaoti20|readHD_', '3kuangshang 5kuangxia 5kuangzhong xiaoanniu xiaoanniu2 xiaoanniu3')
    if page == 'PictureViewWindow':
        bind('biaoti30','biaoti0|galleryHD_', '7shang 7xia')
        bind('biaoti20','biaoti0|galleryHD_', '7anniukuang')
    if page in ('PalTestWindow','SelectDialog','HelpWindow'):
        bind('gy0','biaoti20|quizHD_', 'xuanzhekuang xuanzhekuang3')
    if page in ('frameToolbar','gameInfo','savewindow'):
        bind('gy0','zi0|saveHD_', 'sihangyouzhongtiao zuoshangsihang youxiaanniub')
    if page in ('RoleSelectorWindow','HelpWindow'):
        bind('jingquedianji0','gy0|commonHD_', 'chaanniu')
    if page == 'JumpHintWindow':
        bind('zhujiemian0','gy0|commonHD_', 'tiaoyuekuang tiaoyuehongtiao')
    if page in ('TradeWindow','sysToolBar','SmithWindow'):
        result['gy0|ditiao'] = 'ASmithWindow|ASmithWindow'
    if page == 'gameInfo':
        bind('zhujiemian0','jingquedianji0|saveHD_', 'bangzhuanniu1 bangzhuanniu2 bangzhuanniu3')
    if page == 'TradeWindow':
        result['maimai0|xia'] = 'AMaimai0di|AMaimai0di'
    return result


def replace_faces(doc, page, source, use):
    mapping = aliases(page)
    frames = {('minimap','ImgMinimap'):'aitherHudMinimapFrame',
              ('CombatMainWindow','PanelMonsterInfo'):'aitherBattleTip',
              ('hintWindow','ImgFrame'):'aitherSceneHint'}
    for control in doc.iter():
        name = control.get('data-name')
        if not name:
            continue
        prefix = frames.get((page,name))
        images = control.findall('img') + control.findall("div[@class='frame']/img")
        for image in images:
            old = source.get(image.get('src'), '')
            key = mapping.get(old)
            if prefix and old.startswith(('duihuakuang0|guaiwuxuantingkuan','zhujiemian0|zyixiakuang')):
                key = 'duihuakuang0|'+prefix+old[-1]
            if name.lower() == 'btnclose' and old.startswith('gy0|youxiaanniu') and old[-1] in '123':
                key = 'duihuakuang0|hdClose'+old[-1]
            crop = None
            if key == 'ASmithWindow|ASmithWindow':
                # Our responsive box already reserves room for the corner.
                # Do not reserve it twice with the transparent tail of the strip.
                crop = (0,0,3563,72)
            if page == 'PictureViewWindow' and old in ('biaoti30|7zuo','biaoti30|7you'):
                # The kit blanked the gallery rails. Reuse the matching straight
                # movie rails inside the existing narrow 9/10dp boxes.
                key = 'AMoviePlayWindow|AMoviePlayWindow'
                x = 0 if old.endswith('zuo') else 1901
                crop = (x,108,x+19,972)
            if key:
                image.set('src', use(key, name, crop))
                if not prefix or 'normal' in image.get('class','').split():
                    own_image(control)


def bind_frames(stage, manifest, writer, archive, kit):
    root, refs, rows = kit
    source = {s['file']:kit_key(k) for k,s in json.loads((stage/'sprite-map.json').read_bytes()).items()}
    bindings, pending = defaultdict(set), defaultdict(dict)
    for layout in manifest['layouts']:
        page = layout['xml'].removesuffix('.xml')
        path = stage/layout['rml']
        doc = ET.parse(path).getroot()
        changed = False

        def use(key, name, crop=None):
            nonlocal changed
            changed = True
            atlas, box, placeholder = rows[key]
            if placeholder:
                raise ValueError('empty frame definition: '+key)
            suffix = '' if crop is None else '-'+'-'.join(map(str,crop))
            file = 'skins/hd-'+key.replace('|','-')+suffix+'.tga'
            bindings[key].add(page+':'+name)
            if page == 'MainWindow':
                writer.priority[file] = 'menu-start'
            pending[atlas][file] = (key,box,crop)
            return '../'+file

        if page in THEMES:
            theme(doc, THEMES[page], use)
        if page == 'MoviePlayWindow':
            movie(doc, use)
        if page == 'CombatEndingWindow':
            ending(doc, use)
        if page == 'SystemSetting':
            sidebar = widget(doc, 'cucunyouxi')
            retire(sidebar)
            piece(layer(sidebar), use('zi0|sysHD_you', 'cucunyouxi'),
                  'left:0;top:0;width:70dp;height:252dp;')
        if page == 'CombatRoleState':
            panel = widget(doc, 'PanelRoleState')
            retire(panel)
            band(panel, use, 'ACombatRoleState', 51, 'bottom', 108, 108)
        replace_faces(doc, page, source, use)
        if changed:
            ET.ElementTree(doc).write(path, encoding='utf-8')
            layout['rml_sha256'] = digest(path)

    # Decode one source sheet at a time, then pack together by usage. The six
    # translated plaques must come from the blank faces, not reference images.
    groups = defaultdict(list)
    for atlas, items in sorted(pending.items()):
        with Image.open(BytesIO(archive.read(root+'08 无字图集/ui/'+atlas))) as raw:
            sheet = raw.convert('RGBA')
        for file, (key, (x,y,w,h), crop) in items.items():
            if min(x,y)<0 or min(w,h)<=0 or x+w>sheet.width or y+h>sheet.height:
                raise ValueError('invalid frame rectangle: '+key)
            if key in refs:
                with Image.open(BytesIO(archive.read(root+refs[key]['file']))) as raw:
                    image = raw.convert('RGBA')
                if image.size != (w,h):
                    raise ValueError('blank plaque size mismatch: '+key)
            else:
                image = sheet.crop((x,y,x+w,y+h))
            if crop:
                if crop[0]<0 or crop[1]<0 or crop[2]>w or crop[3]>h:
                    raise ValueError('frame split outside source: '+key)
                image = image.crop(crop)
            if not image.getbbox():
                raise ValueError('transparent frame: '+key)
            group = ('headers' if '|Sample' in key else 'bands' if key.startswith('A') else
                     'hud' if key.startswith(('duihuakuang0|aither', 'gy0|commonHD_', 'zi0|saveHD_'))
                     else 'controls')
            groups[group].append((image, [(file,image.size)]))
            manifest['project_images'].append(dict(file=file, source=key,
                pixel_sha256=hashlib.sha256(image.tobytes()).hexdigest()))
    for name, entries in groups.items():
        writer.group('frame-'+name, entries)
    return {k:sorted(v) for k,v in sorted(bindings.items())}
