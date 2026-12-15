"""Composite generated lettering repairs without replacing the original artwork.

The reviewed native-size mask is authoritative. Rectangles only group local
paper-color matching; they never authorize changing pixels outside that mask.
This is an offline asset tool, not a runtime resource replacement mechanism.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image


def compose(source, generated, mask, rectangles):
    original = np.asarray(source.convert('RGBA'))
    if mask.size != source.size:
        raise ValueError('edit mask must have the original native dimensions')
    weight = np.asarray(mask.convert('L'), dtype=float)/255
    if not np.any(weight):
        raise ValueError('empty edit mask')
    repair = np.asarray(generated.convert('RGB').resize(source.size, Image.Resampling.LANCZOS), dtype=float)
    result = original.copy()
    covered = np.zeros(weight.shape, dtype=bool)
    for box in rectangles:
        if (len(box) != 4 or any(type(value) is not int for value in box)
                or not (0 <= box[0] < box[2] <= source.width and 0 <= box[1] < box[3] <= source.height)):
            raise ValueError('invalid repair rectangle')
        x0, y0, x1, y1 = box
        if np.any(covered[y0:y1, x0:x1]):
            raise ValueError('repair rectangles must not overlap')
        covered[y0:y1, x0:x1] = True
        old = original[y0:y1, x0:x1, :3].astype(float)
        new = repair[y0:y1, x0:x1].copy()
        ring = np.zeros(old.shape[:2], dtype=bool)
        ring[[0, -1], :] = True
        ring[:, [0, -1]] = True
        # Artwork and ink must not bias the paper-color estimate.
        ring &= (old.min(axis=2) > 175) & (new.min(axis=2) > 175)
        if np.any(ring):
            new += np.median(old[ring]-new[ring], axis=0)
        alpha = weight[y0:y1, x0:x1, None]
        result[y0:y1, x0:x1, :3] = np.clip(old*(1-alpha)+new*alpha, 0, 255).round().astype(np.uint8)
    if np.any((weight > 0) & ~covered):
        raise ValueError('edit mask extends outside the reviewed rectangles')
    if not np.array_equal(result[:, :, 3], original[:, :, 3]):
        raise RuntimeError('original alpha changed')
    if not np.array_equal(result[weight == 0], original[weight == 0]):
        raise RuntimeError('pixels outside the edit mask changed')
    return Image.fromarray(result), int(np.count_nonzero(np.any(result != original, axis=2)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'generated', 'mask', 'rectangles', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--prompt', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError('save a new candidate instead of overwriting a reviewed image')
    with Image.open(args.source) as source, Image.open(args.generated) as generated, Image.open(args.mask) as mask:
        image, changed = compose(source, generated, mask, json.loads(args.rectangles.read_text(encoding='utf-8')))
        sizes = dict(original=list(source.size), generated=list(generated.size))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    image.save(args.output)
    digest = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
    provenance = dict(candidate_only=True, method='masked local paper-color match and RGB composition',
        source=dict(path=str(args.source.resolve()), sha256=digest(args.source)),
        generated=dict(path=str(args.generated.resolve()), sha256=digest(args.generated)),
        mask=dict(path=str(args.mask.resolve()), sha256=digest(args.mask)),
        prompt=dict(path=str(args.prompt.resolve()), sha256=digest(args.prompt)),
        output_sha256=digest(args.output), dimensions=sizes, changed_pixels=changed,
        outside_mask_rgba_equal=True, original_alpha_equal=True)
    args.output.with_suffix('.provenance.json').write_text(json.dumps(provenance, indent=2), encoding='utf-8')
    print(json.dumps(dict(output=str(args.output), changed_pixels=changed, outside_mask_rgba_equal=True)))
