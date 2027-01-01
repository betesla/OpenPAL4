"""Conservative per-file reload hints. Never override a native refusal."""
import json
from pathlib import Path

ORDER = ("immediate", "safe-point", "chapter", "restart")


def classify(relative, manifest, structural=False):
    for trial in manifest.get("trials", []):
        if relative == trial.get("preview"):
            return "immediate", "launcher.preview"
        if relative == trial.get("save"):
            return "chapter", "trial.seed"
    refs = [k for k,v in manifest.get("resources", {}).items() if v==relative]
    resource = refs[0] if refs else ""
    if any(k.startswith("render/pass/") for k in refs):
        cold = structural or not all(k.startswith("render/pass/") for k in refs)
        return ("restart" if cold else "safe-point"), "render.post"
    if resource.startswith(("shader/", "render/")) or relative.startswith("shaders/"):
        return "restart", resource or "render.pipeline"
    if resource.startswith(("story/nodes/", "view/", "camera/layer/", "pose/layer/", "outfit/slot/",
                            "outfit/layer/")) or resource in ("economy/offer", "actor/outfit", "travel/presentation"):
        return ("chapter" if structural else "safe-point"), resource
    if resource:
        return "chapter", resource
    if relative.endswith((".ts", ".c", "mod.json")):
        return ("restart" if structural else "safe-point"), "script.abi" if structural else "script"
    return "chapter", "unclassified"


def impact(active, checked):
    old, new = (Path(c["sources"]) for c in (active, checked))
    changes = []
    for owner in sorted(set(active["plan"]["lock"]["order"]) | set(checked["plan"]["lock"]["order"])):
        left, right = old / owner, new / owner
        if not left.is_dir() or not right.is_dir():
            changes.append(dict(path=owner, boundary="restart", reason="package-set"))
            continue
        manifest = json.loads((right / "mod.json").read_bytes())
        paths = {p.relative_to(root).as_posix() for root in (left,right) for p in root.rglob("*") if p.is_file()}
        for relative in sorted(paths):
            a, b = left / relative, right / relative
            if a.is_file() and b.is_file() and a.stat().st_size == b.stat().st_size and a.read_bytes() == b.read_bytes():
                continue
            name = owner + "/" + relative
            boundary, reason = classify(relative, manifest, name in checked["requiresRestart"])
            changes.append(dict(path=name, boundary=boundary, reason=reason))
    return dict(boundary=max((c["boundary"] for c in changes), key=ORDER.index, default="immediate"),
                changes=changes, advisory=True)
