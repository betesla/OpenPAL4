"""Read one complete private PAL4 outer frame per comparison credit.

Requires a fresh, non-activating observation fixture. Requests are addressed
only to its window and never resent, including after a lost receipt.
"""
import json
import time


def check_receipt(row, pid, request, previous=None, *, measuring=True):
    required = dict(pid=pid, request=request, active_request=request,
                    accepted=True, phase="held", remaining=0, depth=0,
                    arm_source="checkpoint", step_ms=17)
    if any(row.get(k) != v for k, v in required.items()):
        raise RuntimeError(f"invalid frame receipt {request}")
    if previous is None:
        if row["completed"] or row["granted"]:
            raise RuntimeError("the checkpoint was not fresh")
        return
    if (row["completed"] != previous["completed"] + 1 or
            row["granted"] != row["completed"]):
        raise RuntimeError("lost or duplicate comparison credit")
    if measuring and (
            row["nested"] != previous["nested"] or
            row["callbacks"] != previous["callbacks"] + 1 or
            row["clock_reads"] != previous["clock_reads"] + 1 or
            ((row["clock_ms"] - previous["clock_ms"]) & 0xffffffff) != 17):
        raise RuntimeError("not a single 17 ms effect update")


class FrameGate:
    def __init__(self, pid, hwnd, directory, startup, clock):
        import win32api
        import win32gui
        import win32process

        self.pid = pid
        self.hwnd = hwnd
        self.directory = directory
        self.request = startup
        self.clock = clock
        self.align_tick = False
        self.probes = []
        self.ticks = win32api.GetTickCount
        self.gui = win32gui
        self.owner = win32process.GetWindowThreadProcessId
        self.receipt = self._wait(self._path())
        check_receipt(self.receipt, self.pid, self.request)

    def _path(self):
        return self.directory / f"compare-original-framegate-{self.pid}-{self.request}.json"

    def _wait(self, path):
        deadline = time.monotonic() + 25
        while True:
            try:
                return json.loads(path.read_text(encoding="utf-8-sig"))
            except (FileNotFoundError, PermissionError, json.JSONDecodeError):
                # The producer may still be flushing the newly created file.
                pass
            if time.monotonic() >= deadline or not self.gui.IsWindow(self.hwnd):
                raise RuntimeError(f"comparison receipt {self.request} missing; not resending")
            time.sleep(0.0005)

    def advance(self, measuring):
        self.request += 1
        path = self._path()
        if path.exists():
            raise RuntimeError("comparison receipt already exists")
        previous = self.receipt
        # WobbleTask reads the system tick during the callback, independently
        # of the comparison clock. Start just inside a fresh tick quantum.
        if self.align_tick:
            last = self.ticks()
            until = time.monotonic() + 0.04
            while self.ticks() == last and time.monotonic() < until:
                time.sleep(0.0005)
        if not measuring:
            # The original calls time(NULL) as it creates emitters. Avoid
            # straddling a wall-second boundary during a cold cue load.
            phase = time.time() % 1.0
            if phase > .65:
                time.sleep(1.01 - phase)
        if (self.owner(self.hwnd)[1] != self.pid or
                not self.gui.GetWindowLong(self.hwnd, -20) & 0x08000000 or
                self.gui.GetForegroundWindow() == self.hwnd):
            raise RuntimeError("not the non-activating private fixture")
        before = self.clock.snapshot()
        self.gui.PostMessage(self.hwnd, 0x8518, self.request, 1)
        # Observe the OS tick when the game enters the callback, not after
        # encoding images or waiting for the receipt to be written.
        limit = time.monotonic() + (0.025 if self.align_tick else 0.005)
        while True:
            stamp = self.ticks() & 0xffffffff
            if self.clock.word(0x8E3DA8) or time.monotonic() >= limit or path.is_file():
                break
        if measuring and self.probes:
            # A cold asset load can cross several OS clock quanta between
            # callback admission and GOM Tick. Never infer a tick from pose.
            limit = time.monotonic() + 0.25
            while time.monotonic() < limit:
                if any(self.clock.word(addr) != value for addr, value in self.probes):
                    stamp = self.ticks() & 0xffffffff
                    break
                if path.is_file():
                    break
        row = self._wait(path)
        check_receipt(row, self.pid, self.request, previous, measuring=measuring)
        self.receipt = row
        return previous, before, stamp


