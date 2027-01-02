"""Summarize successful Switch vkQueuePresentKHR returns, not display scanout."""
from bisect import bisect_left, bisect_right
from math import ceil


def summarize(samples, warmup=5, duration=None):
    header, *values = samples.splitlines()
    frequency, first_scene = map(int, header.split())
    ticks = list(map(int, values))
    if frequency <= 0 or first_scene <= 0 or warmup < 0 or (duration is not None and duration <= 0):
        raise ValueError("invalid scene timing")
    if any(b <= a for a, b in zip(ticks, ticks[1:])):
        raise ValueError("duplicate or reversed present timestamp")
    start = bisect_left(ticks, first_scene + warmup * frequency)
    if start >= len(ticks) or ticks[-1] - ticks[start] < frequency:
        raise ValueError("no complete measurement window")
    ticks = ticks[start:]
    if duration is not None:
        end = ticks[0] + duration * frequency
        if ticks[-1] < end:
            raise ValueError("trace shorter than requested interval")
        ticks = ticks[:bisect_left(ticks, end) + 1]
    span = ticks[-1] - ticks[0]
    seconds = span // frequency
    whole = [bisect_right(ticks, ticks[0] + i * frequency) for i in range(seconds + 1)]
    bins = [b - a for a, b in zip(whole, whole[1:])]
    sliding = [bisect_right(ticks, t + frequency) - i - 1 for i, t in enumerate(ticks)
               if t + frequency <= ticks[-1]]
    intervals = [b - a for a, b in zip(ticks, ticks[1:])]
    ms = [delta * 1000 / frequency for delta in intervals]
    ordered = sorted(ms)
    streak = longest = 0
    late_streak = longest_late = late = 0
    for ticks_elapsed, delta in zip(intervals, ms):
        streak = streak + 1 if delta >= 25 else 0
        longest = max(streak, longest)
        # Test the actual 1/30 s budget, without rounding down to 33.33 ms.
        missed = ticks_elapsed * 30 > frequency
        late += missed
        late_streak = late_streak + 1 if missed else 0
        longest_late = max(longest_late, late_streak)
    # Test the nearest-rank P95 by interval count, not by comparing a
    # rounded millisecond value with 33.33. An exact 30 Hz stream passes.
    steady_30 = min(sliding) >= 30 and late * 20 <= len(ms)
    return dict(intervals=len(ms), seconds=round(span / frequency, 4), steady_30=steady_30,
                fps=round(len(ms) * frequency / span, 3),
                full_second_min=min(bins), full_second_max=max(bins), rolling_min=min(sliding),
                p50_ms=round(ordered[ceil(.50 * len(ms)) - 1], 3),
                p95_ms=round(ordered[ceil(.95 * len(ms)) - 1], 3),
                p99_ms=round(ordered[ceil(.99 * len(ms)) - 1], 3),
                max_ms=round(ordered[-1], 3), gaps_25ms=sum(x >= 25 for x in ms),
                gaps_50ms=sum(x >= 50 for x in ms), longest_25ms_streak=longest,
                over_30hz=late, longest_over_30hz_streak=longest_late,
                rolling_windows=len(sliding), rolling_below_30=sum(n < 30 for n in sliding),
                per_second=bins)


if __name__ == "__main__":
    import argparse
    import json
    from pathlib import Path

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--warmup", type=int, default=5)
    parser.add_argument("--seconds", type=int)
    args = parser.parse_args()
    print(json.dumps(summarize(args.trace.read_text(), args.warmup, args.seconds), indent=2))
