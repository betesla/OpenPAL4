"""Strict RGB gate for original-clock EFT replays, independent of manual issue state."""

import csv
import math

from PIL import ImageChops

MIN_RGB = 0.90


def rgb_sum(image):
    return sum((i % 256) * n for i, n in enumerate(image.histogram()))


def similarity(a, b):
    """RGB intersection/union. No resizing, timing search, masks or black credit."""
    if a.size != b.size or a.mode != "RGB" or b.mode != "RGB":
        raise ValueError("expected identically sized RGB captures")
    scale = rgb_sum(ImageChops.lighter(a, b))
    return rgb_sum(ImageChops.darker(a, b)) / scale if scale else None


def alignment(original, vk, problems=None, *, steps=None):
    """Validate every observed step, not just states at image readback."""
    left, right = original / "replay.tsv", vk / "rng.tsv"
    if not left.exists() or not right.exists():
        return {}
    frames = {}
    with left.open(encoding="ascii") as src, right.open(encoding="ascii") as dest:
        seed = list(map(int, src.readline().split()))
        if len(seed) != 3:
            raise ValueError("invalid original clock")
        reader = csv.DictReader(dest, delimiter="\t")
        previous = 0
        valid = True
        for row in src:
            ms, tick, crt, ranges, target = map(int, row.split())
            frame = next(reader, None)
            if not frame:
                if valid and problems is not None:
                    problems.append(f"{ms} ms：VK 轨迹提前结束")
                return {k: (t, False) for k, (t, _) in frames.items()}
            # PAL4 admits at >= 1/60 s. A 34+ ms gap can hide another tick.
            if valid:
                issue = ""
                if not 0 < ms - previous < 34:
                    issue = f"任务时钟间隔 {ms - previous} ms"
                elif ms != int(frame["ms"]) or target != int(frame["target"]):
                    issue = "时间或采样点不符"
                elif crt != int(frame["crt"]):
                    issue = "CRT 随机状态不符"
                elif ranges != int(frame["range"]):
                    issue = "范围随机状态不符"
                if issue:
                    valid = False
                    if problems is not None:
                        problems.append(f"{ms} ms：{issue}")
            if valid and steps is not None:
                steps.append(ms)
            previous = ms
            if target:
                if target in frames:
                    raise ValueError("duplicate frame label")
                frames[target] = (ms, valid)
        if next(reader, None) is not None:
            if valid and problems is not None:
                problems.append("VK 轨迹存在多余更新")
            return {k: (t, False) for k, (t, _) in frames.items()}
    return frames


def camera_errors(original, vk):
    """Max per-axis eye and normalized forward error, never an RGB score."""
    left, right = original / "pose.tsv", vk / "camera.tsv"
    if not left.is_file() or not right.is_file():
        return None
    issues, times = [], []
    frames = alignment(original, vk, issues, steps=times)
    if not frames or issues or not times:
        return None
    eye = forward = 0.0
    with left.open(encoding="ascii") as src, right.open(encoding="ascii") as dest:
        if dest.readline().split() != "tick ms eye_x eye_y eye_z at_x at_y at_z".split():
            return None
        for tick, ms in enumerate(times, 1):
            a, b = src.readline().split(), dest.readline().split()
            if len(a) != 13 or len(b) != 8 or int(a[0]) != ms or list(map(int, b[:2])) != [tick, ms]:
                return None
            pose, observed = list(map(float, a[1:])), list(map(float, b[2:]))
            if not all(map(math.isfinite, pose + observed)):
                return None
            x, y = pose[6:9], observed[3:]
            l, r = math.hypot(*x), math.hypot(*y)
            if not l or not r:
                return None
            for k in range(3):
                eye = max(eye, abs(pose[9+k] - observed[k]))
                forward = max(forward, abs(x[k] / l - y[k] / r))
        if src.readline() or dest.readline():
            return None
    return len(times), eye, forward
