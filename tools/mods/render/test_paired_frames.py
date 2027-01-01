import copy
from pathlib import Path
import tempfile
import unittest

from PIL import Image
from paired_frames import local, pixel_report, same_view


def receipt():
    camera = dict(source="scene", eye=[1, 2, 3], right=[1, 0, 0],
                  up=[0, 1, 0], forward=[0, 0, 1], window=[.75, .5], near=2, far=900)
    visual = dict(camera=camera, viewport=[1280, 720], image=[4, 3], truncated=False,
                  actor={"slot": 0, "position": [2, 3, 4]}, schema=1)
    return dict(scene=dict(world="A", name="B", state=1, story=12, ready=True), visual=visual)


class Pairs(unittest.TestCase):
    def test_aspect_not_pixels(self):
        left=receipt()
        right=copy.deepcopy(left)
        right["visual"]["viewport"]=[1920,1080]
        self.assertEqual(max(same_view(left, right).values()),0)
        for value in ([800,600], [0,0], [1], [1,float("inf")]):
            right["visual"]["viewport"]=value
            self.assertRaises(ValueError,same_view,left,right)

    def test_different_views(self):
        left=receipt()
        for path, value in [(("scene","ready"),False),(("scene","story"),13),
                            (("visual","truncated"),True),(("visual","actor"),None),
                            (("visual","actor","slot"),2),(("visual","actor","position"),[1,3,4]),
                            (("visual","camera","source"),"combat"),(("visual","camera","far"),float("nan")),
                            (("visual","camera","window"),[.75,.51]),(("visual","camera","eye"),[[1,2,3]])]:
            right=copy.deepcopy(left)
            cursor=right
            for key in path[:-1]:
                cursor=cursor[key]
            cursor[path[-1]]=value
            with self.subTest(path=path):
                self.assertRaises(ValueError,same_view,left,right)

    def test_distinct_pixels(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name).resolve()
            a,b=root/"a.bmp",root/"b.png"
            im=Image.new("RGB",(4,3))
            im.save(a)
            im.putpixel((2,1),(2,3,4))
            im.save(b)
            frame=receipt()
            result=pixel_report(frame,frame,[a,b])
            self.assertEqual(result["differentPixels"],1)
            self.assertEqual(result["meanAbsoluteChannelDelta"],.25)
            folder=root/"private"
            folder.mkdir()
            self.assertRaises(ValueError,local,folder,"../a.bmp")
