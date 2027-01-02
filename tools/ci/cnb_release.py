"""Import verified local release files into CNB; optionally advance one OTA channel."""
import argparse
import base64
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.error import HTTPError
from urllib.parse import urljoin, urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

from promote_update import PORTS, order, validate

REPO = "OpenPAL4/OpenPAL4"
API = f"https://api.cnb.cool/{REPO}/-/"
PUBLIC = f"https://cnb.cool/{REPO}/-/"
REMOTE = f"https://cnb.cool/{REPO}.git"
REF = "refs/heads/updates"


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def digest(stream, limit):
    size, sha = 0, hashlib.sha256()
    while chunk := stream.read(256 * 1024):
        size += len(chunk)
        if size > limit:
            raise ValueError("Asset larger than expected")
        sha.update(chunk)
    return size, sha.hexdigest()


def https(url):
    parts = urlsplit(url)
    if parts.scheme != "https" or not parts.hostname or parts.username is not None or parts.fragment:
        raise ValueError("Invalid HTTPS destination")


class Client:
    def __init__(self, token):
        if not token or not re.fullmatch(r"[!-~]+", token):
            raise ValueError("Missing or invalid CNB_TOKEN")
        self.token = token
        self.opener = build_opener(NoRedirect)

    def request(self, method, url, *, data=None, headers=None, missing=False, public_size=None):
        # Only anonymous downloads follow redirects. Never include signed URLs,
        # response bodies or request headers in exceptions.
        for _ in range(6):
            try:
                https(url)
                req = Request(url, data=data, headers=headers or {}, method=method)
                try:
                    response = self.opener.open(req, timeout=180)
                except HTTPError as err:
                    with err:
                        if missing and err.code == 404:
                            return None
                        if (public_size is not None and err.code in (301, 302, 303, 307, 308)
                                and err.headers.get("Location")):
                            url = urljoin(url, err.headers["Location"])
                            continue
                        raise RuntimeError(f"CNB {method}: HTTP {err.code}") from None
                with response:
                    if public_size is not None:
                        return digest(response, public_size)
                    body = response.read((4 << 20) + 1)
                    if len(body) > 4 << 20:
                        raise RuntimeError("Oversized CNB response")
                    return body
            except (OSError, ValueError, http.client.HTTPException):
                raise RuntimeError(f"CNB {method} transport or size error") from None
        raise RuntimeError("Too many public redirects")

    def api(self, path, payload=None, *, missing=False, confirm=False):
        headers = {"Authorization": "Bearer " + self.token, "Accept": "application/json"}
        data = None
        if payload is not None:
            data = json.dumps(payload).encode()
            headers["Content-Type"] = "application/json"
        raw = self.request("POST" if confirm or data is not None else "GET", API + path,
                           data=data, headers=headers, missing=missing)
        if raw is None or confirm:
            return None
        value = json.loads(raw)
        if not isinstance(value, dict):
            raise ValueError("Malformed CNB API response")
        return value

    def upload(self, release_id, file, size):
        prefix = f"releases/{release_id}/"
        signed = self.api(prefix + "asset-upload-url", {
            "asset_name": file.name, "size": size, "overwrite": False, "ttl": 0})
        verify = urljoin(API, signed["verify_url"])
        route = API + prefix + "asset-upload-confirmation/"
        if not verify.lower().startswith(route.lower()) or not re.fullmatch(
                r"[^/]+/.+", urlsplit(verify[len(route):]).path):
            raise ValueError("Unexpected CNB upload confirmation URL")
        with file.open("rb") as data:
            self.request("PUT", signed["upload_url"], data=data,
                         headers={"Content-Length": str(size), "Content-Type": "application/octet-stream"})
        self.api(verify[len(API):], confirm=True)

    def verify(self, path, expected):
        if self.request("GET", PUBLIC + path, public_size=expected[0]) != expected:
            raise ValueError("Anonymous CNB verification failed for " + path)


def check_tag(client, tag, commit, *, missing=False):
    record = client.api("git/tags/" + tag, missing=missing)
    if record is not None:
        target = (record.get("commit") or {}).get("sha")
        if not target and record.get("target_type") == "commit":
            target = record.get("target")
        if record["name"] != tag or target != commit:
            raise ValueError("CNB tag does not point at the requested commit")


