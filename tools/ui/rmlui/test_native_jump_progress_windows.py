"""Source jump-mask geometry, shared frame updates and modern GPU presentation.

This is a UI component oracle; it does not prove a natural player jump.
"""
import argparse
import json
import os
from pathlib import Path
from PIL import Image
from test_native_game_windows import run

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    flag = 'PAL4_NATIVE_JUMP_PROGRESS_VIEW_PROBE'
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
    marker = 'Native jump progress view:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Jump component did not finish; see stdout/stderr')
    component = next(line for line in text.splitlines() if marker in line)
    for field in ('source_geometry=18', 'no_DLL_layout=1', 'shared_algorithm=1',
                  'frame_once=1', 'hidden_no_reopen=1', 'reopen_reset=1', 'gpu_pixels=1'):
        if field not in component.split():
            raise RuntimeError('Missing jump component evidence: '+field)
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    raw = output/'install/runtime/jump-progress.rgba'
    pixels = raw.read_bytes()
    assert len(pixels) == 800*600*4
    png = raw.with_suffix('.png')
    Image.frombytes('RGBA', (800, 600), pixels).save(png)
    capture = Image.open(png).convert('RGBA')
    assert capture.tobytes() == pixels and capture.convert('RGB').getbbox()
    raw.unlink()
    receipt = dict(status='passed', scope='source mask geometry, shared frame algorithm, modern GPU and document lifecycle',
                   actual_jump=False, framebuffer='install/runtime/jump-progress.png', component_result=component, host_receipt='acceptance.json',
                   executable_sha256=host['executable_sha256'], asset_manifest_sha256=host['asset_manifest_sha256'])
    (output/'jump-progress.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
