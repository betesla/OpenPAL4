"""Check key/meter contracts; optionally exercise the signed host (not audio output)."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(TOOLS))
from capability_hints import infer

PACKAGE = "pal4plus.dialogue_volume"
CAP = "vk.ui.feedback@1"


def source():
    project = TOOLS / "library" / PACKAGE
    manifest = json.loads((project / "mod.json").read_bytes())
    panel = (project / "content/panel.json").read_bytes()
    document = json.loads(panel)
    commands = {binding: (b["action"], b["value"]) for b in document["controls"]
                for binding in b.get("bindings", [])}
    if commands != {"press:[": ("adjust", -5), "press:]": ("adjust", 5)}:
        raise ValueError("key map changed")
    style = document["osd"]["adjust"]
    if [style[k] for k in ("durationMs", "fadeMs", "maximum", "segments")] != [1600,350,300,3]:
        raise ValueError("meter changed")
    if CAP not in manifest["requires"]["capabilities"]:
        raise ValueError("missing feedback contract")
    # Hints should detect either extension, but not change old panels.
    old = {"id": "demo", "resources": {"ui/panels/demo": "p"}}
    for data, expected in (({"controls": [{"bindings": ["key:F6", "pad:X"]}]}, []),
                           ({"controls": document["controls"]}, [CAP]),
                           ({"osd": document["osd"]}, [CAP])):
        report = infer(old, {"p": json.dumps(data).encode()})
        if report["undeclared"] != expected:
            raise ValueError(report)
    print("PASS key bindings, numeric feedback and unchanged legacy hints")


def signed(host, profile):
    cfg = json.loads((profile / "profile.json").read_bytes())
    if cfg["enabled"] != [PACKAGE] or cfg.get("settings"):
        raise ValueError("use the default single-extension profile")
    commands = [dict(op="activate", request="voice", profile=cfg,
                     lock=json.loads((profile / "profile.lock").read_bytes()))]
    level = 100
    expected = []
    for step in [-5]*21 + [5]*62 + [0]:
        commands.append(dict(op="ui.action", owner=PACKAGE, handler="adjust", value=step))
        level = max(0, min(300, level + step)) if step else 100
        expected.append(level)
    lines = "".join(json.dumps(c)+"\n" for c in commands)
    result = subprocess.run([host, "session", profile / "library", profile / "trust.json"],
                            input=lines.encode(), capture_output=True, check=True, timeout=90)
    ready, activation, *replies = map(json.loads, result.stdout.splitlines())
    if ready.get("data") != {"protocol": 1} or not activation.get("data", {}).get("active"):
        raise ValueError(str(activation)[:1000])
    if [row.get("data", {}).get("result") for row in replies] != expected:
        raise ValueError("signed adjustment receipts did not match the configured range")
    print("PASS signed adjustment, clamp and profile reset")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path)
    parser.add_argument("--profile", type=Path)
    args = parser.parse_args()
    if bool(args.host) != bool(args.profile):
        parser.error("--host and --profile are a pair")
    source()
    if args.host:
        signed(args.host, args.profile)
