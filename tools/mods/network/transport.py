"""Invitation-pinned TLS over numeric IPv4 loopback or explicitly allowed private LAN."""
import base64
from contextlib import contextmanager
from datetime import datetime, timedelta, timezone
import ipaddress
import json
from pathlib import Path
import re
import secrets
import socket
import socketserver
import ssl
import tempfile
import threading

from .room import VERSION, Rejected, chat, encode, fields, name, read, require, view


def address(value, lan):
    require(type(value) is str, "address")
    ip = ipaddress.IPv4Address(value)
    require(value == "127.0.0.1" or lan and any(ip in ipaddress.IPv4Network(block)
            for block in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")), "address")
    return ip


def server_tls(ip):
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    key = ec.generate_private_key(ec.SECP256R1())
    subject = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, "PAL4 private session")])
    now = datetime.now(timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(subject).issuer_name(subject)
            .public_key(key.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now - timedelta(minutes=5)).not_valid_after(now + timedelta(days=1))
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ip)]), critical=False)
            .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
            .sign(key, hashes.SHA256()))
    pem = serialization.Encoding.PEM
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "session.pem"
        path.write_bytes(key.private_bytes(pem, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
                         + cert.public_bytes(pem))
        ctx.load_cert_chain(path)
    return ctx, cert.public_bytes(pem).decode()


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        room, user = self.server.room, None
        self.request.settimeout(5)
        with self.server.accept_tls(self.request) as conn, conn.makefile("rb") as stream:
            try:
                user = room.join(read(stream))
                conn.sendall(encode(dict(id=user.id, version=VERSION, capacity=room.capacity, resume=user.resume)))
                while True:
                    msg = read(stream)
                    if msg == {"op": "leave"}:
                        room.leave(user, permanent=True)
                        user = None
                        conn.sendall(encode({}))
                        return
                    try:
                        reply = room.request(user, msg)
                    except Rejected as exc:
                        reply = {"error": str(exc)}
                    conn.sendall(encode(reply))
            except Rejected as exc:
                conn.sendall(encode({"error": str(exc)}))
            finally:
                if user:
                    room.leave(user)


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True

    def __init__(self, room, bind, lan):
        self.room = room
        self.closing = False
        self.sessions = set()
        self.guard = threading.Lock()
        self.admission = threading.BoundedSemaphore(16)
        self.tls, cert = server_tls(address(bind, lan))
        super().__init__((bind, 0), Handler)
        self.invite = base64.urlsafe_b64encode(encode(dict(host=bind, port=self.server_address[1],
                                                         token=room.secret, cert=cert))).decode()
        threading.Thread(target=self.serve_forever, args=(0.05,), daemon=True).start()

    @contextmanager
    def accept_tls(self, sock):
        with self.tls.wrap_socket(sock, server_side=True, do_handshake_on_connect=False) as conn:
            with self.guard:
                require(not self.closing)
                self.sessions.add(conn)
            try:
                conn.do_handshake()
                yield conn
            finally:
                with self.guard:
                    self.sessions.discard(conn)

    def server_close(self):
        with self.guard:
            self.closing = True
            for conn in self.sessions:
                try:
                    conn.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        super().server_close()

    def process_request(self, request, client_address):
        if self.admission.acquire(blocking=False):
            super().process_request(request, client_address)
        else:
            request.close()

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.admission.release()

    def handle_error(self, request, client_address):
        # socketserver's default logs the peer address and a traceback.
        pass


def exchange(conn, stream, data):
    conn.sendall(encode(data))
    reply = read(stream)
    if "error" in reply:
        code = reply["error"]
        require(code in ("full", "duplicate", "identity", "invitation", "protocol", "rate"), "remote")
        raise Rejected(code)
    return reply


def peer_id(value):
    require(type(value) is str and re.fullmatch("[0-9a-f]{12}", value))
    return value


def snapshot(data, local):
    # A third-party host must not be able to inject arbitrary keys into the VK bridge.
    fields(data, "members", "ghosts", "chat")
    require(len(data["members"]) <= 8 and len(data["ghosts"]) <= 7 and len(data["chat"]) <= 12)
    for item in data["members"]:
        fields(item, "id", "name", "online", "host")
        peer_id(item["id"])
        name(item["name"])
        require(type(item["online"]) is bool and type(item["host"]) is bool)
    for item in data["chat"]:
        fields(item, "id", "text")
        peer_id(item["id"])
        chat(item["text"])
    for item in data["ghosts"]:
        peer_id(item["id"])
        ghost = view({k: v for k, v in item.items() if k != "id"})
        require(ghost["phase"] == "world" and ghost["map"] == local.get("map"), "scene")
    return data


class Client:
    def __init__(self, invite, nickname, version, lan):
        require(isinstance(invite, str), "invitation")
        info = json.loads(base64.b64decode(invite, altchars=b"-_", validate=True))
        fields(info, "host", "port", "cert", "token")
        self.addr = str(address(info["host"], lan))
        self.port = info["port"]
        require(type(self.port) is int and 1 <= self.port <= 65535, "address")
        self.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        self.tls.minimum_version = ssl.TLSVersion.TLSv1_3
        self.cert = ssl.PEM_cert_to_DER_cert(info["cert"])
        self.tls.load_verify_locations(cadata=self.cert)
        self.hello = dict(token=info["token"], name=name(nickname), version=version, resume=None)
        self.lock = threading.RLock()
        self.conn = None
        self.stop = threading.Event()
        self.connect()
        threading.Thread(target=self.heartbeat, daemon=True).start()

    def connect(self):
        with self.lock:
            require(not self.conn, "connected")
            with socket.socket() as sock:
                sock.settimeout(3)
                sock.connect((self.addr, self.port))
                self.conn = self.tls.wrap_socket(sock, server_hostname=self.addr)
            try:
                self.stream = self.conn.makefile("rb")
                require(secrets.compare_digest(self.conn.getpeercert(True), self.cert), "certificate")
                reply = exchange(self.conn, self.stream, self.hello)
                fields(reply, "version", "capacity", "id", "resume")
                require(reply["version"] == VERSION and type(reply["capacity"]) is int
                        and 2 <= reply["capacity"] <= 8, "protocol")
                self.id = peer_id(reply["id"])
                self.capacity = reply["capacity"]
                require(type(reply["resume"]) is str and re.fullmatch("[0-9a-f]{48}", reply["resume"]))
                self.hello["resume"] = reply["resume"]
                self.local = {"phase": "hidden"}
            except Exception:
                self.disconnect()
                raise

    def disconnect(self):
        with self.lock:
            if self.conn:
                self.stream.close()
                self.conn.close()
                self.conn = None

    def heartbeat(self):
        while not self.stop.wait(1):
            try:
                self.request({"op": "ping"})
            except Rejected:
                pass

    def request(self, msg):
        with self.lock:
            require(self.conn, "disconnected")
            try:
                data = exchange(self.conn, self.stream, msg)
                if msg["op"] == "poll":
                    return snapshot(data, self.local)
                fields(data)
                if msg["op"] == "state":
                    self.local = msg["view"]
                return {}
            except Rejected:
                raise
            except Exception:
                self.disconnect()
                raise Rejected("disconnected") from None