def check_release(release, tag):
    if (release["tag_name"] != tag or release["draft"] or release["prerelease"]
            or not re.fullmatch(r"[A-Za-z0-9_-]+", str(release["id"]))):
        raise ValueError("Unexpected CNB release identity or state")
    result = {}
    for asset in release.get("assets") or []:
        name = asset["name"]
        if name in result:
            raise ValueError("Duplicate remote asset")
        result[name] = asset
    return result


def local_assets(assets):
    files = {}
    for file in map(Path, assets):
        if (file.is_symlink() or not file.is_file() or file.name in files
                or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._+-]*", file.name)):
            raise ValueError("Invalid or duplicate local asset")
        with file.open("rb") as data:
            files[file.name] = file, digest(data, file.stat().st_size)
    if not files:
        raise ValueError("No local assets specified")
    return files


def publish_release(client, tag, commit, assets, *, name=None, body=""):
    """Publish explicit files only; never change a tag, release or existing asset."""
    return _publish(client, tag, commit, local_assets(assets), name, body)


def _publish(client, tag, commit, files, name, body):
    if (not re.fullmatch("[0-9a-f]{40}", commit)
            or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", tag)
            or ".." in tag or tag.endswith((".", ".lock"))):
        raise ValueError("Expected a release tag and exact lowercase commit SHA")
    check_tag(client, tag, commit, missing=True)
    path = "releases/tags/" + tag
    release = client.api(path, missing=True)
    if release is None:
        release = client.api("releases", {
            "tag_name": tag, "target_commitish": commit, "name": name or tag,
            "body": body, "draft": False, "prerelease": False, "make_latest": "false"})
    check_tag(client, tag, commit)
    existing = check_release(release, tag)

    def verify(asset, filename, expected):
        if asset["size"] != expected[0] or asset.get("expired_at"):
            raise ValueError("Conflicting or temporary CNB asset: " + filename)
        client.verify(f"releases/download/{tag}/{filename}", expected)

    # Preflight every conflict before adding any missing attachment.
    for filename, (_, expected) in files.items():
        if filename in existing:
            verify(existing[filename], filename, expected)
    for filename, (file, expected) in files.items():
        if filename not in existing:
            client.upload(release["id"], file, expected[0])
    final = client.api(path)
    current = check_release(final, tag)
    if final["id"] != release["id"]:
        raise ValueError("Release changed during import")
    for filename, (_, expected) in files.items():
        if filename not in current:
            raise ValueError("Missing uploaded asset: " + filename)
        if filename not in existing or current[filename] != existing[filename]:
            verify(current[filename], filename, expected)
    check_tag(client, tag, commit)
    return final


def manifest(channel, data):
    def unique(pairs):
        result = dict(pairs)
        if len(result) != len(pairs):
            raise ValueError("Duplicate field in OTA manifest")
        return result

    if len(data) > 4096:
        raise ValueError("Oversized OTA manifest")
    info = json.loads(data.decode("utf-8"), object_pairs_hook=unique)
    if not isinstance(info, dict):
        raise ValueError("Expected an OTA manifest")
    validate(channel, info)
    return info


def git(directory, *args, token=None, data=None):
    # Do not inherit a workflow checkout's index, extraheaders, hooks or tracing.
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")
           and k.upper() != "CNB_TOKEN"}
    env.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1", GIT_TERMINAL_PROMPT="0")
    if token:
        basic = base64.b64encode(("cnb:" + token).encode()).decode()
        env.update(GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0=f"http.{REMOTE}.extraHeader",
                   GIT_CONFIG_VALUE_0="Authorization: Basic " + basic)
    result = subprocess.run(["git", "-c", "http.followRedirects=false", "-c", "credential.helper=",
                             "-c", "core.hooksPath=disabled-hooks", *args],
                            cwd=directory, input=data or b"", capture_output=True, env=env, timeout=240)
    if result.returncode:
        raise RuntimeError("CNB git operation failed: " + args[0])
    return result.stdout


