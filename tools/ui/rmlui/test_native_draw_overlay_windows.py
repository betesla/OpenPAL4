"""Opaque and faded original GPU overlay batches against the RmlUi geometry backend.

This component uses source bitmap-font metrics and the shared overlay algorithm.
It does not produce battle results or prove full pixel equivalence.
"""
import argparse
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
    flag = 'PAL4_NATIVE_DRAW_OVERLAY_VIEW_PROBE'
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
    marker = 'Native draw overlay view:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Draw overlay component did not finish; see stdout/stderr')
    component_result = next(line for line in text.splitlines() if marker in line)
    for required in ('font_metrics=60', 'GPU_pairs=24', 'zero_DLL_submission=1',
                     'no_DLL_resource_module=1', 'source_font_line_spacings=6',
                     'batch_clear=1', 'owner_cleanup=1'):
        if required not in component_result.split():
            raise RuntimeError('Missing overlay component evidence: '+required)
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    comparisons = []
    for index in range(24):
        pair = []
        for backend in ('original', 'rmlui'):
            raw = output/'install/runtime/overlay-oracle'/f'overlay-{index}-{backend}.bgra'
            pixels = raw.read_bytes()
            assert len(pixels) == 800*600*4
            image = Image.frombytes('RGBA', (800, 600), pixels, 'raw', 'BGRA')
            image.save(raw.with_suffix('.png'))
            assert Image.open(raw.with_suffix('.png')).convert('RGBA').tobytes() == image.tobytes()
            pair.append(image.convert('RGB'))
            raw.unlink()
        bounds = [image.getbbox() for image in pair]
        diff = ImageChops.difference(*pair)
        different = sum(pixel != (0, 0, 0) for pixel in diff.get_flattened_data())
        peaks = [max(high for low, high in image.getextrema()) for image in pair]
        max_error = max(channel for pixel in diff.get_flattened_data() for channel in pixel)
        comparisons.append(dict(index=index, alpha=1.0 if index < 18 else 0.5, max_rgb_channel_error=max_error,
                                original_peak_channel=peaks[0], rmlui_peak_channel=peaks[1], original_bounds=bounds[0], rmlui_bounds=bounds[1],
                                same_bounds=bounds[0] == bounds[1], different_rgb_pixels=different,
                                exact_rgb=diff.getbbox() is None))
    receipt = dict(status='passed', scope='explicit modern overlay without DLL resource module, source metrics and 24 GPU batches',
                   actual_battle=False, opaque_batches_exact_rgb=all(c['exact_rgb'] for c in comparisons[:18]),
                   overlay_resource_metadata_retired=True, source_font_line_spacings=6,
                   faded_rgb_quantization_bound=1,
                   host_receipt='acceptance.json', executable_sha256=host['executable_sha256'],
                   asset_manifest_sha256=host['asset_manifest_sha256'],
                   component_result=component_result,
                   comparisons=comparisons)
    (output/'overlays.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    # Premultiplied texture storage adds one rounding step at fractional alpha.
    # Its RGB error is bounded by one channel unit; opaque batches remain exact.
    if not all((c['same_bounds'] and c['exact_rgb']) if c['index'] < 18 else
               (c['max_rgb_channel_error'] <= 1 and c['original_peak_channel'] == c['rmlui_peak_channel']) for c in comparisons):
        receipt['status'] = 'failed'
        (output/'overlays.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
        raise RuntimeError('Original overlay RGB pixels differ; see overlays.json')
    print(json.dumps(receipt))
