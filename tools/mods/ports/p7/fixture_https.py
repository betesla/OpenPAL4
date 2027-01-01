"""Private AVD-only distribution fixture. No keys, packages or blocks in the test APK."""
import argparse
import datetime
import hashlib
import http.server
import ipaddress
import json
import secrets
import shutil
import ssl
import subprocess
import sys
from stage import members, archive
from pathlib import Path
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID


def identity(root, ip):
    # Never install this short-lived test CA in the emulator or the production application.
    now = datetime.datetime.now(datetime.timezone.utc)
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, ip)])
    key = ec.generate_private_key(ec.SECP256R1())
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name)
            .public_key(key.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now - datetime.timedelta(hours=1))
            .not_valid_after(now + datetime.timedelta(hours=12))
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address(ip))]), False)
            .sign(key, hashes.SHA256()))
    private = root / "tls.pem"
    private.write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                          serialization.NoEncryption()))
    public = root / "fixture.pem"
    public.write_bytes(cert.public_bytes(serialization.Encoding.PEM))
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(public, private)
    private.unlink()
    return ctx


def serve(a):
    a.out.mkdir(parents=True)
    ip = "10.0.2.2"
    ctx = identity(a.out, ip)
    paths, blocks, fetched = {}, {}, set()
    token = "/" + secrets.token_hex(16) + "/"

    class Fixture(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *unused):
            pass

        def do_GET(self):
            if not self.path.startswith(token):
                return self.send_error(404)
            key = self.path[len(token):]
            if key == "complete":
                self.send_response(200)
                self.send_header("Content-Length", "0")
                self.end_headers()
                self.server.finished = True
                self.close_connection = True
                return
            path = paths.get(key)
            if not path:
                return self.send_error(404)
            if key in blocks:
                if len(fetched) == 3 and not self.server.failed:
                    self.server.failed = True
                    print("injected interruption after 3 blocks", flush=True)
                    return self.send_error(503)
                fetched.add(key)
                if len(fetched) % 100 == 0:
                    print("verified requests", len(fetched), flush=True)
            with path.open("rb") as src:
                self.send_response(200)
                self.send_header("Content-Length", str(path.stat().st_size))
                self.end_headers()
                shutil.copyfileobj(src, self.wfile, 128 << 10)

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as httpd:
        httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
        httpd.failed = httpd.finished = False
        httpd.timeout = 2
        url = f"https://{ip}:{httpd.server_port}{token}"
        trust = a.profile / "trust.json"
        profile = json.loads((a.profile / "profile.json").read_bytes())
        keys = json.loads(trust.read_bytes())
        for owner in profile["enabled"]:
            src = a.profile / "library" / (owner + ".p4mod")
            if src.parent.resolve() != (a.profile / "library").resolve():
                raise ValueError(owner)
            paths[src.name] = src
            index = a.out / (owner + ".json")
            subprocess.run([sys.executable, "-B", Path(__file__).parents[2] / "manager/block_index.py",
                            "--host", a.host, "--archive", src, "--trust", trust,
                            "--key", a.key, "--base-url", url, "--out", index], check=True)
            paths[index.name] = index
            paths[index.name + ".sig"] = Path(str(index) + ".sig")
            blocks.update(json.loads(index.read_bytes())["blocks"])
        for digest in blocks:
            block = a.store / digest
            if hashlib.sha256(block.read_bytes()).hexdigest() != digest:
                raise ValueError(digest)
            paths[digest] = block
        # Upgrade the smallest signed package with a descriptor pointing to a
        # block already installed by another work. No second block source.
        target = min(profile["enabled"], key=lambda i: paths[i+".p4mod"].stat().st_size)
        files = members(paths[target+".p4mod"].read_bytes())
        manifest = json.loads(files["mod.json"])
        digest = min(blocks,key=lambda d:blocks[d]["size"])
        manifest["version"] = "9.0.0"
        manifest["resources"]["stream/media/contract.bin"] = "content/shared.json"
        files["content/shared.json"] = json.dumps(dict(schema=1, size=blocks[digest]["size"],
                                                        chunkSize=4194304, chunks=[digest])).encode()
        files["mod.json"] = json.dumps(manifest,ensure_ascii=False).encode()
        upgrade = a.out / "revision.p4mod"
        upgrade.write_bytes(archive(files,a.key))
        subprocess.run([a.host,"inspect",upgrade,trust],check=True,stdout=subprocess.DEVNULL)
        paths[upgrade.name] = upgrade
        config = dict(url=url, profile=profile, keys=keys, blocks=len(blocks), upgrade=target)
        (a.out / "fixture.json").write_text(json.dumps(config), encoding="utf8")
        print("READY", len(blocks), flush=True)
        import time
        end = time.monotonic() + 1200
        while not httpd.finished and time.monotonic() < end:
            httpd.handle_request()
        if not httpd.finished or not httpd.failed or fetched != set(blocks):
            raise ValueError("incomplete run")
        print("PASS", len(fetched), "unique blocks over HTTPS")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for option in ("host", "profile", "store", "key", "out"):
        p.add_argument("--" + option, type=Path, required=True)
    serve(p.parse_args())
