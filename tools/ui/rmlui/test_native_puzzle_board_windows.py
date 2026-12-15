"""Compare all18 source puzzle boards and rule consumers with the modern draw port.

This does not open PuzzleWindow or prove a real minigame/script result.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
from PIL import Image, ImageChops
from test_native_game_windows import run

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    flag = 'PAL4_NATIVE_PUZZLE_BOARD_VIEW_PROBE'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=1)
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    text = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    marker = 'Native puzzle board view:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Puzzle board component did not finish; see stdout/stderr')
    component = next(line for line in text.splitlines() if marker in line)
    for field in ('layouts=18', 'GPU_pairs=18', 'rule_steps=72', 'no_DLL_resource_module=1',
                  'no_DLL_submission=1', 'temporary_cleanup=1', 'actual_window=0'):
        if field not in component.split():
            raise RuntimeError('Missing puzzle board evidence: '+field)
    atlas = output/'install/runtime/puzzle-board-oracle/source-atlas.png'
    alpha = Image.open(atlas).convert('RGBA').getchannel('A').histogram()
    fractional_alpha_pixels = sum(alpha[1:255])
    assert fractional_alpha_pixels > 0, 'Expected source translucent puzzle edges'
    comparisons = []
    for index in range(18):
        pair = []
        for backend in ('original', 'rmlui'):
            raw = output/'install/runtime/puzzle-board-oracle'/f'{index}-{backend}.rgba'
            pixels = raw.read_bytes()
            assert len(pixels) == 800*600*4
            im = Image.frombytes('RGBA', (800, 600), pixels)
            im.save(raw.with_suffix('.png'))
            assert Image.open(raw.with_suffix('.png')).convert('RGBA').tobytes() == pixels
            pair.append(im.convert('RGB'))
            raw.unlink()
        diff = ImageChops.difference(*pair)
        comparisons.append(dict(layout=index, exact_rgb=diff.getbbox() is None,
                                original_bounds=pair[0].getbbox(), rmlui_bounds=pair[1].getbbox(),
                                max_channel_error=max(high for low, high in diff.getextrema()),
                                original_peak=max(high for low, high in pair[0].getextrema()),
                                rmlui_peak=max(high for low, high in pair[1].getextrema())))
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    # ReadOriginalImage stores (channel*alpha+127)/255 before the GPU
    # blend. Original DLL blends straight RGBA. Fractional source edges can
    # therefore differ by one channel unit; geometry/peaks must still agree.
    passed = all(c['original_bounds'] and c['original_bounds'] == c['rmlui_bounds']
                 and c['max_channel_error'] <= 1 and c['original_peak'] == c['rmlui_peak']
                 for c in comparisons)
    receipt = dict(status='passed' if passed else 'failed', actual_window=False, actual_minigame=False,
                   scope='18 source board layouts, shared rule/state comparisons and GPU pairs',
                   component_result=component, source_atlas_sha256=hashlib.sha256(atlas.read_bytes()).hexdigest(),
                   source_fractional_alpha_pixels=fractional_alpha_pixels, rgb_quantization_bound=1,
                   comparisons=comparisons, executable_sha256=host['executable_sha256'],
                   asset_manifest_sha256=host['asset_manifest_sha256'])
    (output/'puzzle-boards.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    if not passed:
        raise RuntimeError('Puzzle board RGB differs; see puzzle-boards.json and captures')
    print(json.dumps(receipt))
