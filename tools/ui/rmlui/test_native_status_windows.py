"""Verify actual giEnableSTS, ordinary Windows input and original player effects.

Starts from a private real archive. SDK entry is an explicit bounded fixture;
ordinary input and original native timers determine all window results.
"""
import argparse
import json
from pathlib import Path, PureWindowsPath
import shutil
import re
import struct
import xml.etree.ElementTree as ET
from PIL import Image
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest, configure_window, enable_dialogue_voice
from native_capture import parse_size


def source_rectangles(path):
    result = {}
    def visit(node, parent):
        properties = {p.get('Name'): p.get('Value') for p in node.findall('Property')}
        numbers = [float(n) for n in re.findall(r'[-+]?(?:\d*\.)?\d+', properties['UnifiedAreaRect'])]
        assert len(numbers) == 8
        x, y, width, height = parent
        left, top, right, bottom = [numbers[i]*(width if i%4 == 0 else height)+numbers[i+1] for i in range(0, 8, 2)]
        rectangle = [x+left, y+top, right-left, bottom-top]
        result[node.get('Name')] = rectangle
        for child in node.findall('Window'):
            visit(child, rectangle)
    visit(ET.parse(path).getroot().find('Window'), [0, 0, 800, 600])
    return result


def check_source_pixel(frame, sprite, x, y, source_x, source_y, size):
    if size == (800,600):
        assert frame.getpixel((source_x,source_y)) == sprite.getpixel((x,y))[:3]
        return True
    # The wide renderer filters scaled textures. Bound each sampled channel by
    # the opaque neighbouring source texels; keep exact comparison at 800x600.
    scale=min(size[0]/800,size[1]/600)
    origin=((size[0]-800*scale)/2,(size[1]-600*scale)/2)
    px=int(origin[0]+(source_x+.5)*scale);py=int(origin[1]+(source_y+.5)*scale)
    nearby=[sprite.getpixel((sx,sy)) for sy in range(max(0,y-1),min(sprite.height,y+2))
            for sx in range(max(0,x-1),min(sprite.width,x+2))]
    if any(pixel[3]!=255 for pixel in nearby):return False
    actual=frame.getpixel((px,py))
    assert all(min(pixel[c] for pixel in nearby)-2<=actual[c]<=max(pixel[c] for pixel in nearby)+2 for c in range(3)),(source_x,source_y,actual)
    return True


def verify_captured_art(install, original, image_set, atlas_path, size):
    frame = Image.open(install/'runtime/status-click-half.png').convert('RGB')
    atlas = Image.open(atlas_path).convert('RGBA')
    rectangles = source_rectangles(original/'layouts/ClickGameWindow.xml')
    bar = rectangles['ImgBar']
    decoration = rectangles['huawen34']
    button = rectangles['kuaisuanniu']
    assert bar == [266, 528, 266, 20]
    def sprite(name):
        image = next(n for n in image_set[1] if n.get('Name') == name)
        x, y, width, height = (int(image.get(k)) for k in ('XPos', 'YPos', 'Width', 'Height'))
        return atlas.crop((x, y, x+width, y+height))
    ornament = sprite('kuaisuanjian')
    margin=0 if size==(800,600) else 1
    pixels_checked = {}
    for name, start, end in (('nenliangtiao', 0, 131), ('nenliangditiao', 135, 266)):
        pixels = sprite(name)
        assert pixels.size == (266, 20)
        checked = 0
        for py in range(1, 19):
            for px in range(start, end):
                screen_x, screen_y = int(bar[0])+px, int(bar[1])+py
                if button[0]-margin <= screen_x < button[0]+button[2]+margin and button[1]-margin <= screen_y < button[1]+button[3]+margin:
                    continue
                ox, oy = screen_x-int(decoration[0]), screen_y-int(decoration[1])
                if any(ornament.getpixel((x,y))[3] for y in range(max(0,oy-margin),min(ornament.height,oy+margin+1))
                       for x in range(max(0,ox-margin),min(ornament.width,ox+margin+1))):
                    continue
                if pixels.getpixel((px, py))[3] == 255:
                    if check_source_pixel(frame,pixels,px,py,screen_x,screen_y,size) is False:continue
                    checked += 1
        assert checked > 500, (name, checked)
        pixels_checked[name] = checked
    repeat = Image.open(install/'runtime/status-repeat-success.png').convert('RGB')
    repeat_geometry = source_rectangles(original/'layouts/RepeatGameWindow.xml')['kuaisuanjian']
    assert repeat_geometry == [245, 497, 310, 34]
    background = sprite('guaiwuzhuizong')
    assert background.size == (310, 34)
    checked = 0
    for y in range(3, 31):
        for x in range(3, 307):
            if 110 <= x <= 185:  # Source success interval and pointer extent, with sampling margin.
                continue
            if background.getpixel((x, y))[3] == 255:
                if check_source_pixel(repeat,background,x,y,245+x,497+y,size) is False:continue
                checked += 1
    assert checked > 1000
    pixels_checked['repeat_background'] = checked
    return pixels_checked


