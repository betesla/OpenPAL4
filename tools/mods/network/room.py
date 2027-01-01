"""Protocol v1: only public presence crosses this boundary. No filesystem or game access."""
from collections import deque
import json
import math
import re
import secrets
import threading
import time

VERSION = 1
MAX_FRAME = 8192


class Rejected(Exception):
    """Codes are fixed local strings, never interpolated network/input data."""


def require(condition, code="invalid"):
    if not condition:
        raise Rejected(code)


def encode(message):
    line = json.dumps(message, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode() + b"\n"
    require(len(line) <= MAX_FRAME, "oversize")
    return line


def read(stream):
    line = stream.readline(MAX_FRAME + 1)
    if not line:
        raise EOFError
    require(len(line) <= MAX_FRAME and line.endswith(b"\n"), "oversize")
    data = json.loads(line.decode())
    require(type(data) is dict)
    return data


def fields(data, *names):
    require(type(data) is dict and data.keys() == set(names), "fields")


def view(data):
    require(type(data) is dict)
    if data.get("phase") in ("story", "transfer", "hidden"):
        fields(data, "phase")
    else:
        fields(data, "phase", "map", "x", "y", "z", "yaw")
        require(data["phase"] == "world" and isinstance(data["map"], str)
                and re.fullmatch(r"[a-zA-Z0-9_-]{1,32}", data["map"]), "scene")
        for key in ("x", "y", "z", "yaw"):
            n = data[key]
            require(type(n) in (float, int) and -1e6 <= n <= 1e6 and math.isfinite(n), "coordinate")
    return data


def name(value):
    require(type(value) is str and re.fullmatch(r"[\w-]{1,16}", value), "name")
    return value


def chat(value):
    require(type(value) is str and value.strip() and len(value.encode()) <= 192 and value.isprintable(), "text")
    return value


class Budget:
    def __init__(self, capacity, refill):
        self.limit = self.balance = capacity
        self.refill = refill
        self.updated = time.monotonic()

    def take(self):
        now = time.monotonic()
        self.balance = min(self.limit, self.balance + (now - self.updated) * self.refill)
        self.updated = now
        require(self.balance >= 1, "rate")
        self.balance -= 1


class Member:
    def __init__(self, nickname):
        self.id = secrets.token_hex(6)
        self.name = name(nickname)
        self.resume = secrets.token_hex(24)
        self.left = None
        self.view = {"phase": "hidden"}
        self.inbox = deque(maxlen=12)
        self.chat = Budget(3, 0.5)
        self.traffic = Budget(60, 40)


class Room:
    def __init__(self, nickname, capacity):
        require(type(capacity) is int and 2 <= capacity <= 8, "capacity")
        self.capacity = capacity
        self.host = Member(nickname)
        self.users = {self.host.id: self.host}
        self.secret = secrets.token_hex(24)
        self.lock = threading.Lock()

    def prune(self):
        for member in list(self.users.values()):
            if member.left and time.monotonic() - member.left > 30:
                del self.users[member.id]

    def join(self, msg):
        fields(msg, "token", "name", "version", "resume")
        require(type(msg["token"]) is str and secrets.compare_digest(msg["token"], self.secret), "invitation")
        require(type(msg["version"]) is int and msg["version"] == VERSION, "protocol")
        nickname = name(msg["name"])
        with self.lock:
            self.prune()
            if msg["resume"] is not None:
                require(type(msg["resume"]) is str, "identity")
                for user in self.users.values():
                    if user.left and user.name == nickname and secrets.compare_digest(user.resume, msg["resume"]):
                        user.left = None
                        return user
                raise Rejected("identity")
            require(len(self.users) < self.capacity, "full")
            require(all(user.name != nickname for user in self.users.values()), "duplicate")
            user = Member(nickname)
            self.users[user.id] = user
            return user

    def leave(self, user, permanent=False):
        with self.lock:
            if permanent:
                self.users.pop(user.id, None)
            else:
                user.left = time.monotonic()
                user.view = {"phase": "hidden"}
                user.inbox.clear()

    def request(self, user, msg):
        with self.lock:
            user.traffic.take()
            self.prune()
            method = msg.get("op")
            if method == "state":
                fields(msg, "op", "view")
                user.view = view(msg["view"])
            elif method == "chat":
                fields(msg, "op", "text")
                text = chat(msg["text"])
                user.chat.take()
                for other in self.users.values():
                    if not other.left:
                        other.inbox.append({"id": user.id, "text": text})
            elif method == "poll":
                fields(msg, "op")
                members, ghosts = [], []
                for other in self.users.values():
                    visible = (user is not other and user.view["phase"] == other.view["phase"] == "world"
                               and user.view["map"] == other.view["map"])
                    members.append(dict(id=other.id, name=other.name, online=not other.left,
                                        host=other is self.host))
                    if visible:
                        ghosts.append(dict(id=other.id, **other.view))
                messages = list(user.inbox)
                user.inbox.clear()
                return dict(members=members, ghosts=ghosts, chat=messages)
            else:
                fields(msg, "op")
                require(method == "ping", "operation")
            return {}
