"""Read the private PAL4 1.1 fixture clock, queue order and two RNG streams."""

from collections import deque
import hashlib
import struct
import time
from pathlib import Path

ORIGINAL_SHA = "9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3"


def observed_first_step(samples, settled, first_target):
    """Return a directly observed pre-image update, never an interpolated one.

    Cold loads may leave no idle time between the first two admitted updates.
    Require two identical final reads from the *same* admission, a matching
    owner, a measured delta to the settled sample and no missed target.
    The VK verifier still compares both RNG states after each update.
    """
    wall, tick, dt, owner, ms = settled[:5]
    if ms < 34 or dt >= 1/60:
        return None
    prior = [s for s in samples if s[4] != ms]
    if len(prior) < 2:
        return None
    # During the hand-off we may already observe the next tick with the
    # previous elapsed value, or the accumulator briefly reset to zero.
    # Discard only that transition, and only when the owner and both RNGs
    # are unchanged. Still require independent reads of the old admission.
    next_tick = (tick - round(dt * 1000)) & 0xffffffff
    tail = prior[-1]
    while prior and (prior[-1][1] == next_tick or prior[-1][2] == 0):
        s = prior.pop()
        if s[3:7] != tail[3:7] or s[0] > wall:
            return None
    if len(prior) < 2 or prior[-1][3:7] != tail[3:7]:
        return None
    b = prior[-1]
    if b[0] > wall:
        return None
    # Dense polling can give several distinct reads the same wall-ms
    # label. Require an uninterrupted match across a clock boundary.
    for a in reversed(prior[:-1]):
        if a[1:7] != b[1:7] or a[0] > b[0]:
            return None
        if a[0] < b[0]:
            break
    else:
        return None
    previous = b[4]
    elapsed = (tick - round(dt * 1000) - b[1]) & 0xffffffff
    if (b[3] != owner or not 0 < previous < min(34, first_target)
            or b[2] < 1/60 or round(b[2] * 1000) != previous
            or not 0 < ms - previous < 34 or elapsed != ms - previous):
        return None
    return b


def admission_sample(previous, frame_tick, poll_tick, edge_tick):
    """Keep the first clock observed during one admitted game update."""
    # The callback resets the accumulator before the next step. A poll
    # straddling this reset may read the old dt and the next 1 ms idle tick.
    if previous is not None and ((frame_tick - previous[0]) & 0xffffffff) < 17:
        return previous
    return frame_tick, edge_tick if edge_tick is not None else poll_tick


