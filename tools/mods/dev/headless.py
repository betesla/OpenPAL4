"""Headless S3 transport to the same pal4_combat_v1 runtime as the game."""
import os
from pathlib import Path
import uuid

from bridge_test import Bridge, snapshot
from project import ProjectError


class Headless:
    # No fake window, save slot, clock, checkpoint, GPU or engine callbacks.
    def __init__(self, root, library):
        self.root = root
        self.library = Path(library).resolve(strict=True)
        self.epoch = 0
        self.bridge = None
        self.pid = os.getpid()

    @property
    def alive(self):
        return self.bridge is not None

    def start(self, candidate):
        if self.alive:
            raise ProjectError("bridge.running","A host is already open")
        self.epoch += 1
        self.bridge = Bridge(self.library, Path(candidate["root"]), self.root / f"bridge-{self.epoch}.jsonl")
        return self.send("status")

    def send(self, op, **args):
        if not self.bridge:
            raise ProjectError("bridge.closed","No active runtime")
        if op not in ("status","probe","apply","reload.plan","capabilities.inspect","scope.inspect","trace.inspect"):
            raise ProjectError("bridge.unsupported","This operation needs a real game session")
        try:
            reply = self.bridge.dev(op,id=uuid.uuid4().hex,**args)
        except (AssertionError,ValueError,OSError) as error:
            raise ProjectError("bridge.failed",str(error)) from error
        if "error" in reply:
            cause = reply["error"]
            raise ProjectError(cause["code"],cause["message"],native=cause)
        return reply

    def impact(self):
        """A real commit, not the isolated fork used by trace.explain."""
        before = self.send("status")
        try:
            self.bridge.call("begin")
            try:
                main, secondary = self.bridge.call("evaluate",snapshot())
            except Exception:
                self.bridge.call("abort")
                raise
            self.bridge.call("commit")
        except (AssertionError,ValueError,OSError) as error:
            raise ProjectError("bridge.impact",str(error)) from error
        after = self.send("status")
        if (after["generation"] != before["generation"] or after["lockSha256"] != before["lockSha256"]
                or after["pinned"] or after["action"] != before["action"] + 1):
            raise ProjectError("bridge.impact","No matching action commit receipt")
        return dict(action=after["action"], generation=after["generation"], lock=after["lockSha256"],
                    damage=dict(main=main,secondary=secondary), observed=after["observed"])

    def close(self):
        if self.bridge:
            self.bridge.call("close")
            self.bridge = None
