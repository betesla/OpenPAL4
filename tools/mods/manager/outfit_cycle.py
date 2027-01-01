"""Exercise signed demo.swim lifecycle offline or via loopback HTTPS.

No game is run; --loopback contacts only a temporary 127.0.0.1 HTTPS server. The caller supplies two already
signed packages and their Ed25519 author private key; only public key and
signatures are copied to output. Output must not exist beforehand.
"""
import argparse
import base64
import json
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request

from manager import Manager, ManagerError, atomic, digest, encoded

PACKAGE = "demo.swim"
AUTHOR = "demo"
NODE = r'''
const c=require('crypto'),fs=require('fs');
try {
 const q=JSON.parse(fs.readFileSync(0,'utf8'));
 const key=c.createPrivateKey(fs.readFileSync(q.key));
 if(key.asymmetricKeyType!=='ed25519') throw Error('Expected Ed25519 private key');
 const jwk=c.createPublicKey(key).export({format:'jwk'});
 const result={publicKey:Buffer.from(jwk.x,'base64url').toString('hex')};
 if(q.message)result.signature=c.sign(null,Buffer.from(q.message,'base64'),key).toString('hex');
 process.stdout.write(JSON.stringify(result));
} catch(e) { process.stderr.write(String(e.message));process.exitCode=1; }
'''


def sign(key, raw=None):
    request = {"key": str(key)}
    if raw is not None:
        request["message"] = base64.b64encode(raw).decode("ascii")
    result = subprocess.run(["node", "-e", NODE], input=json.dumps(request),
                            text=True, capture_output=True, check=True, timeout=30)
    return json.loads(result.stdout)


def source_inputs(source):
    trust = json.loads((source / "trust.json").read_text(encoding="utf-8"))
    profile = json.loads((source / "profile.json").read_text(encoding="utf-8"))
    if not isinstance(trust, dict) or not isinstance(profile, dict) or PACKAGE in trust:
        raise ValueError("source must be a base profile without demo.swim")
    if not isinstance(profile.get("base"), str) or not isinstance(profile.get("enabled"), list):
        raise ValueError("invalid source profile")
    return trust, profile


def make_profile(profile, enabled):
    result = json.loads(json.dumps(profile))
    result["enabled"] = [name for name in result["enabled"] if name != PACKAGE]
    if enabled:
        result["enabled"].append(PACKAGE)
    return result


def snapshot(candidate):
    root = Path(candidate["root"])
    # VK/engine workflows consume profile.lock; the manager's lock.json remains
    # authoritative and the exact same lock object is written here.
    atomic(root / "profile.lock", candidate["plan"]["lock"])
    return {"root": str(root), "lock": str(root / "profile.lock"),
            "lockSha256": candidate["plan"]["lockSha256"],
            "profile": str(root / "profile.json")}