class OriginalClock:
    def __init__(self, pid):
        import win32api
        import win32process as proc

        self.history = deque(maxlen=256)

        # PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, never attach or write.
        self.process = win32api.OpenProcess(0x410, False, pid)
        base = proc.EnumProcessModules(self.process)[0]
        path = Path(proc.GetModuleFileNameEx(self.process, base))
        if (base != 0x400000 or path.name.lower() != "pal4.exe"
                or hashlib.sha256(path.read_bytes()).hexdigest() != ORIGINAL_SHA):
            raise ValueError("Unknown PAL4 build; no clock/RNG layout for this executable")
        self.read = lambda addr, size: proc.ReadProcessMemory(self.process, addr, size)

    def close(self):
        self.process.Close()

    def word(self, addr):
        return int.from_bytes(self.read(addr, 4), "little")

    def snapshot(self):
        # IDA 409280 (admitted callback), 73BB68 (CRT), 63CCE0 (range).
        start = time.time_ns() // 1_000_000
        game = self.word(0x8E3D94)
        rng = self.word(0x93CE14)
        if not game or not rng:
            return None
        vtable, state = struct.unpack("<II", self.read(rng, 8))
        if vtable != 0x84B234:
            return None
        dt = struct.unpack("<f", self.read(0x8E3DA8, 4))[0]
        return start, self.word(game + 1388), dt, self.word(0x8D12D0), state

    def active(self):
        # 5226F0 -> 631AF0: newest node in the arena's active effect tree.
        mgr = self.word(0x8F6068)
        if not mgr:
            return None
        header = self.word(mgr + 16)
        node = self.word(header + 8)
        if node == header:
            return None
        identity, dialog = struct.unpack("<II", self.read(node + 12, 8))
        self.current_dialog = dialog
        queue = self.word(dialog + 8)
        if not queue:
            return None
        # DialogObject_PausePlayback / GOMTaskContainer_Update (5ECEE0).
        head, count = struct.unpack("<II", self.read(queue + 4, 8))
        if not 0 < count <= 4096:
            return None
        task_node = self.word(head)
        elapsed = 0.0
        for _ in range(count):
            if task_node == head:
                return None
            task_node, _, task = struct.unpack("<III", self.read(task_node, 12))
            total = struct.unpack("<f", self.read(task + 24, 4))[0]
            if not 0 <= total < 86400:
                return None
            elapsed = max(total, elapsed)
        if task_node != head:
            return None
        # 607E00: EffectSystem+48 -> RwCamera; RwFrameGetLTM returns frame+80.
        camera = self.word(mgr + 48)
        frame = self.word(camera + 4)
        matrix = struct.unpack("<3f4x3f4x3f4x3f4x", self.read(frame + 80, 64))
        return identity, round(elapsed * 1000), matrix

    def _queue_members(self, dialog, group, path):
        if self.word(dialog + 12) != group:
            return
        begin, end = struct.unpack("<II", self.read(dialog + 112, 8))
        if not begin or not 0 < end - begin <= 20 * 256 or (end - begin) % 20:
            return
        records = self.read(begin, end - begin)
        for i in range(0, len(records), 20):
            obj = struct.unpack_from("<I", records, i + 16)[0]
            if not obj:
                continue
            if path is None:
                yield obj, i // 20
                continue
            key = (*path, i // 20)
            yield obj, ".".join(map(str, key))
            if len(key) <= 4 and self.word(obj) == 0x84A6C0:
                child = self.word(obj + 92)
                if child:
                    yield from self._queue_members(child, group, key)

    def nested_order(self, dialog):
        """Relative EffectObject tree order, independent of time and visibility."""
        group = self.word(dialog + 12)
        if not group or group != self.word(0x8F6068):
            raise RuntimeError("missing shared effect system")
        nodes = [(obj, key) for obj, key in self._queue_members(dialog, group, ())
                 if self.word(obj) == 0x84A6C0]
        return [(key,) for _, key in sorted(nodes)]

    def group_slots(self, dialog, *, nested=False):
        """Map shared native lists to document paths, without exporting addresses."""
        group = self.word(dialog + 12)
        if not group or group != self.word(0x8F6068):
            return
        slots = dict(self._queue_members(dialog, group, () if nested else None))
        # EffectSystem::UpdateObjectGroups. Within a list use linked order,
        # not the allocation order of the payloads.
        for offset in (68, 92, 80, 116, 128, 152, 164, 104, 140, 176, 188, 200):
            head, count = struct.unpack("<II", self.read(group + offset + 4, 8))
            if not head or not 0 < count <= 1024:
                continue
            node = self.word(head)
            matched = []
            for _ in range(count):
                if not node or node == head:
                    break
                node, _, obj = struct.unpack("<III", self.read(node, 12))
                if obj and obj in slots:
                    matched.append(slots[obj])
            else:
                if node == head and matched:
                    yield offset, *matched

    def running_wobbles(self, dialog):
        """Return active GOM run clocks while the private fixture is held."""
        queue = self.word(dialog + 8)
        if not queue:
            return
        head, count = struct.unpack("<II", self.read(queue + 4, 8))
        if not 0 < count <= 4096:
            return
        node = self.word(head)
        for _ in range(count):
            if node == head or not node:
                return
            node, _, task = struct.unpack("<III", self.read(node, 12))
            # WobbleTask::kVtable. GomTaskContainer accumulates run_elapsed
            # immediately before Tick, but only in the active run phase.
            if (self.word(task) == 0x84B130 and self.read(task + 4, 1)[0]
                    and self.word(task + 40) == 3):
                yield task + 32, self.word(task + 32)

    def nested_state(self, dialog, path=(), parent=None, transforms=None, probes=None):
        """Diagnostic only: observe nested GOM clocks without using pixels as inputs."""
        if probes is not None:
            probes.extend(self.running_wobbles(dialog))
        if len(path) >= 4:
            return
        begin, end = struct.unpack("<II", self.read(dialog + 112, 8))
        if not begin or not 0 < end - begin <= 20 * 256 or (end - begin) % 20:
            return
        records = self.read(begin, end - begin)
        for index in range(len(records) // 20):
            obj = struct.unpack_from("<I", records, index * 20 + 16)[0]
            if not obj or self.word(obj) != 0x84A6C0:
                continue
            child = self.word(obj + 92)
            if not child or not self.read(obj + 6, 1)[0]:
                continue
            queue = self.word(child + 8)
            if not queue:
                continue
            head, count = struct.unpack("<II", self.read(queue + 4, 8))
            if not 0 < count <= 4096:
                continue
            node = self.word(head)
            if node == head:
                continue
            task = self.word(node + 8)
            elapsed = struct.unpack("<f", self.read(task + 24, 4))[0]
            if not 0 <= elapsed < 86400:
                continue
            key = (*path, index)
            relation = "root" if parent is None else "before" if obj < parent else "after"
            yield ".".join(map(str, key)), round(elapsed * 1000), relation
            if transforms is not None:
                # EffectObjectTransformFacets: rotation and position at +64/+76.
                transforms.append((".".join(map(str, key)), *struct.unpack(
                    "<6f", self.read(obj + 64, 24))))
            yield from self.nested_state(child, key, obj, transforms, probes)

    def record(self, start, capture, times, folder, *, observe_wobble=False):
        """Read settled frames only. Never feed the observed outputs into the VK image."""
        import win32api
        import pywintypes

        baseline = next((s for s in reversed(self.history) if s[0] < start - 1), None)
        if not baseline or start - baseline[0] > 60:
            raise RuntimeError("Missing pre-cue RNG snapshot")
        images, timing, rows = {}, {}, []
        nested = []
        groups = []
        # New captures retain ordering as well as both RNG streams.
        # Replay also accepts old folders without this diagnostic file.
        poses = []
        startup = deque(maxlen=256)
        observed = None
        identity = None
        last_ms = 0
        admission = None
        retired = False
        # A private window can pause on focus loss. Count only time during
        # which the original clock runs, with a bound for a stalled process.
        previous_tick = None
        poll = changed = time.monotonic()
        deadline = poll + times[-1] / 1000 + 0.7
        timeout = deadline + 30
        # The stable tail of a cold first admission can be shorter than
        # one Windows sleep quantum. Bound the initial admission burst.
        burst = poll + 0.10
        # timeGetTime drives admission, but WobbleTask reads GetTickCount
        # inside that callback. Sleeping across admission can sample the
        # next 15/16 ms quantum instead. Observe the edge directly for at
        # most 8 ms per step, without spinning during a paused game.
        edge_armed = True
        edge_tick = None
        edges = []
        while time.monotonic() < deadline:
            now = time.monotonic()
            if edge_tick is None and (rows or now >= burst):
                time.sleep(0.0005)
            snapshot = self.snapshot()
            if not snapshot:
                continue
            tick = win32api.GetTickCount() & 0xffffffff
            wall, frame_tick, dt, crt, ranges = snapshot
            now = time.monotonic()
            if previous_tick != frame_tick:
                changed = now
            elif now - changed > 0.1:
                deadline = min(timeout, deadline + now - poll)
            previous_tick, poll = frame_tick, now
            # Keep a bounded diagnostic of cold loading, even when the
            # first settled tick is too late for the strict replay gate.
            if not rows:
                try:
                    current = self.active()
                except pywintypes.error:
                    current = None
                owner, elapsed = current[:2] if current else (-1, -1)
                stamp = admission[1] if admission and admission[0] == frame_tick else tick
                startup.append((wall - start, frame_tick, dt, owner, elapsed, crt, ranges,
                                stamp, current[2] if current else None))
            if dt >= 1/60:
                sample = admission_sample(admission, frame_tick, tick, edge_tick)
                if sample != admission:
                    admission = sample
                    edges.append((frame_tick, admission[1], tick, int(edge_tick is not None)))
                edge_tick = None
                continue
            edge_tick = None
            if dt < 0.012:
                edge_armed = True
            elif observe_wobble and rows and edge_armed:
                edge_armed = False
                until = now + 0.008
                while time.monotonic() < until:
                    if struct.unpack("<f", self.read(0x8E3DA8, 4))[0] >= 1/60:
                        edge_tick = win32api.GetTickCount() & 0xffffffff
                        break
                continue
            # During the admitted update the accumulator is >= 1/60. The next
            # idle interval has stable GOM and RNG values and a presented image.
            if not 0.0005 <= dt <= 0.015:
                continue
            try:
                active = self.active()
            except pywintypes.error:
                continue  # queue retired during read
            if not active:
                if identity is not None and wall - rows[-1][-1] > 120:
                    retired = True
                    break
                continue
            owner, ms, matrix = active
            if identity is None:
                if not 0 < ms <= 125:
                    continue
                identity = owner
            if owner != identity:
                retired = True
                break
            if ms <= last_ms:
                continue
            target = next((t for t in times if last_ms < t <= ms), 0)
            image = capture() if target else None
            after = self.snapshot()
            if not after or after[2] < dt or after[2] >= 1/60 or after[3:] != snapshot[3:]:
                continue
            if not rows:
                observed = observed_first_step(startup, (wall - start, frame_tick, dt, owner, ms), times[0])
                if observed is not None:
                    delay, _, _, _, step, first_crt, first_range, stamp, pose = observed
                    rows.append((step, stamp, first_crt, first_range, 0, start + delay))
                    poses.append((step, *pose))
            if image is not None:
                images[target] = image
                timing[str(target)] = ms
            # Use the tick at frame admission, not after reading the pixels.
            if admission and ((frame_tick - admission[0]) & 0xffffffff) < 17:
                tick = admission[1]
            rows.append((ms, tick, crt, ranges, target if image else 0, wall))
            poses.append((ms, *matrix))
            try:
                children = list(self.nested_state(self.current_dialog))
                lists = list(self.group_slots(self.current_dialog)) if target else []
                checked = self.snapshot()
                if checked and after[2] <= checked[2] < 1/60 and checked[3:] == after[3:]:
                    groups.extend((ms, *item) for item in lists)
                    nested.extend((ms, *item) for item in children)
            except pywintypes.error:
                pass
            last_ms = ms
            if ms >= times[-1]:
                break
        with (folder / "admission.tsv").open("w", encoding="ascii", newline="") as output:
            print("frame_tick\tedge_clock\tpoll_clock\tobserved", file=output)
            for edge in edges:
                print(*edge, sep="\t", file=output)
        if not rows or rows[0][0] >= 34 or observed is not None:
            with (folder / "startup.tsv").open("w", encoding="ascii", newline="") as output:
                print("wall_ms", "tick", "dt", "owner", "task_ms", "crt", "range", "admission_ms", sep="\t", file=output)
                for row in startup:
                    print(*row[:8], sep="\t", file=output)
        if not rows:
            raise RuntimeError("No live task clock observed for " + folder.name)
        with (folder / "replay.tsv").open("w", encoding="ascii", newline="") as output:
            print(start // 1000, baseline[3], baseline[4], sep="\t", file=output)
            for row in rows:
                print(*row[:-1], sep="\t", file=output)
        with (folder / "pose.tsv").open("w", encoding="ascii", newline="") as output:
            for pose in poses:
                print(*pose, sep="\t", file=output)
        with (folder / "nested.tsv").open("w", encoding="ascii", newline="") as output:
            print("ms", "path", "elapsed", "order", sep="\t", file=output)
            for row in nested:
                print(*row, sep="\t", file=output)
        if groups:
            with (folder / "groups.tsv").open("w", encoding="ascii", newline="") as output:
                for row in groups:
                    print(*row, sep="\t", file=output)
        if retired:
            (folder / "retired.txt").write_text(str(last_ms), encoding="ascii")
        return images, timing
