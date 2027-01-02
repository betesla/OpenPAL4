"""Pixel and layout checks for the optional RmlUi atlas build."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from PIL import Image

if __package__:
    from .atlas_packing import pack_images
else:
    from atlas_packing import pack_images


class AtlasPacking(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.source = Path(tmp.name)
        self.output = self.source / 'out'
        (self.source / 'skins').mkdir()

    def sprite(self, name, w, h, seed=1):
        path = f'skins/{name}.tga'
        with Image.new('RGBA', (w, h)) as image:
            for y in range(h):
                for x in range(w):
                    image.putpixel((x, y), (seed, x, y, (0, 80, 255)[(x+y) % 3]))
            image.save(self.source / path)
        return path

    def test_pixels_edges_and_tight_bounds(self):
        names = [self.sprite(str(i), w, h, i+1)
                 for i, (w, h) in enumerate([(3, 5), (7, 2), (1, 1), (6, 1)])]
        result = pack_images(self.source, self.output, {'menu': names})
        self.assertEqual(set(result), set(names))
        with Image.open(self.output / 'atlases/menu-0.tga') as atlas:
            occupied = set()
            for name, (member, x, y, w, h) in result.items():
                self.assertEqual(member, 'atlases/menu-0.tga')
                with Image.open(self.source / name) as original:
                    self.assertEqual((w, h), original.size)
                    for j in range(-2, h+2):
                        for i in range(-2, w+2):
                            point = x+i, y+j
                            self.assertNotIn(point, occupied)
                            occupied.add(point)
                            edge = min(max(i, 0), w-1), min(max(j, 0), h-1)
                            self.assertEqual(atlas.getpixel(point), original.getpixel(edge))
            for coords, length in zip(zip(*occupied), atlas.size):
                self.assertEqual((min(coords), max(coords)), (0, length-1))

    def test_compact_non_square_strips(self):
        for w, h in ((28, 7), (7, 28)):
            with self.subTest(size=(w, h)):
                names = [self.sprite(str(i), w, h) for i in range(6)]
                result = pack_images(self.source, self.output, {'rails': names}, 80)
                self.assertEqual({v[0] for v in result.values()}, {'atlases/rails-0.tga'})
                with Image.open(self.output / 'atlases/rails-0.tga') as page:
                    self.assertEqual(page.width * page.height, 6 * (w+4) * (h+4))

    def test_prefers_2048_pages_and_keeps_large_sprite_alone(self):
        small = [self.sprite(f'small-{i}', 120, 100, i+1) for i in range(3)]
        large = self.sprite('large', 2050, 32, 9)
        result = pack_images(self.source, self.output, {'menu': [*small, large]})
        self.assertEqual(result[large][0], 'atlases/menu-1.tga')
        self.assertTrue(all(result[name][0] == 'atlases/menu-0.tga' for name in small))
        with Image.open(self.output/'atlases/menu-0.tga') as page:
            self.assertLessEqual(max(page.size), 2048)
        with Image.open(self.output/'atlases/menu-1.tga') as page:
            self.assertEqual(page.size, (2054, 36))
        self.assertEqual(result[large][1:], (2, 2, 2050, 32))

    def test_thin_strips_can_share_one_page_within_pixel_budget(self):
        # Four tall, thin sprites fit together efficiently at 64 px, but
        # splitting them at 41 px would multiply draw calls.
        names = [self.sprite(f'rail-{i}', 5, 40, i+1) for i in range(4)]
        result = pack_images(self.source, self.output, {'rails': names},
                             max_size=64, preferred_size=41)
        self.assertEqual({value[0] for value in result.values()}, {'atlases/rails-0.tga'})
        with Image.open(self.output/'atlases/rails-0.tga') as page:
            self.assertLessEqual(max(page.size), 64)
            self.assertGreater(max(page.size), 41)
            self.assertLessEqual(page.width * page.height, 41**2)

    def test_many_pages_cannot_force_one_oversized_texture(self):
        names = [self.sprite(f'square-{i}', 12, 12, i+1) for i in range(4)]
        result = pack_images(self.source, self.output, {'quest': names},
                             max_size=64, preferred_size=16)
        self.assertEqual(len({value[0] for value in result.values()}), 4)

    def test_splits_groups_and_stable_order(self):
        a, b, c = [self.sprite(key, 6, 6) for key in 'abc']
        groups = {'menu': [b, a, b], 'hud': [c], 'empty': []}
        first = pack_images(self.source, self.output, groups, max_size=10)
        self.assertEqual(first, {a: ('atlases/menu-0.tga', 2, 2, 6, 6),
                                 b: ('atlases/menu-1.tga', 2, 2, 6, 6),
                                 c: ('atlases/hud-0.tga', 2, 2, 6, 6)})
        second = pack_images(self.source, self.output, {'hud': [c], 'menu': [a, b]}, 10)
        self.assertEqual(first, second)
        self.assertEqual(len(list(self.output.rglob('*.tga'))), 3)

    def test_oversize_and_ambiguous_paths(self):
        a = self.sprite('a', 6, 3)
        with self.assertRaisesRegex(ValueError, 'padding'):
            pack_images(self.source, self.output, {'menu': [a]}, max_size=9)
        for groups in ({'../other': [a]}, {'menu': ['../a.tga']},
                       {'menu': [a], 'hud': [a]}, {'UI': [], 'ui': []}):
            with self.subTest(groups=groups), self.assertRaises(ValueError):
                pack_images(self.source, self.output, groups)


if __name__ == '__main__':
    unittest.main()
