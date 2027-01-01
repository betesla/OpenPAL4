"""Run the real CLI processes over loopback only. No console echo of private payloads."""
import base64
import json
from pathlib import Path
import subprocess
import sys
import time
import unittest


class Sidecar:
    def __init__(self, case, enabled=True):
        args = [sys.executable, "-B", "-m", "tools.mods.network"]
        if enabled:
            args.append("--enable-network")
        self.child = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                      cwd=Path(__file__).resolve().parents[3])
        self.case = case
        case.addCleanup(self.close)

    def call(self, op, error=None, **params):
        self.child.stdin.write(json.dumps(dict(op=op, **params)).encode() + b"\n")
        self.child.stdin.flush()
        response = json.loads(self.child.stdout.readline())
        self.case.assertEqual(response.get("error"), error)
        self.case.assertEqual(response["ok"], not error)
        return response.get("data")

    def close(self):
        self.child.stdin.close()
        result = self.child.wait(timeout=10)
        self.child.stdout.close()
        logs = self.child.stderr.read()
        self.child.stderr.close()
        self.case.assertEqual(result, 0)
        self.case.assertEqual(len(logs), 0)


class SessionTest(unittest.TestCase):
    def test_eight_local_processes_and_idle_heartbeat(self):
        host = Sidecar(self)
        invite = host.call("host", capacity=8, name="主")["invite"]
        guests = [Sidecar(self) for _ in range(7)]
        for index, guest in enumerate(guests):
            guest.call("join", name="客" + str(index), version=1, invite=invite)
        # No VK frame or stdin commands for longer than the server socket timeout.
        time.sleep(5.2)
        members = host.call("poll")["members"]
        self.assertEqual(len(members), 8)
        self.assertEqual(sum(member["host"] for member in members), 1)
        self.assertTrue(all(member["online"] for member in members))

    def test_default_offline_and_explicit_capacity(self):
        off = Sidecar(self, False)
        self.assertEqual(off.call("status")["role"], "offline")
        off.call("host", name="客", capacity=2, error="offline")
        off.call("join", error="offline")
        host = Sidecar(self)
        host.call("host", name="客", error="capacity")
        for size in (1, True, 2.0, 9):
            host.call("host", name="客", capacity=size, error="capacity")
        host.call("host", name="客", capacity=8, bind="192.168.1.1", error="address")
        self.assertEqual(host.call("host", name="客", capacity=8)["capacity"], 8)
        host.call("host", name="客", capacity=2, error="busy")
        self.assertFalse(host.call("cancel")["connected"])

    def test_tls_negotiation_invitation_full_and_disconnect(self):
        host, guest, third = (Sidecar(self) for _ in range(3))
        invite = host.call("host", name="云", capacity=2)["invite"]
        guest.call("join", name="蝶", version=2, invite=invite, error="protocol")
        info = json.loads(base64.urlsafe_b64decode(invite))
        info["token"] = "0" * 48
        invalid = base64.urlsafe_b64encode(json.dumps(info).encode()).decode()
        guest.call("join", name="蝶", version=1, invite=invalid, error="invitation")
        other = third.call("host", name="客", capacity=2)["invite"]
        info["cert"] = json.loads(base64.urlsafe_b64decode(other))["cert"]
        invalid = base64.urlsafe_b64encode(json.dumps(info).encode()).decode()
        guest.call("join", name="蝶", version=1, invite=invalid, error="transport")
        third.call("cancel")
        guest.call("join", name="云", version=1, invite=invite, error="duplicate")
        guest.call("join", name="蝶", version=1, invite=invite)
        third.call("join", name="客", version=1, invite=invite, error="full")
        guest.call("cancel")
        third.call("join", name="客", version=1, invite=invite)
        host.call("cancel")
        time.sleep(1.5)
        self.assertFalse(third.call("status")["connected"])

    def test_view_filter_chat_focus_rate_and_rejoin(self):
        host, guest = Sidecar(self), Sidecar(self)
        invite = host.call("host", name="云", capacity=2)["invite"]
        identity = guest.call("join", name="蝶", version=1, invite=invite)["id"]
        world = dict(phase="world", map="Q01", x=10, y=4, z=-3, yaw=5.5)
        host.call("state", view=world)
        guest.call("state", view=dict(world, save="forbidden"), error="fields")
        guest.call("state", view=dict(world, x=float("nan")), error="coordinate")
        guest.call("state", view=world)
        self.assertEqual(host.call("poll")["ghosts"], [dict(id=identity, **world)])
        for state in (dict(world, map="M01"), dict(phase="transfer"), dict(phase="story")):
            guest.call("state", view=state)
            self.assertEqual(host.call("poll")["ghosts"], [])
            self.assertEqual(guest.call("poll")["ghosts"], [])
        guest.call("chat", text="你好", error="focus")
        self.assertTrue(guest.call("focus", active=True)["captureInput"])
        guest.call("chat", text="字" * 65, error="text")
        for _ in range(3):
            self.assertTrue(guest.call("chat", text="你好")["captureInput"])
        guest.call("chat", text="限流", error="rate")
        self.assertFalse(guest.call("focus", active=False)["captureInput"])
        self.assertEqual(host.call("poll")["chat"], [{"id": identity, "text": "你好"}] * 3)
        self.assertFalse(host.call("poll")["chat"])
        status = json.dumps(host.call("status"), ensure_ascii=False)
        self.assertFalse(any(value in status for value in ("127.0.0.1", "你好", invite, "蝶")))
        guest.call("state", view=world)
        guest.call("disconnect")
        for _ in range(30):
            gone = host.call("poll")
            if not gone["members"][1]["online"]:
                break
            time.sleep(0.02)
        self.assertFalse(gone["members"][1]["online"])
        self.assertFalse(gone["ghosts"])
        self.assertEqual(guest.call("reconnect")["id"], identity)
        self.assertFalse(host.call("poll")["ghosts"])
        guest.call("state", view=world)
        self.assertEqual(host.call("poll")["ghosts"][0]["id"], identity)
