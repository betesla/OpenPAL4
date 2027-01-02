"""Join QA gate stick/position evidence to present.txt on the Switch system clock."""
import argparse
from bisect import bisect_left, bisect_right
import json
from math import hypot, isfinite
from pathlib import Path

from timing import summarize


def report(log, samples):
    header, *values = samples.splitlines()
    hz, scene = map(int, header.split())
    ticks = list(map(int, values))
    result = {"from_first_scene": summarize(samples, 0), "steady": summarize(samples)}
    trace = []
    for line in log.splitlines():
        if not line.startswith("gate_point "):
            continue
        _, t, target, x, y, z, ix, iy = line.split()
        row = int(t), int(target), float(x), float(y), float(z), float(ix), float(iy)
        if (not all(map(isfinite, row)) or not 0 <= row[1] <= 9 or row[0] < scene
                or (trace and row[0] <= trace[-1][0]) or hypot(*row[5:]) > 1.001):
            raise ValueError("invalid gate trace")
        trace.append(row)
    if not trace or hypot(trace[0][2]-12236, trace[0][4]+15087) > 65:
        raise ValueError("not at lower gate save point")
    move = next((i for i, r in enumerate(trace) if hypot(*r[5:]) > .9), None)
    edges = [i for i in range(1, len(trace)) if trace[i][1] != trace[i-1][1]]
    expected = [1, 2, 3, 4] + [5, 6, 7, 8, 9, 4] * (len(edges)//6 + 1)
    if move is None or len(edges) < 11 or [trace[i][1] for i in edges] != expected[:len(edges)]:
        raise ValueError("no complete ascent and descent")

    def segment(start, end):
        a, b = trace[start], trace[end]
        left, right = bisect_left(ticks, a[0]), bisect_right(ticks, b[0])
        timed = ticks[left:right]
        if len(timed) < 2:
            raise ValueError("no gate intervals")
        stats = {"start_s": round((a[0]-scene)/hz, 3), "end_s": round((b[0]-scene)/hz, 3),
                 "height_delta": round(b[3]-a[3], 2),
                 "max_input_ms": round(max(trace[i+1][0]-trace[i][0] for i in range(start, end))*1000/hz, 3),
                 "max_ms": round(max(v-u for u, v in zip(timed, timed[1:]))*1000/hz, 3)}
        if timed[-1]-timed[0] >= hz:
            summary = summarize(header+"\n"+"\n".join(map(str, timed)), 0)
            stats.update({k: v for k, v in summary.items() if k != "per_second"})
        return stats

    result["movement"] = segment(move, len(trace)-1)
    result["first_to_top"] = segment(move, edges[7])
    result["stairs"] = []
    turns = edges[4::3]
    for start, end in zip(turns, turns[1:]):
        stats = segment(start, end)
        if (1 if trace[start][1] == 5 else -1)*stats["height_delta"] < 160:
            raise ValueError("missing elevation change")
        result["stairs"].append(stats)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("present", type=Path)
    args = parser.parse_args()
    print(json.dumps(report(args.log.read_text(), args.present.read_text()), indent=2))
