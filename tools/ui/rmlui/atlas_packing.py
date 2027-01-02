"""Lossless packing for native RmlUi sprites. Coordinates start at the top left."""

import math
import re
from pathlib import PurePosixPath

from PIL import Image


_PAD = 2


def _layout(entries, width, height, vertical=None):
    # Prefer the closest-fitting short side. Keep free rectangles disjoint
    # by extending the cut along the larger of the two remaining dimensions.
    pages = []
    for name, w, h in entries:
        for free, placed in pages:
            best = min(((min(W-w, H-h), max(W-w, H-h), i)
                        for i, (_, _, W, H) in enumerate(free) if W >= w and H >= h),
                       default=None)
            if best is not None:
                x, y, W, H = free.pop(best[2])
                break
        else:
            free, placed = [], []
            pages.append((free, placed))
            x = y = 0
            W, H = width, height
        placed.append((name, x, y, w, h))
        cut_vertical = W-w > H-h if vertical is None else vertical
        if W > w:
            free.append((x+w, y, W-w, H if cut_vertical else h))
        if H > h:
            free.append((x, y+h, w if cut_vertical else W, H-h))
    return [(max(x+w for _, x, _, w, _ in placed),
             max(y+h for _, _, y, _, h in placed), placed) for _, placed in pages]


def _pack(entries, limit):
    # Long rails and square buttons benefit from different orders. Compare
    # layouts before decoding pixels or allocating any sheets.
    orders = (lambda e: max(e[1], e[2]), lambda e: e[1]*e[2], lambda e: e[2])
    layouts = (_layout(sorted(entries, key=order, reverse=True), limit, limit) for order in orders)
    pages = min(layouts, key=lambda layout: (len(layout), sum(w*h for w, h, _ in layout)))
    if not pages or len(pages[-1][2]) == 1:
        return pages
    # Compact the last page into rows or columns. Try several strip lengths
    # since almost equal widths can fit very different numbers of sprites.
    # Bound the search for large groups (each pass scans the free list).
    tail = [(name, w, h) for name, _, _, w, h in pages[-1][2]]
    area = sum(w*h for _, w, h in tail)
    trials = max(2, min(24, 5000 // len(tail)))
    for vertical in (False, True):
        along, across = (2, 1) if vertical else (1, 2)
        ordered = sorted(tail, key=lambda e: (e[across], e[along]), reverse=True)
        minimum = max(math.ceil(area/limit), max(e[along] for e in tail))
        steps = min(trials-1, limit-minimum)
        for i in range(steps+1):
            length = minimum + round((limit-minimum)*i/max(1, steps))
            width, height = (limit, length) if vertical else (length, limit)
            candidate = _layout(ordered, width, height, vertical)
            if len(candidate) == 1:
                w, h, _ = candidate[0]
                if w*h < pages[-1][0]*pages[-1][1]:
                    pages[-1] = candidate[0]
    return pages


def _paste(page, image, x, y):
    # Use unmasked copies throughout: even a fully transparent texel's
    # colour must survive. Copy the side strips before extending the rows
    # so that all four corners are clamped too.
    w, h = image.size
    p = _PAD
    page.paste(image, (x+p, y+p))
    for col, dest in ((0, x), (w-1, x+p+w)):
        strip = image.crop((col, 0, col+1, h))
        page.paste(strip.resize((p, h), Image.Resampling.NEAREST), (dest, y+p))
    for row, dest in ((y+p, y), (y+p+h-1, y+p+h)):
        strip = page.crop((x, row, x+w+2*p, row+1))
        page.paste(strip.resize((w+2*p, p), Image.Resampling.NEAREST), (x, dest))


def _area(pages):
    return sum(width * height for width, height, _ in pages)


def _preferred_pages(entries, preferred, maximum):
    # Keep unusually large sprites alone: they need one large texture either
    # way, and must not force unrelated small sprites into that allocation.
    regular = [entry for entry in entries if max(entry[1:]) <= preferred]
    large = [entry for entry in entries if max(entry[1:]) > preferred]
    pages = _pack(regular, preferred)
    pages.extend((width, height, [(name, 0, 0, width, height)])
                 for name, width, height in large)

    # Smaller pages reduce peak texture allocation, but a pathological set of
    # skinny sprites can waste much more space when split. Keep the legacy
    # layout if the preferred layout adds over ten percent total texture area.
    legacy = _pack(entries, maximum)
    page_limit = max(len(legacy) + 1, math.ceil(len(legacy) * 1.25))
    # Never trade a bounded allocation for a 64 MiB page just to save a few
    # binds. Long, narrow pages can still fit the same RGBA byte budget.
    if (all(w*h <= preferred*preferred for w, h, _ in legacy) and
            (_area(pages) > _area(legacy) * 1.10 or len(pages) > page_limit)):
        return legacy
    return pages


def pack_images(source, destination, groups, max_size=4096, preferred_size=2048):
    """Return {source path: (atlas path, x, y, width, height)} excluding padding."""
    if not isinstance(max_size, int) or not 2*_PAD < max_size <= 65535:
        raise ValueError(f'Invalid TGA atlas limit: {max_size}')
    if not isinstance(preferred_size, int) or preferred_size <= 2*_PAD:
        raise ValueError(f'Invalid preferred TGA atlas limit: {preferred_size}')
    preferred_size = min(preferred_size, max_size)
    if len({name.lower() for name in groups}) != len(groups):
        raise ValueError('Atlas group filenames collide on case-insensitive filesystems')
    result = {}
    (destination / 'atlases').mkdir(parents=True, exist_ok=True)
    for group in sorted(groups):
        if not re.fullmatch(r'[a-zA-Z0-9_-]+', group):
            raise ValueError(f'Invalid atlas group: {group}')
        entries = []
        for name in sorted(set(groups[group])):
            path = PurePosixPath(name)
            if (path.is_absolute() or '..' in path.parts or ':' in name or '\\' in name
                    or path.as_posix() != name or path.suffix.lower() != '.tga'):
                raise ValueError(f'Invalid atlas source: {name}')
            if name in result:
                raise ValueError(f'Sprite assigned to multiple groups: {name}')
            with Image.open(source / name) as image:
                w, h = image.size
            if max(w, h) + 2*_PAD > max_size:
                raise ValueError(f'{name} ({w}x{h}) exceeds {max_size}px including padding')
            entries.append((name, w+2*_PAD, h+2*_PAD))
        pages = _preferred_pages(entries, preferred_size, max_size)
        for index, (width, height, placed) in enumerate(pages):
            member = f'atlases/{group}-{index}.tga'
            with Image.new('RGBA', (width, height)) as atlas:
                for name, x, y, w, h in placed:
                    with Image.open(source / name) as image:
                        _paste(atlas, image.convert('RGBA'), x, y)
                    result[name] = (member, x+_PAD, y+_PAD, w-2*_PAD, h-2*_PAD)
                atlas.save(destination / member)
    return result