def gated_cues(args, hwnd, clock, stream, event, names, capture, wobble):
    if not args.times or len({(t + 16) // 17 for t in args.times}) != len(args.times):
        raise ValueError("each sample needs a distinct held frame")
    gate = FrameGate(args.pid, hwnd, args.gate_dir, args.gate_start, clock)
    if __package__:
        from .effect_original_stage import SIGNAL_EFFECTS
    else:
        from effect_original_stage import SIGNAL_EFFECTS
    battle = (args.names.parent / "scene.json").is_file()
    for index, name in enumerate(names):
        gate.align_tick = False
        # Persist a control from the held frame immediately before activation,
        # not a guessed frame sampled after the particles start obscuring it.
        control = battle and name in SIGNAL_EFFECTS
        for _ in range(800):
            if control:
                backdrop = capture()
            previous, before, stamp = gate.advance(False)
            cues = [cue for line in stream if (cue := event(line, args.pid)) is not None]
            if cues:
                if len(cues) != 1 or cues[0][0] != index:
                    raise RuntimeError("out of order original cue")
                break
        else:
            raise RuntimeError(f"cue {name} did not start")
        folder = args.out / name
        folder.mkdir()
        if control:
            if backdrop is None or not backdrop.getbbox():
                raise RuntimeError("missing battle background before effect")
            backdrop.save(folder / "control.png", compress_level=1)
        try:
            check_receipt(gate.receipt, args.pid, gate.request, previous)
            if before is None or before[2] != 0.0:
                raise RuntimeError("no held pre-cue RNG state")
            gate.align_tick = index in wobble
            images, timing = _measure(gate, folder, args.times, capture,
                                      cues[0][1] // 1000, before, stamp)
        except RuntimeError as error:
            # Don't continue from a pending or rejected request.
            if gate.receipt["request"] != gate.request:
                raise
            (folder / "failure.txt").write_text(str(error), encoding="utf-8")
            print(index, name, "unsampled:", error, flush=True)
            continue
        yield index, images, timing


def _measure(gate, folder, times, capture, epoch, before, stamp):
    clock = gate.clock
    identity = None
    steps, poses, children, groups, transforms = [], [], [], [], []
    images, timing = {}, {}
    first = gate.request
    for step in range(1, times[-1] // 17 + 2):
        snapshot = clock.snapshot()
        if not snapshot or snapshot[2] != 0.0 or snapshot[1] != gate.receipt["clock_ms"]:
            raise RuntimeError("clock is not held at the acknowledged frame")
        active = clock.active()
        if not active or (identity is not None and active[0] != identity):
            if not steps:
                raise RuntimeError("no live task clock observed")
            (folder / "retired.txt").write_text(str(steps[-1][0]), encoding="ascii")
            break
        identity, ms, matrix = active
        if ms != step * 17:
            raise RuntimeError(f"task elapsed {ms} at credit {step}")
        target = next((t for t in times if ms - 17 < t <= ms), 0)
        if target:
            image = capture()
            if image is None:
                raise RuntimeError("missing original image while held")
            images[target] = image
            timing[str(target)] = ms
        if step == 1:
            order = clock.nested_order(clock.current_dialog)
        if target or step == 1:
            groups.extend((ms, *item) for item in clock.group_slots(
                clock.current_dialog, nested=True))
        locals_at_tick = [] if target else None
        gate.probes = [] if getattr(gate, "align_tick", False) else None
        children.extend((ms, *item) for item in clock.nested_state(
            clock.current_dialog, transforms=locals_at_tick, probes=gate.probes))
        if locals_at_tick:
            transforms.extend((ms, *item) for item in locals_at_tick)
        after = clock.snapshot()
        if not after or snapshot[1:] != after[1:]:
            raise RuntimeError("original state changed while held")
        steps.append((ms, stamp, snapshot[3], snapshot[4], target))
        poses.append((ms, *matrix))
        if ms >= times[-1]:
            break
        _, _, stamp = gate.advance(True)
    if not images:
        raise RuntimeError("effect retired before first sample")
    (folder / "credits.json").write_text(json.dumps(dict(
        pid=gate.pid, first=first, last=first + len(steps) - 1, step_ms=17)), encoding="ascii")
    for file, rows in [
            ("pose.tsv", poses), ("groups.tsv", groups),
            ("transforms.tsv", transforms), ("nested_order.tsv", order),
            ("nested.tsv", [("ms", "path", "elapsed", "order"), *children]),
            ("replay.tsv", [(epoch, before[3], before[4]), *steps])]:
        with (folder / file).open("x", encoding="ascii", newline="") as output:
            for row in rows:
                print(*row, sep="\t", file=output)
    return images, timing