def run(build, baseline, original, output, size=(800,600)):
    build, baseline, original, output = (Path(p).resolve() for p in (build, baseline, original, output))
    if output.exists():
        raise FileExistsError(output)
    sources = [baseline/name for name in ('config.cfg', 'pal4.set', 'gamedata/ui.cpk', 'save/0.dat', 'save/0.png')]
    hashes = {str(p): digest(p) for p in sources}
    image_set = next((p, r) for p in (original/'imagesets').glob('*.imageset')
                     if (r := ET.parse(p).getroot()).get('Name') == 'youshang0')
    atlas_path = image_set[0].with_name(PureWindowsPath(image_set[1].get('Imagefile')).name)
    art_sources = [original/'layouts/ClickGameWindow.xml', original/'layouts/RepeatGameWindow.xml', image_set[0], atlas_path]
    art_hashes = {str(p): digest(p) for p in art_sources}
    output.mkdir(parents=True)
    case = output/'player'
    install = clone(baseline, case)
    config,_=configure_window((install/'config.cfg').read_bytes(),modern=True,size=size)
    (install/'config.cfg').write_bytes(config)
    settings=bytearray((install/'pal4.set').read_bytes())
    _,voice=enable_dialogue_voice(settings)
    struct.pack_into('<ff',settings,voice['offset']+1,0.0,0.0)
    (install/'pal4.set').write_bytes(settings)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    try:
        receipt = launch(case, 'status')
        game = receipt['gameplay']
        assert game['scope'] == 'actual SDK player status windows with original gameplay services'
        assert game['sdk_opens'] == 7 and game['click_inputs'] == 36 and game['repeat_success_modes'] == 2
        for flag in ('keyboard_release_verified', 'keyboard_reopen_verified', 'keyboard_cancel_verified', 'pointer_cancel_verified', 'repeat_damage_verified',
                     'repeat_movement_timeout_verified', 'click_timeout_verified', 'bounded_sdk_fixture'):
            assert game[flag], flag
        assert not game['natural_story_entry'] and receipt['normal_shutdown_verified']
        assert receipt['frame_size'] == size
        pixels_checked = verify_captured_art(install, original, image_set, atlas_path, size)
        result = dict(status='passed', viewport_size=list(size), pixel_comparison='exact' if size==(800,600) else 'opaque_source_neighbourhood_bounds',gameplay=game, executable_sha256=receipt['executable_sha256'],
                      receipt=str(case/'acceptance.json'), source_pixels_checked=pixels_checked,
                      source_art_hashes=art_hashes, all_ui_migrated=False)
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        assert hashes == {str(p): digest(p) for p in sources}, 'source files changed'
        assert art_hashes == {str(p): digest(p) for p in art_sources}, 'source art changed'
    result['source_files_unchanged'] = True
    result['source_hashes'] = hashes
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'original', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--size',type=parse_size,default=(800,600))
    args = parser.parse_args()
    run(args.build, args.baseline, args.original, args.output,args.size)
