"""Deterministic, unrotated RGBA pages for both RmlUi renderers."""
from collections import defaultdict
import hashlib
from PIL import Image


def extrude(page, image, x, y):
    """A one-texel clamp border for bilinear filtering, including corners."""
    w, h = image.size
    page.paste(image, (x, y))
    page.paste(image.crop((0, 0, w, 1)), (x, y-1))
    page.paste(image.crop((0, h-1, w, h)), (x, y+h))
    page.paste(page.crop((x, y-1, x+1, y+h+1)), (x-1, y-1))
    page.paste(page.crop((x+w-1, y-1, x+w, y+h+1)), (x+w, y-1))


def skyline(images, limit):
    """Bottom-left packing. The skyline stores (x, height) change points."""
    pages = []
    for key, image in sorted(images.items(), key=lambda item: (-item[1].height, -item[1].width, item[0])):
        width, height = image.width+2, image.height+2
        if max(width, height) > limit:
            raise ValueError(f"oversized UI image: {key}")
        for contour, items in pages:
            fits = []
            for i, (x, y) in enumerate(contour):
                if x+width > limit:
                    break
                j = i+1
                while j < len(contour) and contour[j][0] < x+width:
                    y = max(y, contour[j][1])
                    j += 1
                if y+height <= limit:
                    fits.append((y, x, i, j))
            if fits:
                y, x, i, j = min(fits)
                break
        else:
            contour, items = [(0, 0)], []
            pages.append((contour, items))
            x, y, i, j = 0, 0, 0, 1
        edge = [(x, y+height)]
        if x+width < limit and (j == len(contour) or contour[j][0] != x+width):
            edge.append((x+width, contour[j-1][1]))
        contour[i:j] = edge
        items.append((key, x+1, y+1))
    for contour, items in pages:
        yield (max(x+images[key].width+1 for key, x, y in items), max(y for x, y in contour)), items


class AtlasWriter:
    def __init__(self, output):
        self.output = output
        (output/'sprites').mkdir(exist_ok=True)
        self.index = {}
        self.pages = []
        self.priority = {}
        self.deferred = defaultdict(list)

    def group(self, name, entries):
        # Deduplicate within one load group, not across unrelated screens.
        images, bindings = {}, defaultdict(list)
        for image, keys in entries:
            if image.mode != 'RGBA' or not keys:
                raise ValueError('expected RGBA and at least one binding')
            target = next((self.priority[key] for key, _ in keys if key in self.priority), None)
            if target:
                self.deferred[target].append((image, keys))
                continue
            digest = hashlib.sha256(image.tobytes()).hexdigest()
            identity = (image.size, digest)
            images.setdefault(identity, image)
            bindings[identity].extend(keys)
        limit = max([2048] + [max(image.size)+2 for image in images.values()])
        if limit > 4096:
            raise ValueError(f'UI atlas exceeds 4096: {name}')
        # Trim the last short row where possible (notably 2x2 toolbar states).
        # Try a few page widths without trading fewer bytes for more reads.
        minimum = max([1] + [max(image.size)+2 for image in images.values()])
        candidates = {minimum, limit, *range(minimum, limit, 128)}
        layout = min((list(skyline(images, n)) for n in sorted(candidates)),
                     key=lambda pages: (len(pages), sum(w*h for (w, h), _ in pages)))
        for size, items in layout:
            member = f'sprites/atlas-{len(self.pages):03d}.tga'
            page = Image.new('RGBA', size)
            for identity, x, y in items:
                image = images[identity]
                extrude(page, image, x, y)
                for key, logical in bindings[identity]:
                    if key in self.index:
                        raise ValueError(f'duplicate atlas key: {key}')
                    self.index[key] = (member, x, y, *image.size, *logical)
            page.save(self.output/member)
            # Verify the serialized TGA too, not just the in-memory canvas.
            with Image.open(self.output/member) as saved:
                for (dimensions, digest), x, y in items:
                    crop = saved.crop((x, y, x+dimensions[0], y+dimensions[1]))
                    if hashlib.sha256(crop.tobytes()).hexdigest() != digest:
                        raise ValueError(f'atlas readback mismatch: {member} {x},{y}')
            self.pages.append(dict(file=member, size=size, group=name, regions=len(items)))

    def finish(self):
        self.priority.clear()
        for name, entries in self.deferred.items():
            self.group(name, entries)
        self.deferred.clear()
        lines = ['\t'.join(map(str, (key, *value)))+'\n' for key, value in sorted(self.index.items())]
        (self.output/'sprites/atlas.txt').write_bytes(''.join(lines).encode('ascii'))
        return self.pages
