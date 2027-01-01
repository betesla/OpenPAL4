"""Inspect a real manually recorded moving scene. No media is downloaded."""
import argparse
import json
import pathlib
import subprocess

def require(ok, what):
    if not ok:
        raise SystemExit("invalid clip: " + what)

p = argparse.ArgumentParser()
p.add_argument("clip", type=pathlib.Path)
p.add_argument("--minimum", type=int, default=12)
a = p.parse_args()
require(128 <= a.clip.stat().st_size <= 64 * 1024**2, "size")
clip = str(a.clip.resolve())
meta = json.loads(subprocess.check_output([
    "ffprobe", "-v", "error", "-show_format", "-show_streams", "-show_frames",
    "-show_entries", "format=format_name:stream=codec_name,codec_type,width,height:frame=best_effort_timestamp_time",
    "-of", "json", clip]))
require("mp4" in meta["format"]["format_name"].split(","), "container")
require(len(meta["streams"]) == 1, "expected one stream, no audio")
video = meta["streams"][0]
require(video["codec_type"] == "video" and video["codec_name"] == "h264", "codec")
require(128 <= video["width"] <= 1024 and 128 <= video["height"] <= 768, "resolution")
ts = [float(f["best_effort_timestamp_time"]) for f in meta["frames"]]
require(len(ts) >= max(2, a.minimum), "too short")
require(all(y > x for x, y in zip(ts, ts[1:])), "frame timestamp order")
require(0 <= ts[0] < .2 and ts[-1] <= 60.1, "time budget")
frames = subprocess.check_output([
    "ffmpeg", "-v", "error", "-xerror", "-i", clip, "-map", "0:v:0", "-an",
    "-vf", "scale=64:48,format=gray", "-vsync", "0", "-f", "rawvideo", "-"
])
size = 64 * 48
require(len(frames) == size * len(ts), "decode")
contrast = max(sum(abs(x-y) for x, y in zip(frames[:size], frames[i:i+size]))
               for i in range(size, len(frames), size)) / size
require(contrast > 2, "no visible movement; record a camera pan")
print(json.dumps(dict(frames=len(ts), span=ts[-1]-ts[0], motion=contrast, **video)))
