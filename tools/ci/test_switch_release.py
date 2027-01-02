"""Offline Switch publishing contract tests. No accounts, network or real game data."""
import contextlib
import io
import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from urllib.request import Request

import switch_release as release
from release_assets import PublicDownload, github_api, publish
from release_git import GITHUB, REPO


class SwitchReleaseTest(unittest.TestCase):
    def test_github_binary_upload(self):
        with tempfile.TemporaryDirectory() as temp, patch("release_assets.os.environ", {"GH_TOKEN": "offline"}), \
                patch("release_assets.urllib.request.build_opener") as build:
            file = Path(temp) / "test.nro"
            file.write_bytes(b"hello")
            client = build.return_value
            client.open.return_value = io.BytesIO(b'{"id":42}')
            self.assertEqual(github_api("releases/9", method="POST", attachment=file), {"id": 42})
            req = client.open.call_args.args[0]
            self.assertEqual(req.full_url, f"https://uploads.github.com/repos/{REPO}/releases/9/assets?name=test.nro")
            self.assertEqual(req.get_header("Content-type"), "application/octet-stream")
            self.assertEqual(req.data, b"hello")

    def test_github_dropped_ack(self):
        with tempfile.TemporaryDirectory() as temp:
            file = Path(temp) / "test.nro"
            file.write_bytes(b"nro")
            state = dict(id=42, body="a" * 40, prerelease=False, assets=[], tag_name="switch-v0.1.3")
            accepted = dict(state, assets=[dict(name=file.name)])
            with patch("release_assets.time.sleep"), patch("release_assets.github_api", side_effect=[
                    state, TimeoutError(), accepted, accepted]) as send:
                publish(GITHUB, state["body"], dict(tag=state["tag_name"], releaseNotes="ok",
                                                versionName="0.1.3"), [file])
            self.assertEqual(sum(c.kwargs.get("method") == "POST" for c in send.call_args_list), 1)

    def test_provenance(self):
        run = dict(head_repository={"full_name": REPO}, head_branch="main", event="push",
                   path=".github/workflows/vk-switch.yml", conclusion="success",
                   status="completed", head_sha="a" * 40)
        self.assertEqual(release.build_sha(run), run["head_sha"])
        for key, value in (("head_repository", {"full_name": "fork/OpenPAL4"}), ("head_branch", "test"),
                           ("event", "pull_request"), ("path", ".github/workflows/vk-build.yml"),
                           ("head_sha", "HEAD"), ("conclusion", "failure"), ("status", "in_progress")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                release.build_sha({**run, key: value})

    def test_channel_versions(self):
        self.assertLess(release.version("0.1.9"), release.version("0.1.10"))
        for value in ("1", "0.01.2", "1.2.3-pre", "1.2.1234567", "1.2.3/other"):
            with self.assertRaises(ValueError):
                release.version(value)
        old = ("a", {"versionName": "0.1.2"})
        empty = (None, None)
        self.assertEqual(release.current_parent([empty, empty], "0.1.3"), (None, False))
        # updates already exists but only contains a different platform.
        self.assertEqual(release.current_parent([("a", None)] * 2, "0.1.3"), ("a", False))
        self.assertEqual(release.current_parent([old, old], "0.1.2"), ("a", True))
        self.assertEqual(release.current_parent([old, empty], "0.1.2"), ("a", False))
        self.assertEqual(release.current_parent([old, old], "0.1.3"), ("a", False))
        with self.assertRaises(ValueError):
            release.current_parent([old, old], "0.1.1")
        with patch("promote_update.git", return_value="unrelated"), self.assertRaises(ValueError):
            release.current_parent([old, ("b", old[1])], "0.1.3")

    def test_port_decides_update_independently_of_core(self):
        old = dict(versionName="0.1.4")
        split = dict(old, portVersion="0.1.4", coreVersion="0.1.28")
        for info in (old, split, dict(split, coreVersion="9.0.0")):
            channels = [("a", info)] * 2
            self.assertEqual(release.current_parent(channels, "0.1.4"), ("a", True))
            self.assertEqual(release.current_parent(channels, "0.1.5"), ("a", False))
        for info in (dict(split, portVersion="0.1.3"), dict(split, coreVersion="01.2.3")):
            with self.assertRaises(ValueError):
                release.current_parent([("a", info)] * 2, "0.1.4")

    def test_same_port_skips_artifact_and_preserves_old_index(self):
        old = dict(versionName="0.1.4", tag="switch-v0.1.4")
        original = json.dumps(old)
        for partial in (False, True):
            channels = [("a", old), (None, None) if partial else ("a", old)]
            with tempfile.TemporaryDirectory() as temp, \
                    patch.object(release, "github_api"), patch.object(release, "build_sha", return_value="head"), \
                    patch.object(release, "git", return_value=original), \
                    patch.object(release, "source_version", return_value="0.1.4"), \
                    patch.object(release, "read_channel", side_effect=channels), \
                    patch.object(release, "verify_public") as verify, patch.object(release, "promote") as promote, \
                    patch.object(release, "publish_assets") as publish, patch.object(release.subprocess, "run") as run:
                release.release("123", Path(temp))
                index = Path(temp) / "latest.json"
                self.assertEqual(index.read_bytes(), original.encode())
                publish.assert_not_called()
                run.assert_not_called()
                if partial:
                    self.assertEqual(verify.call_count, 2)
                    verify.assert_called_with(GITHUB, old, index)
                    promote.assert_called_once_with("switch", channels, old, index)
                else:
                    promote.assert_not_called()
                    self.assertEqual(verify.call_count, 2)
                    verify.assert_called_with(GITHUB, old, index, raw_path="updates/switch.json")

    def test_versions_from_files(self):
        with tempfile.TemporaryDirectory() as temp, patch("package_launcher.VERSIONS", Path(temp)):
            core, port = Path(temp) / "core.txt", Path(temp) / "switch.txt"
            core.write_bytes(b"0.1.28\n")
            port.write_bytes(b"0.1.4\r\n")
            self.assertEqual(release.source_versions(), ("0.1.28", "0.1.4"))
            core.write_bytes(b"1.0.0")
            self.assertEqual(release.source_version(), "0.1.4")
            for invalid in (b"0.01.2", b"0.1.2\n0.1.3", b"999999.999999.99"):
                port.write_bytes(invalid)
                with self.assertRaises(ValueError):
                    release.source_version()

    def test_public_redirects_match_launcher(self):
        req = Request("https://github.com/")
        handler = PublicDownload(GITHUB)
        good = "https://release-assets.githubusercontent.com/releases/123?signature=test"
        self.assertEqual(handler.redirect_request(req, None, 302, "", {}, good).full_url, good)
        for url in (good.replace("https:", "http:"), good + "#fragment",
                    good.replace(".com", ".com.invalid"), "https://asset.cnb.cool/assets/example"):
            with self.assertRaises(ValueError):
                handler.redirect_request(req, None, 302, "", {}, url)

    def test_rebuild_manifest_from_nro(self):
        with tempfile.TemporaryDirectory() as temp, contextlib.redirect_stdout(io.StringIO()), \
                patch("package_launcher.VERSIONS", Path(temp)):
            root = Path(temp)
            (root / "core.txt").write_bytes(b"0.1.28\n")
            (root / "switch.txt").write_bytes(b"0.1.3\n")
            folder = root / "publish"
            raw = root / "test.nro"
            shaders = b" ".join((s + ".spv").encode() for s in (
                "atomic_basic.vert", "atomic_basic.frag", "combat_oldtv.frag",
                "scene_invert.frag", "scene_blur.frag"))
            for cert in (release.SWITCH / "certs").glob("*.pem"):
                shaders += cert.name.encode() + cert.read_text(encoding="ascii").encode()
            data = bytearray(128 + 0x4000)
            data[16:20] = b"NRO0"
            struct.pack_into("<I", data, 24, 64)
            data[64:68] = b"ASET"
            struct.pack_into("<4Q", data, 88, 64, 0x4000, 64 + 0x4000, len(shaders))
            data[128:140] = b"PAL4 Vulkan\0"
            data[128+0x3060:128+0x3065] = b"0.1.3"
            raw.write_bytes(data + shaders)
            release.package(raw, folder, "更新")
            (folder / "NVK-NOTICE.md").write_bytes(b"license")
            manifest, files = release.validate(folder, "0.1.3", "更新")
            self.assertEqual(manifest["tag"], "switch-v0.1.3")
            self.assertEqual(manifest["coreVersion"], "0.1.28")
            self.assertEqual(manifest["portVersion"], manifest["versionName"])
            self.assertEqual(manifest["portVersion"], "0.1.3")
            self.assertEqual(len(files), 4)
            (root / "core.txt").write_bytes(b"0.1.29\n")
            with self.assertRaises(ValueError):
                release.validate(folder, "0.1.3", "更新")
            (root / "core.txt").write_bytes(b"0.1.28\n")
            (root / "switch.txt").write_bytes(b"0.1.4\n")
            with self.assertRaises(ValueError):
                release.package(raw, root / "mismatch", "更新")
            (root / "switch.txt").write_bytes(b"0.1.3\n")
            with self.assertRaises(ValueError):
                release.validate(folder, "0.1.3", "wrong notes")
            with self.assertRaises(ValueError):
                release.validate(folder, "0.1.4", "更新")
            extra = folder / "legacy-SD.zip"
            extra.touch()
            with self.assertRaises(ValueError):
                release.validate(folder, "0.1.3", "更新")
            extra.unlink()
            files[0].write_bytes(raw.read_bytes() + b"tamper")
            with self.assertRaises(ValueError):
                release.validate(folder, "0.1.3", "更新")
