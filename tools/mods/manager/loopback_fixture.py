"""Short-lived in-process HTTPS fixture; never alters OS or global trust stores."""
from contextlib import contextmanager
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
from pathlib import Path
import ssl
import tempfile
import threading
from urllib.parse import urlsplit
import urllib.request


@contextmanager
def loopback_fixture():
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    private = ec.generate_private_key(ec.SECP256R1())
    subject = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, "PAL4 loopback fixture")])
    now = datetime.now(timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(subject).issuer_name(subject)
            .public_key(private.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now-timedelta(minutes=5)).not_valid_after(now+timedelta(hours=1))
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address("127.0.0.1"))]), False)
            .add_extension(x509.BasicConstraints(ca=False, path_length=None), True)
            .sign(private, hashes.SHA256()))
    pem = serialization.Encoding.PEM
    objects, requests = {}, []
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            requests.append(self.path)
            data = objects.get(self.path)
            if data is None:
                self.send_error(404); return
            self.send_response(200); self.send_header("Content-Length", str(len(data)))
            self.end_headers(); self.wfile.write(data)
        def log_message(self, *args): pass
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    try:
        with tempfile.TemporaryDirectory(prefix="pal4-loopback-") as directory:
            path = Path(directory) / "fixture.pem"
            path.write_bytes(private.private_bytes(pem, serialization.PrivateFormat.PKCS8,
                                                  serialization.NoEncryption()) + cert.public_bytes(pem))
            server_context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            server_context.load_cert_chain(path)
            server.socket = server_context.wrap_socket(server.socket, server_side=True)
        client_context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        client_context.load_verify_locations(cadata=cert.public_bytes(pem).decode("ascii"))
        class NoRedirect(urllib.request.HTTPRedirectHandler):
            def redirect_request(self, *args, **kwargs): return None
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}),
                                             urllib.request.HTTPSHandler(context=client_context), NoRedirect())
        port = server.server_address[1]
        def open_local(request, *args, **kwargs):
            url = request.full_url if isinstance(request, urllib.request.Request) else request
            parsed = urlsplit(url)
            if parsed.scheme != "https" or parsed.hostname != "127.0.0.1" or parsed.port != port or parsed.username or parsed.password:
                raise ValueError("only this exact loopback fixture is allowed")
            return opener.open(request, *args, **kwargs)
        original = urllib.request.urlopen
        urllib.request.urlopen = open_local
        thread = threading.Thread(target=server.serve_forever, daemon=True); thread.start()
        class Fixture:
            url = "https://127.0.0.1:" + str(port)
            def put(self, name, data):
                if not name.startswith("/") or ".." in name or "?" in name: raise ValueError("invalid fixture path")
                objects[name] = bytes(data)
            def fetched(self): return list(requests)
        try:
            yield Fixture()
        finally:
            urllib.request.urlopen = original
            server.shutdown(); thread.join(timeout=5)
    finally:
        server.server_close()
