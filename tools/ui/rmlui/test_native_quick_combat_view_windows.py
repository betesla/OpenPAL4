"""Check the source Quick Combat view inside an isolated actual Windows player.

This presentation component fixture does not enter Quick gameplay. Its separate
receipt must never be used as proof that the missing battle services work.
"""
import argparse
import json
from pathlib import Path, PureWindowsPath
import shutil
import xml.etree.ElementTree as ET
from PIL import Image
from test_native_settings_persistence_windows import clone, launch
from test_native_status_windows import source_rectangles
from test_native_game_windows import digest


def run(build, baseline, original, output):
    build, baseline, original, output = (Path(p).resolve() for p in (build, baseline, original, output))
    if output.exists():
        raise FileExistsError(output)
    sources = [baseline/name for name in ('config.cfg', 'pal4.set', 'gamedata/ui.cpk', 'save/0.dat', 'save/0.png')]
    source_hashes = {str(p): digest(p) for p in sources}
    layout = original/'layouts/quickCombat.xml'
    sequence = original/'sequence_images/tianhe.seqimage'
    art = {str(p): digest(p) for p in (layout, sequence)}
    definitions = {root.get('Name'): (path, root)
                   for path in (original/'imagesets').glob('*.imageset')
                   for root in (ET.parse(path).getroot(),)}

    def sprite(set_name, image_name):
        path, root = definitions[set_name]
        atlas = path.with_name(PureWindowsPath(root.get('Imagefile')).name)
        art.update({str(p): digest(p) for p in (path, atlas)})
        image = next(n for n in root if n.get('Name') == image_name)
        x, y, width, height = (int(image.get(k)) for k in ('XPos', 'YPos', 'Width', 'Height'))
        return Image.open(atlas).convert('RGBA').crop((x, y, x+width, y+height))

    frames = list(ET.parse(sequence).getroot())
    assert [f.get('Duration') for f in frames] == ['0.2', '0.2']
    animation = [sprite(f.get('Imageset'), f.get('Image')) for f in frames]
    panel = sprite('kuang0', 'xiaoyouxikuang')
    geometry = source_rectangles(layout)
    assert geometry['PanelCombat'] == [299, 172, 232, 140]
    assert geometry['tianhe1'] == [321, 196, 185, 98]
    output.mkdir(parents=True)
    case = output/'player'
    install = clone(baseline, case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    try:
        receipt = launch(case, 'quick-view')
        assert receipt['gameplay']['presentation_fixture'] and not receipt['gameplay']['actual_quick_combat']
        assert receipt['normal_shutdown_verified'] and receipt['frame_size'] == (800, 600)
        pixels = {}
        for index, source in enumerate((animation[0], animation[1], animation[0])):
            frame = Image.open(install/f'runtime/quick-view-frame{index}.png').convert('RGB')
            checked = 0
            # The XML stretches the 184-pixel source into 185 pixels. Test only
            # flat opaque neighborhoods, whose value is invariant under linear
            # sampling; do not guess a resampling rule from screenshots.
            for y in range(1, 97):
                for x in range(1, 184):
                    sx = int((x+.5)*source.width/185-.5)
                    if sx < 1 or sx >= source.width-1:
                        continue
                    colour = source.getpixel((sx, y))
                    if colour[3] != 255 or any(source.getpixel((sx+dx, y+dy)) != colour
                                              for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                        continue
                    assert frame.getpixel((321+x, 196+y)) == colour[:3], ('animation', index, x, y)
                    checked += 1
            assert checked > 100, checked
            pixels[f'animation_frame{index}'] = checked
            checked = 0
            for y in range(1, 139):
                for x in range(1, 231):
                    if 22 <= x < 207 and 24 <= y < 122:
                        continue
                    colour = panel.getpixel((x, y))
                    if colour[3] == 255:
                        assert frame.getpixel((299+x, 172+y)) == colour[:3], ('panel', index, x, y)
                        checked += 1
            assert checked > 1000
            pixels[f'panel_frame{index}'] = checked
        result = dict(status='passed', executable_sha256=receipt['executable_sha256'],
                      source_pixels_checked=pixels, source_art_hashes=art,
                      actual_quick_combat=False, all_ui_migrated=False,
                      receipt=str(case/'acceptance.json'))
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        assert source_hashes == {str(p): digest(p) for p in sources}, 'source install changed'
        assert art == {p: digest(Path(p)) for p in art}, 'source art changed'
    result['source_files_unchanged'] = True
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'original', 'output'):
        parser.add_argument('--'+name, required=True)
    run(**vars(parser.parse_args()))
