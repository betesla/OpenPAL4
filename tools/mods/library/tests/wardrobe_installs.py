"""Exercise real package installation and publish explicit grants into a disposable replay root."""
from argparse import ArgumentParser
import json
from pathlib import Path
import shutil
import sys

LIB = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(LIB.parent / "manager"), str(LIB)]
from assemble import ROOT, check, read, sha
from manager import Manager
from wardrobe import inspect
from outfit_grants import collect


def install(a):
    check(not a.out.resolve().is_relative_to(ROOT) and not a.out.exists(), "new private directory required")
    index = read(a.dist / "index.json")["entries"]
    sources = read(a.outfits / "receipt.json")["packages"]
    check(len(sources) == 6, "expected the six converted costumes")
    check(read(a.profile / "profile.json")["enabled"] == ["aither.wardrobe"], "use the wardrobe-only profile")
    runtime = a.out / "selection-test"
    shutil.copytree(a.profile, runtime)
    local = Manager(a.out / "manager", a.host)
    entries = []
    for name, source in sorted(sources.items()):
        meta = index[name]
        check(all(meta["origin"][k] == source["source"][k] for k in ("id", "author", "sha256", "version")),
              "changed author provenance")
        check(meta["key"] == a.signer, "unexpected port signing identity")
        local.trust_package("local.port", name, a.signer)
        entries.append(dict(author="local.port", id=name, path=a.dist / "packages" / (name + ".p4mod"),
                            sha256=meta["digest"]))
    local.install_batch(entries)
    choices = []
    for name, source in sorted(sources.items()):
        verified = inspect(local, name)
        keys = sorted(source["resources"])
        check(verified["resources"] == keys, "installed resource selection differs from source")
        choices.append(dict(package=name, actor=str(source["actor"]), keys=keys,
                            digest=verified["digest"], signer=verified["signer"]))
    before = sha(runtime / "profile.lock")
    approval = collect(local, runtime, choices, confirmed=True)
    check(sha(runtime / "profile.lock") == before and not (runtime / "wardrobe/active.json").exists(),
          "collecting candidates must not select a costume or change the active lock")
    print(json.dumps({"packages": len(entries), "files": sum(len(c["keys"]) for c in choices),
                      "receipt": approval, "lock": before}))


if __name__ == "__main__":
    cli = ArgumentParser(description=__doc__)
    for key in ("dist", "outfits", "profile", "host", "out"):
        cli.add_argument("--" + key, required=True, type=Path)
    cli.add_argument("--signer", required=True, help="expected local port public key, not an upstream author key")
    install(cli.parse_args())
