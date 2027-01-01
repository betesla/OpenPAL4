"""VK private stdin/stdout bridge. Disabled unless explicitly granted by the player."""
import argparse
import sys

from .room import VERSION, Rejected, Room, chat, encode, fields, read, require, view
from .transport import Client, Server


class Bridge:
    def __init__(self, enabled=False, lan=False):
        self.enabled, self.lan = enabled, lan
        self.server = self.client = None
        self.focus = False

    def close(self):
        if self.server:
            self.server.shutdown()
            self.server.server_close()
        if self.client:
            self.client.stop.set()
            try:
                self.client.request({"op": "leave"})
            except Rejected:
                pass
            self.client.disconnect()
        self.server = self.client = None
        self.focus = False

    def status(self):
        server, client = self.server, self.client
        role = "host" if server else "guest" if client else "offline"
        live = bool(server or client and client.conn)
        if not live:
            self.focus = False
        return dict(role=role, connected=live, version=VERSION, captureInput=self.focus,
                    capacity=server.room.capacity if server else client.capacity if client else 0,
                    id=server.room.host.id if server else client.id if client else None)

    def command(self, msg):
        op = msg.get("op")
        if op == "status":
            fields(msg, "op")
            return self.status()
        require(self.enabled, "offline")
        if op == "cancel":
            fields(msg, "op")
            self.close()
            return self.status()
        if op in ("host", "join"):
            require(not self.client and not self.server, "busy")
            if op == "host":
                require("capacity" in msg, "capacity")
                fields(msg, "op", "name", "capacity", *(["bind"] if "bind" in msg else []))
                self.server = Server(Room(msg["name"], msg["capacity"]), msg.get("bind", "127.0.0.1"), self.lan)
                return dict(self.status(), invite=self.server.invite)
            fields(msg, "op", "name", "version", "invite")
            require(type(msg["version"]) is int, "protocol")
            self.client = Client(msg["invite"], msg["name"], msg["version"], self.lan)
            return self.status()
        if op in ("disconnect", "reconnect"):
            fields(msg, "op")
            require(self.client, "guestOnly")
            if op == "disconnect":
                self.client.disconnect()
            else:
                self.client.connect()
            return self.status()
        require(self.status()["connected"], "disconnected")
        if op == "focus":
            fields(msg, "op", "active")
            require(type(msg["active"]) is bool)
            self.focus = msg["active"]
            return self.status()
        if op == "state":
            fields(msg, "op", "view")
            view(msg["view"])
        elif op == "chat":
            fields(msg, "op", "text")
            require(self.focus, "focus")
            chat(msg["text"])
        else:
            require(op == "poll", "operation")
            fields(msg, "op")
        if self.server:
            room = self.server.room
            reply = room.request(room.host, msg)
        else:
            reply = self.client.request(msg)
        return dict(reply, captureInput=self.focus)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--enable-network", action="store_true")
    cli.add_argument("--allow-lan", action="store_true")
    options = cli.parse_args()
    bridge = Bridge(options.enable_network, options.allow_lan)
    try:
        while True:
            try:
                msg = read(sys.stdin.buffer)
                result = encode({"ok": True, "data": bridge.command(msg)})
            except EOFError:
                break
            except Rejected as exc:
                result = encode({"ok": False, "error": str(exc)})
                if str(exc) == "oversize":
                    sys.stdout.buffer.write(result)
                    sys.stdout.buffer.flush()
                    break
            except OSError:
                result = encode({"ok": False, "error": "transport"})
            except Exception:
                result = encode({"ok": False, "error": "invalid"})
            sys.stdout.buffer.write(result)
            sys.stdout.buffer.flush()
    finally:
        bridge.close()


if __name__ == "__main__":
    main()
