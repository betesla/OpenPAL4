"""Validate inventory presentation profiles against original DLL geometry and input."""
import hashlib
import json
from pathlib import Path
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(build, game_root, assets, output, equipment=False):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'save/0.dat', game_root/'save/0.png']
    before = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    executable = build/'Release'/('pal4_native_rmlui_equipment_view_tests.exe' if equipment else 'pal4_native_rmlui_property_tests.exe')
    oracle = build/'Release'/('pal4_native_equipment_list_oracle.exe' if equipment else 'pal4_native_property_list_oracle.exe')
    for name, command in (
        ('oracle', [str(oracle), str(game_root), str(output/'oracle')]),
        ('component', [str(executable), str(game_root), str(assets), str(output/'native')]),
    ):
        with (output/(name+'-stdout.log')).open('wb') as stdout, (output/(name+'-stderr.log')).open('wb') as stderr:
            subprocess.run(command, stdout=stdout, stderr=stderr, check=True, timeout=60,
                           creationflags=subprocess.CREATE_NO_WINDOW)
    reference = json.loads((output/'oracle/geometry.json').read_text())
    assert reference['status'] == 'passed'
    assert abs(reference['font_baseline'] - 11.171875) < .001
    assert json.loads((output/'oracle/receipt.json').read_text())['normal_ui_stop']
    assert [s['rows'] for s in reference['samples']] == [0, 1, 6, 20]
    for sample in reference['samples']:
        assert sample['area'] == ([28, 137, 2, 272] if equipment else [28, 191, 2, 274])
        assert sample['column_widths'] == ([182, 106] if equipment else [153, 122])
        assert sample['header'] == ([381, 37, 268, 22] if equipment else [379, 37, 270, 22])
        assert sample['page_size'] == (109 if equipment else 163) and sample['document_size'] == sample['rows']*27
        assert sample['row_height'] == (27 if sample['rows'] else 0)
    text_panels = json.loads((output/'oracle/text-panels.json').read_text())
    assert len(text_panels) == (6 if equipment else 4)
    for sample in text_panels:
        if equipment:
            attr = sample['control'] == 'StaticAttr1'
            assert sample['area'] == ([0, 23, 0, 67] if attr else [0, 73, 0, 287])
            height = (10409.6 if sample['long'] else 22.8281) if attr else (2382.81 if sample['long'] else 23.8281)
        else:
            assert sample['area'] == ([0, 73, 0, 287] if sample['control'] == 'PropertyProp' else [0, 99, 0, 287])
            height = 2482.81 if sample['long'] else 24.8281
        assert abs(sample['content_height'] - height) < .02
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed'
    for name in ('source_geometry', 'row_sequence_and_hover', 'category_identity', 'disabled_and_cancel',
                 'scroll_and_capture', 'rebuild_invalidates_press', 'empty_list_reset',
                 'reopen_pixel_restoration', 'normal_ui_stop'):
        assert receipt[name], name
    for name in ('source_release_order', 'cancel_raw_release', 'release_owner_replacement'):
        assert receipt[name], name
    if equipment:
        colours = json.loads((output/'oracle/list-colours.json').read_text())
        assert colours == dict(normal=[0, 0, 0, 1], disabled=[.5, .5, .5, 1])
        for name in ('equipment_badge_and_disabled_rows', 'rich_attribute_panels', 'bitmap_level', 'image_tint_pixels', 'slot_callbacks', 'source_release_order', 'cancel_raw_release', 'release_owner_replacement'):
            assert receipt[name], name
        assert not receipt['actual_gameplay_actions'] and receipt['precise_alpha_hit']
        original = json.loads((output/'oracle/precise-hit.json').read_text())
        modern = {(r['control'], r['property']): r['hits'] for r in json.loads((output/'native/precise-masks.json').read_text())}
        assert len(original) == 36 and len(modern) == 24
        for r in original:
            prop = ('olDisabledImage' if not r['enabled'] else 'olPushedImage' if r['hovering'] and r['pushed'] else 'olHighlightImage' if r['hovering'] else 'olNormalImage')
            assert modern[r['control'], prop] == r['hits'], (r['control'], r['state'], prop)
        assert (output/'oracle/precise-targets.txt').read_bytes() == (output/'native/precise-targets.txt').read_bytes()
        receipt['original_dll_alpha_samples'] = sum(len(r['hits']) for r in original)
        receipt['original_dll_target_samples'] = 6*67*67
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list(output.glob('*/*.rgba'))
    assert len(captures) == (25 if equipment else 6)
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    assert before == {str(p): digest(p) for p in sources}
    receipt.update(original_sources_unchanged=True, source_sha256=before,
                   executable_sha256=digest(executable), oracle_executable_sha256=digest(oracle),
                   original_dll_geometry=True, original_dll_text_area=True, rmlui_diagnostics_clean=True,
                   asset_directory=str(assets), asset_manifest_sha256=digest(assets/'manifest.json'))
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