def run_impl(args, fixture=None):
    source = args.source.resolve(strict=True)
    v1, v2 = args.v1.resolve(strict=True), args.v2.resolve(strict=True)
    key, host = args.key.resolve(strict=True), args.host.resolve(strict=True)
    trust, profile = source_inputs(source)
    public = sign(key)["publicKey"]
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    manager = Manager(output / "manager", host)
    # Import the original public keys exactly, never overwrite an existing
    # author's prefix with the swimsuit key.
    owners = {}
    for package, value in trust.items():
        owner = package.split(".", 1)[0]
        if owners.get(owner, value) != value:
            raise ValueError("source has multiple keys under one author prefix: " + owner)
        owners[owner] = value
    if AUTHOR in owners and owners[AUTHOR] != public:
        raise ValueError("source already trusts demo prefix with a different key")
    owners[AUTHOR] = public
    for owner, value in owners.items():
        manager.trust_author(owner, owner + ".", value)
    initial = [{"id": package, "author": package.split(".", 1)[0],
                "path": source / "library" / (package + ".p4mod"), "source": "local base"}
               for package in trust]
    manager.install_batch(initial, approved_authors=list(owners), validate_profile=profile)
    base = manager.preview(make_profile(profile, False)); manager.activate(base)

    release = output / "offline-release"; release.mkdir()
    feed_info = []
    for file in (v1, v2):
        # Verify the package with the new author's public key via native host.
        check = release / "swim-trust.json"; atomic(check, {PACKAGE: public})
        manifest = manager._call("inspect", file, check)
        if manifest.get("id") != PACKAGE or not isinstance(manifest.get("version"), str):
            raise ValueError("not a signed demo.swim package")
        raw_package = file.read_bytes()
        feed = {"id": PACKAGE, "version": manifest["version"], "size": len(raw_package),
                "sha256": digest(raw_package),
                "url": ((fixture.url + "/v" + str(len(feed_info)+1) + ".p4mod") if fixture else
                        "https://offline.invalid/demo.swim/" + manifest["version"] + ".p4mod")}
        raw = encoded(feed); signature = bytes.fromhex(sign(key, raw)["signature"])
        verified = manager.signed_feed(AUTHOR, raw, signature)
        if verified != feed: raise ValueError("feed verification mismatch")
        if any(item["version"] == feed["version"] for item in feed_info):
            raise ValueError("v1 and v2 must have distinct versions")
        name = "v" + str(len(feed_info)+1)
        (release / (name + ".feed.json")).write_bytes(raw)
        (release / (name + ".feed.sig")).write_bytes(signature)
        shutil.copyfile(file, release / (name + ".p4mod"))
        if fixture:
            fixture.put("/" + name + ".feed.json", raw)
            fixture.put("/" + name + ".feed.sig", signature)
            fixture.put("/" + name + ".p4mod", raw_package)
        feed_info.append(feed)

    enabled = make_profile(profile, True)
    tampered = None
    if fixture:
        # The exact feed and detached signature travel over pinned local TLS.
        with urllib.request.urlopen(fixture.url + "/v1.feed.json", timeout=30) as response:
            downloaded_feed = response.read(1024 * 1024 + 1)
        with urllib.request.urlopen(fixture.url + "/v1.feed.sig", timeout=30) as response:
            downloaded_sig = response.read(65)
        before = manager.status()
        try:
            manager.install_signed_batch([{ "author": AUTHOR, "id": PACKAGE,
                                            "feed": downloaded_feed + b" ",
                                            "signature": downloaded_sig }], enabled)
        except ManagerError as exc:
            if exc.diagnostic.get("code") != "feed.signature": raise
            tampered = {"rejected": True, "code": exc.diagnostic["code"],
                        "installedUnchanged": manager.status()["installed"] == before["installed"]}
            if not tampered["installedUnchanged"]: raise RuntimeError("tampered feed changed installed state")
        else:
            raise RuntimeError("tampered feed accepted")

    def install(index):
        feed = feed_info[index]
        name = "v" + str(index+1)
        if fixture:
            catalog = {"entries": [{**feed, "feed": fixture.url + "/" + name + ".feed.json",
                                      "signature": fixture.url + "/" + name + ".feed.sig"}]}
            fixture.put("/catalog.json", encoded(catalog))
            cached = manager.refresh_catalog(AUTHOR, fixture.url + "/catalog.json")
            advertised = cached["document"]["entries"][0]
            with urllib.request.urlopen(advertised["feed"], timeout=30) as response:
                raw = response.read(1024 * 1024 + 1)
            with urllib.request.urlopen(advertised["signature"], timeout=30) as response:
                signature = response.read(65)
            manager.install_signed_batch([{"author": AUTHOR, "id": PACKAGE, "feed": raw,
                                           "signature": signature, "catalog": advertised}], enabled)
        else:
            manager.cache_catalog(AUTHOR, "offline-release", {"entries":[feed]})
            entry = {"author": AUTHOR, "id": PACKAGE, "version": feed["version"],
                     "sha256": feed["sha256"], "path": release / (name + ".p4mod"),
                     "source": "offline-release"}
            manager.install_batch([entry], validate_profile=enabled)
        candidate = manager.preview(enabled); manager.activate(candidate)
        return candidate

    one = install(0); two = install(1)
    reverted = manager.rollback()
    if reverted["planned"] != Path(one["root"]).name:
        raise RuntimeError("rollback did not restore v1 configuration")
    # Uninstall never touches shared content, saves or the version snapshots.
    disabled = manager.preview(make_profile(profile, False)); manager.activate(disabled)
    uninstall = manager.uninstall(PACKAGE)
    clean = manager.preview(make_profile(profile, False)); manager.activate(clean)
    if fixture:
        # Force a fresh HTTPS package transfer, not merely reuse cached bytes.
        (manager.root / "downloads" / (feed_info[1]["sha256"] + ".part")).unlink(missing_ok=True)
    reinstalled = install(1)
    result = {"offlineOnly": fixture is None, "loopbackOnly": fixture is not None, "id": PACKAGE, "publicKey": public,
              "feeds": feed_info, "base": snapshot(base), "v1": snapshot(one),
              "v2": snapshot(two), "rollback": snapshot(one),
              "uninstalled": snapshot(clean), "reinstalled": snapshot(reinstalled),
              "uninstallResult": uninstall, "tamperedFeed": tampered,
              "httpsRequests": fixture.fetched() if fixture else [],
              "manager": str(manager.root), "release": str(release)}
    atomic(output / "receipt.json", result)
    return result


def run(args):
    if not args.loopback:
        return run_impl(args)
    from loopback_fixture import loopback_fixture
    with loopback_fixture() as fixture:
        return run_impl(args, fixture)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "v1", "v2", "key", "host", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--loopback", action="store_true", help="use pinned 127.0.0.1 HTTPS fixture")
    try:
        print(json.dumps(run(parser.parse_args()), ensure_ascii=False))
    except (ManagerError, OSError, ValueError, subprocess.SubprocessError) as exc:
        print(json.dumps(getattr(exc, "diagnostic", {"error": str(exc)}), ensure_ascii=False), file=sys.stderr)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
