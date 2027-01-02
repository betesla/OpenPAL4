"""Resolve one semantic screen into fixed rectangles and native reflow rows."""
from dataclasses import dataclass
import re


@dataclass(frozen=True)
class Row:
    slots: tuple
    gap: int
    height: int
    spacing: int
    footer: bool


@dataclass(frozen=True)
class Screen:
    rows: tuple
    boxes: dict
    compact_footer: dict
    actions: dict
    versions: tuple


def compile_screen(layout, actions, versions, text):
    """Reject unbound widgets, rather than showing a stale subset on one port."""
    if not 0 < layout["compactWidth"] < layout["stackWidth"] or any(
            layout[key] < 0 for key in ("compactInset", "stackInset", "wideInset")):
        raise ValueError("Invalid adaptive width breakpoints or margins")
    header = layout["header"]
    if tuple(header) != ("title", "version", "storage", "theme", "update") or header["storage"] is not None:
        raise ValueError("Expected identity and tools including the optional storage selector")
    required = {"play", "settings", "data", "about", "help", "exit"}
    if set(actions) != required:
        raise ValueError("New actions require bindings in every native adapter")
    for key, (label, hint) in actions.items():
        if not isinstance(text.get(label), str) or not text[label] or not isinstance(hint, str):
            raise ValueError(f"Missing display text for {key}")
    if len(versions) != 2 or [re.findall(r"{(\w+)}", line) for line in versions] != [
            ["core"], ["platform", "port"]] or any("\n" in line for line in versions):
        raise ValueError("Version requires Core on line one and platform + Port on line two")
    for line in versions:
        line.format(core="1", platform="Host", port="2")
    width, height, margin = layout["width"], layout["height"], layout["margin"]
    columns = layout["columnGap"]
    boxes = {name: tuple(box) for name, box in header.items() if box is not None}
    y = max(b[1] + b[3] for b in boxes.values())
    rows = [Row(tuple(header), 0, y, 0, False)]
    compact = {}
    footer = {"about", "help", "exit"}
    for config in layout["rows"]:
        slots = tuple(config["slots"])
        is_footer = set(slots) == footer
        pinned = is_footer or slots == ("crash",)
        spacing = layout["footerGap"] if is_footer else columns
        gap, h = config.get("gap", layout["rowGap"]), config["height"]
        if not slots or gap < 0 or spacing < 0 or h <= 0:
            raise ValueError(f"Invalid row: {config}")
        rows.append(Row(slots, gap, h, spacing, pinned))
        if config.get("optional", False) != (slots == ("resume",)):
            raise ValueError("Only resume is an optional flow row")
        if slots == ("resume",):
            continue  # Only native scrolling hosts support background saves.
        y += gap

        def distribute(names):
            count = len(names)
            available = width - 2 * margin - spacing * (count - 1)
            for i, name in enumerate(names):
                left = available * i // count
                right = available * (i + 1) // count
                yield name, (margin + left + i * spacing, y, right - left, h)

        boxes.update(distribute(slots))
        if is_footer:
            compact = dict(distribute([name for name in slots if name != "exit"]))
            compact["exit"] = (0, 0, 0, 0)
        y += h

    # Native adapters may stack the two primary actions, pin feedback and
    # footer, or drop the Exit slot. Unknown row shapes must not silently drift.
    shape = [sorted(row.slots) for row in rows[1:]]
    if (shape[:2] != [["disclaimer"], ["resume"]] or
            sorted(shape[2:-2]) != [["data"], ["play", "settings"], ["status"]] or
            shape[-2:] != [["crash"], sorted(footer)]):
        raise ValueError(f"Unbound, duplicate or missing home row: {shape}")
    for key, (x, y, w, h) in boxes.items():
        if min(x, y) < 0 or min(w, h) <= 0 or x + w > width or y + h > height:
            raise ValueError(f"{key} is outside the home screen")
        for other, (ox, oy, ow, oh) in boxes.items():
            if other != key and x < ox + ow and ox < x + w and y < oy + oh and oy < y + h:
                raise ValueError(f"Overlapping slots: {key}, {other}")
    ordered = {slot: actions[slot] for row in rows for slot in row.slots if slot in actions}
    return Screen(tuple(rows), boxes, compact, ordered, tuple(versions))
