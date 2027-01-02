"""Exercise the production headless host with disposable, locally signed packages."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/mods"))
import build as author


def run(executable, host, clang):
    with tempfile.TemporaryDirectory(prefix="openpal4-i18n-") as tmp:
        root = Path(tmp).resolve()
        key = root / "fixture.pem"
        author.sign("keygen", key)
        public = author.sign("public", key).decode().strip()
        base, pack = "pal4.base", "test.language"
        # Chapter startup requires the actual physical provider and signed policies.
        subprocess.run([sys.executable, "-B", author.HERE / "build.py", author.HERE / "combat" / base,
                        root / "base.p4mod", "--key", key, "--host", host, "--clang", clang],
                       stdout=subprocess.DEVNULL, check=True, timeout=100)
        resources = {
            "vfs/locales/en-us/ui.json": ("content/locales/en-US/ui.json", b'{"rml.main.new_game":"Begin QA"}'),
            "vfs/locales/it-it/ui.json": ("content/locales/it-IT/ui.json", b'{"rml.main.new_game":"bad",'),
        }
        manifest = dict(format=1, id=pack, role="extension", version="1.0.0", hostApi="^1.0.0",
                        functions=[], resources={k: path for k, (path, _) in resources.items()})
        files = dict(resources.values())
        files["mod.json"] = author.encode(manifest)
        packages = {base: (root / "base.p4mod").read_bytes(), pack: author.archive(files, key)}
        for folder, enabled in [("on", [pack]), ("off", []), ("other", [pack])]:
            profile = root / folder
            (profile / "library").mkdir(parents=True)
            if folder == "other":
                manifest["resources"]["vfs/locales/en-us/other.json"] = "content/locales/en-US/other.json"
                files["content/locales/en-US/other.json"] = b"{}"
                files["mod.json"] = author.encode(manifest)
                packages[pack] = author.archive(files, key)
            for name, data in packages.items():
                (profile / "library" / (name + ".p4mod")).write_bytes(data)
            (profile / "trust.json").write_text(json.dumps({base: public, pack: public}), encoding="utf-8")
            (profile / "profile.json").write_text(json.dumps(dict(base=base, enabled=enabled, capabilities=[])), encoding="utf-8")
        env = {k: v for k, v in os.environ.items() if not k.startswith("PAL4_MOD_")}
        env["PAL4_MOD_ROOT"] = str(root / "on")
        subprocess.run([executable, "language-pack", root / "off", root / "on", root / "other"],
                       env=env, cwd=root, check=True, timeout=60)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: language_pack.py pal4_mod_runtime_lifetime_tests pal4_mod clang")
    run(*(Path(arg).resolve(strict=True) for arg in sys.argv[1:]))
