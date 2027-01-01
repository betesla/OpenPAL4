"""Check a real, single-slot save-point transaction, not a substring anywhere in a session."""
import re


def verify_publication(log, owner, slot, *, remount, recovery_anchor=False):
    """A background-enabled remount can serialize a private anchor *before* opening the save window.

    The subsequent save must stage another copy between refill and publication.
    An earlier anchor alone is not evidence for this save. A publish while closing
    or after switching away from the actual save state is also an error.
    """
    if not re.fullmatch(r"[a-z0-9_][a-z0-9._-]*", owner) or not 1 <= slot <= 99:
        raise ValueError("invalid owner or save slot")
    stage = f"vitals projection staged owner={owner}"
    expected = [f"vitals projection mounted owner={owner}"] if remount else []
    expected.append("save loaded slot=0 scene=M01/1")
    if recovery_anchor:
        if not remount:
            raise ValueError('no mounted vitals for recovery')
        expected.append(stage)
    expected += ["state exchange PALIV_SCENE -> PALIV_GAME_SAVE",
                 "interaction save-point refill beforeOpen", stage,
                 f"SavePoint saved slot={slot}", "vitals projection native close pending=0",
                 "state exchange PALIV_GAME_SAVE -> PALIV_SCENE"]
    actual = []
    for line in log.splitlines():
        if line.startswith("save loaded "):
            actual.append(line.split(" leader=", 1)[0])
        elif line.startswith("state exchange ") and "PALIV_GAME_SAVE" in line:
            actual.append(line.split(" line=", 1)[0])
        elif line.startswith(("vitals projection ", "interaction save-point refill ", "SavePoint saved ")):
            actual.append(line)
    if actual != expected:
        raise ValueError(f"wrong save-point publication sequence: {actual!r}")
