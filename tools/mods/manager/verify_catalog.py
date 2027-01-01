"""Exercise a private signed Android corpus via the real desktop manager and CLI."""
import argparse
import json
from pathlib import Path

from manager import Manager, ManagerError, atomic, read
from selection import conflict_choices, reopen_choice


def check_decisions(manager, proof):
    """Verify the same GUI proposal and recovery transitions against real signed packages."""
    proposed = read(proof / "collision.profile.json", None)
    previous = manager.activate(manager.preview(read(proof / "showcase.profile.json", None)))
    state = manager.root / "state.json"
    before = state.read_bytes()
    try:
        manager.preview(proposed)
    except ManagerError as failure:
        diagnostic = failure.diagnostic
    else:
        raise AssertionError("competing providers silently selected")
    installed = manager.status()["installed"]
    catalog = {}
    for owner in [proposed["base"], *proposed["enabled"]]:
        path = manager.root / "store" / (installed[owner]["sha256"] + ".p4mod")
        catalog[owner] = manager._call("inspect", path, proof / "trust.json")
    _, message, choices = conflict_choices(proposed, diagnostic, catalog)
    assert all(target in message for target in ("combat/formation", "demo.duel", "demo.formation"))
    assert state.read_bytes() == before
    chosen = next(p for _,p in choices if p == read(proof / "choice-demo.duel.profile.json", None))
    selected = manager.activate(manager.preview(chosen))
    assert selected["lockSha256"] == read(proof / "results.json", {})["choice-demo.duel"]
    committed = state.read_bytes()
    try:
        manager.preview(reopen_choice(chosen,"resources","combat/formation"))
    except ManagerError as failure:
        assert failure.diagnostic["cause"] == diagnostic["cause"]
    else:
        raise AssertionError("reopened conflict silently selected")
    assert state.read_bytes() == committed
    assert manager.rollback()["planned"] == previous["planned"]
    assert manager.status()["planned"] == previous["planned"]
    return {"unchangedOnConflict":True, "restored":previous["lockSha256"], "selected":selected["lockSha256"]}


def verify(host, catalog, proof, output):
    output.mkdir(parents=True, exist_ok=False)
    manager = Manager(output / "manager", host)
    keys = read(proof / "trust.json", {})
    current = manager.install_catalog(catalog, keys)
    assert len(current["installed"]) == 13 and set(current["installed"]) == set(keys)
    clean = {"base": "pal4.base", "enabled": []}
    initial = manager.root / "generations" / current["planned"]
    assert read(initial / "profile.json", None) == clean
    assert read(initial / "lock.json", None) == read(proof / "classic.lock", None)
    assert [x.name for x in (initial / "library").iterdir()] == ["pal4.base.p4mod"]
    try:
        manager.trust_package("other", "demo.swim", keys["pal4.base"])
    except ManagerError as error:
        assert error.diagnostic["code"] == "trust.changed"
    else:
        raise AssertionError("Silent rotation")
    assert manager.status() == current

    results = {}
    for name, expected in read(proof / "results.json", {}).items():
        profile = read(proof / (name + ".profile.json"), None)
        try:
            candidate = manager.preview(profile)
        except ManagerError as error:
            assert name == "collision" and error.diagnostic["cause"] == expected, error.diagnostic
            results[name] = expected["code"]
            continue
        lock = candidate["plan"]["lock"]
        assert lock == read(proof / (name + ".lock"), None), name
        assert candidate["plan"]["lockSha256"] == expected
        path = Path(candidate["root"])
        assert set(read(path / "trust.json", {})) == set(lock["packages"])
        assert {f.stem for f in (path / "library").iterdir()} == set(lock["packages"])
        assert manager.activate(candidate)["lockSha256"] == expected
        results[name] = expected
    assert {"classic", "default", "collision", "choice-demo.duel", "choice-demo.formation",
            "choice-pal4.base", "extras", "last-demo.cap", "last-demo.power", "world"} <= results.keys()
    if (proof / "official.json").exists():
        assert "showcase" in results
    # Re-import must not discard an existing selection. Restore the clean
    # configuration for a subsequent private-engine bind.
    decisions=check_decisions(manager,proof)
    selected = manager.status()["planned"]
    assert manager.install_catalog(catalog, keys)["planned"] == selected
    final = manager.activate(manager.preview(clean))
    assert manager.rollback()["planned"] == selected
    assert manager.rollback()["planned"] == final["planned"]
    report = {"installed": len(keys), "keys": len(set(keys.values())),
              "plans": results, "clean": final, "signerConflictRejected": True, "decisions":decisions}
    atomic(output / "report.json", report)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "catalog", "proof", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(verify(**vars(args))))
