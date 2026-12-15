"""Losslessly compress own framebuffer captures and remove verified raw copies."""
import argparse
import json
from pathlib import Path
from PIL import Image

if __name__=="__main__":
    parser=argparse.ArgumentParser();parser.add_argument("directory",type=Path)
    parser.add_argument("--fast",action="store_true",help="Use fast lossless PNG compression; pixel round-trip verification is unchanged")
    args=parser.parse_args();count=0
    save_options={"optimize":not args.fast,"compress_level":1 if args.fast else 9}
    for path in args.directory.rglob("*.xml.tga"):
        target=path.with_suffix(".png")
        with Image.open(path) as image:
            expected=image.convert("RGBA")
            expected.save(target,**save_options)
            with Image.open(target) as result:
                assert result.convert("RGBA").tobytes()==expected.tobytes(),"capture compression mismatch"
        path.unlink();count+=1
    for path in args.directory.rglob("*.rgba"):
        metadata=Path(str(path)+".json")
        size=json.loads(metadata.read_text(encoding="utf-8"))
        width,height=size["width"],size["height"]
        assert isinstance(width,int) and isinstance(height,int) and width>0 and height>0
        expected=path.read_bytes()
        assert len(expected)==width*height*4,"raw framebuffer size mismatch"
        target=path.with_suffix(".png")
        Image.frombytes("RGBA",(width,height),expected).save(target,**save_options)
        with Image.open(target) as result:
            assert result.convert("RGBA").tobytes()==expected,"capture compression mismatch"
        path.unlink();metadata.unlink();count+=1
    print(f"Verified {count} lossless PNG captures; removed matching raw copies")
