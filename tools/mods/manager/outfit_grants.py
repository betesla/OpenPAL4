"""Local, signed resource grants. No game code is run to collect an outfit."""
from contextlib import contextmanager
from pathlib import Path
import os
import re
import shutil
import uuid

from manager import ManagerError, atomic, file_digest


@contextmanager
def wardrobe_writer(root):
    """Interoperate with the runtime selection transaction, not just the GUI."""
    folder = Path(root) / "wardrobe"
    folder.mkdir(exist_ok=True)
    if folder.resolve() != folder or (folder / ".writer.lock").is_symlink():
        raise ManagerError("wardrobe.root", "Unexpected wardrobe directory")
    with (folder / ".writer.lock").open("a+b") as handle:
        try:
            if os.name == "nt":
                import msvcrt
                handle.seek(0)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(handle.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as exc:
            raise ManagerError("wardrobe.busy", "The game is changing outfits") from exc
        yield folder


def collect(manager, runtime, choices, *, confirmed=False):
    """Replace the approved list. Never grant other keys from the same archive."""
    from wardrobe import inspect
    if not confirmed:
        raise ManagerError("wardrobe.confirm", "Confirm the selected revisions and actors first")
    root = Path(runtime).resolve(strict=True)
    if not (root / "profile.json").is_file() or not any(
            (root / name).is_file() for name in ("lock.json", "profile.lock")):
        raise ManagerError("wardrobe.root", "Expected a private runtime root")
    if not isinstance(choices, list) or not 1 <= len(choices) <= 256:
        raise ManagerError("wardrobe.limit", "Select 1 to 256 outfits")
    checked, seen = [], set()
    for row in choices:
        owner, actor = row["package"], row["actor"]
        if not re.fullmatch(r"[a-z][a-z0-9_.-]{0,95}", owner) or not re.fullmatch(r"[a-z0-9_-]{1,64}", actor):
            raise ManagerError("wardrobe.input", "Invalid package or actor")
        if (owner, actor) in seen:
            raise ManagerError("wardrobe.duplicate", "Duplicate selection")
        seen.add((owner, actor))
        item = inspect(manager, owner)
        if (item["digest"], item["signer"]) != (row["digest"], row["signer"]):
            raise ManagerError("wardrobe.stale", "Package changed after preview")
        prefix = f"actors/palactor/{actor}/"
        keys = sorted(row["keys"])
        if (not 1 <= len(keys) <= 256 or len(set(keys)) != len(keys)
                or not set(keys).issubset(item["resources"])
                or any(not k.startswith(prefix) or not (
                    k == prefix + actor + ".dff" or k.endswith((".png", ".dds"))) for k in keys)):
            raise ManagerError("wardrobe.keys", "Select only the primary mesh and textures of this actor")
        checked.append(dict(package=owner, actor=actor, digest=item["digest"], signer=item["signer"], keys=keys))
    with manager._writer(), wardrobe_writer(root) as base:
        state = manager._state()
        revisions = base / "candidate-revisions"
        revisions.mkdir(exist_ok=True)
        if revisions.resolve() != revisions:
            raise ManagerError("wardrobe.root", "Unexpected revision directory")
        token = uuid.uuid4().hex
        stage = revisions / ("stage-" + token)
        library = stage / "library"
        stage.mkdir()
        library.mkdir()
        trust = {}
        try:
            for item in checked:
                owner = item["package"]
                old = state["installed"].get(owner)
                if not old or old["sha256"] != item["digest"] or old["key"] != item["signer"]:
                    raise ManagerError("wardrobe.stale", "Package changed before commit")
                if owner in trust:
                    continue
                source = manager.root / "store" / (old["sha256"] + ".p4mod")
                destination = library / (owner + ".p4mod")
                if source.is_symlink() or not source.is_file():
                    raise ManagerError("wardrobe.source", "Missing installed archive")
                shutil.copyfile(source, destination)
                if file_digest(destination) != old["sha256"]:
                    raise ManagerError("wardrobe.hash", "Copied archive changed")
                trust[owner] = old["key"]
            atomic(stage / "trust.json", trust)
            atomic(stage / "catalog.json", dict(schema=1, candidates=checked))
            stage.rename(revisions / token)
            atomic(base / "candidates.json", dict(schema=1, revision=token))
            return dict(revision=token, candidates=len(checked))
        finally:
            if stage.exists():
                shutil.rmtree(stage)