def _advance(client, channel, data):
    info = manifest(channel, data)
    filename = channel + ".json"
    with tempfile.TemporaryDirectory(prefix="cnb-updates-") as directory:
        def run(*args, **kwargs):
            return git(directory, *args, **kwargs).decode().strip()

        run("init", "--bare")
        run("fetch", "--no-tags", "--depth=1", REMOTE, REF, token=client.token)
        head = run("rev-parse", "FETCH_HEAD")
        old = None
        entry = run("ls-tree", head, "--", filename)
        if entry:
            if not entry.startswith("100644 blob ") or int(run("cat-file", "-s", head + ":" + filename)) > 4096:
                raise ValueError("Invalid updates branch entry")
            old_data = git(directory, "show", head + ":" + filename)
            old = manifest(channel, old_data)
            if old != info and order(channel, old) >= order(channel, info):
                raise ValueError("Refusing downgrade or same-version replacement")
        commit = head
        if old == info:
            data = old_data  # Same JSON with different indentation needs no commit.
        else:
            run("read-tree", head)
            blob = run("hash-object", "-w", "--stdin", data=data)
            run("update-index", "--add", "--cacheinfo", f"100644,{blob},{filename}")
            tree = run("write-tree")
            commit = run("-c", "user.name=OpenPAL4 CI", "-c", "user.email=ci@openpal4.invalid",
                         "commit-tree", tree, "-p", head, "-m", info["tag"])
            if run("ls-remote", REMOTE, REF, token=client.token) != head + "\t" + REF:
                raise RuntimeError("Concurrent CNB publication; retry")
            run("push", "--no-follow-tags", REMOTE, commit + ":" + REF, token=client.token)
        if run("ls-remote", REMOTE, REF, token=client.token) != commit + "\t" + REF:
            raise RuntimeError("Unexpected updates head; verify before retry")
    client.verify("git/raw/updates/" + filename, (len(data), hashlib.sha256(data).hexdigest()))


def publish_channel(client, channel, index, commit, assets=(), *, promote=False, name=None, body=None):
    """Verify the manifest package plus explicit attachments before any branch write."""
    index = Path(index)
    with index.open("rb") as stream:
        data = stream.read(4097)
    info = manifest(channel, data)
    paths = list(map(Path, assets))
    if not any(p.name == info["file"] for p in paths):
        paths.append(index.with_name(info["file"]))
    files = local_assets(paths)
    if files[info["file"]][1] != (info["size"], info["sha256"]):
        raise ValueError("Local package differs from OTA manifest")
    if "latest.json" in files and files["latest.json"][1] != (len(data), hashlib.sha256(data).hexdigest()):
        raise ValueError("Release latest.json differs from OTA manifest")
    release = _publish(client, info["tag"], commit, files, name,
                       info.get("releaseNotes", "") if body is None else body)
    if promote:
        _advance(client, channel, data)
    return release


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    kind = parser.add_mutually_exclusive_group(required=True)
    kind.add_argument("--tag")
    kind.add_argument("--channel", choices=PORTS)
    parser.add_argument("--index", type=Path)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--asset", action="append", type=Path, default=[])
    parser.add_argument("--name")
    parser.add_argument("--body-file", type=Path)
    parser.add_argument("--promote", action="store_true")
    args = parser.parse_args()
    if bool(args.channel) != bool(args.index) or (args.promote and not args.channel):
        parser.error("--index must accompany --channel; --promote requires both")
    client = Client(os.environ.get("CNB_TOKEN"))
    body = args.body_file.read_text(encoding="utf-8") if args.body_file else None
    if args.channel:
        release = publish_channel(client, args.channel, args.index, args.commit, args.asset,
                                  promote=args.promote, name=args.name, body=body)
    else:
        release = publish_release(client, args.tag, args.commit, args.asset, name=args.name, body=body or "")
    print("Verified CNB release:", release["tag_name"])
    if args.promote:
        print("Verified updates/" + args.channel + ".json")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError) as exc:
        raise SystemExit(str(exc)) from None
    except (KeyError, TypeError, OSError, subprocess.SubprocessError):
        raise SystemExit("CNB publication failed: check files, Git and response format") from None
