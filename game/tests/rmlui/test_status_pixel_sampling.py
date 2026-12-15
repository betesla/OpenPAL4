from pathlib import Path
import sys
import unittest
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from test_native_status_windows import check_source_pixel


class StatusPixelSamplingTests(unittest.TestCase):
    def test_original_size_requires_exact_pixels(self):
        source=Image.new('RGBA',(3,3),(30,80,120,255))
        frame=Image.new('RGB',(800,600),(30,80,120))
        self.assertTrue(check_source_pixel(frame,source,1,1,400,500,(800,600)))
        frame.putpixel((400,500),(31,80,120))
        with self.assertRaises(AssertionError):
            check_source_pixel(frame,source,1,1,400,500,(800,600))

    def test_wide_sample_uses_viewport_offset_and_rejects_wrong_colour(self):
        source=Image.new('RGBA',(3,3),(30,80,120,255))
        frame=Image.new('RGB',(1600,900),'black')
        frame.putpixel((800,750),(30,80,120))
        self.assertTrue(check_source_pixel(frame,source,1,1,400,500,(1600,900)))
        frame.putpixel((800,750),(160,80,120))
        with self.assertRaises(AssertionError):
            check_source_pixel(frame,source,1,1,400,500,(1600,900))

    def test_transparent_neighbours_are_not_counted_as_opaque_evidence(self):
        source=Image.new('RGBA',(3,3),(30,80,120,255));source.putpixel((0,0),(0,0,0,0))
        self.assertFalse(check_source_pixel(Image.new('RGB',(1600,900)),source,1,1,400,500,(1600,900)))


if __name__=='__main__':
    unittest.main()
