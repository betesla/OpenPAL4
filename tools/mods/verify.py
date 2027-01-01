"""Cross-check independent CTest installations and the two read-only S1 clients."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

REPO = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads(path.read_bytes())


def require(value, reason):
    if not value:
        raise ValueError(reason)


def evidence(session):
    root = session / load(session / "latest.json")["run"]
    report = load(root / "report.json")
    lock = (root / "profile.lock").read_bytes()
    require(hashlib.sha256(lock).hexdigest() == report["active"]["lockSha256"],"wrong lock receipt")
    require(json.loads(lock) == report["active"]["lock"],"lock does not match active host")
    return root, report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("host","fixtures","editor","output"):
        parser.add_argument("--"+key,type=Path,required=True)
    parser.add_argument("sessions",nargs="+",type=Path)
    args = parser.parse_args()
    runs = [evidence(directory) for directory in args.sessions]
    systems = {report["system"].split("-")[0] for _, report in runs}
    require(len(systems) >= 2,"need two different operating systems")
    summary, common = [], None
    for root, report in runs:
        summary.append({"run":str(root), **{k:report.pop(k) for k in ("system","arch","hostSha256")}})
        if common is None:
            common = report
        require(common == report, f"platform divergence: {root}")
    host_digest = hashlib.sha256(args.host.read_bytes()).hexdigest()
    require(host_digest in [r["hostSha256"] for r in summary],"host differs from tested builds")
    args.output.mkdir(parents=True,exist_ok=False)
    fixture = args.fixtures
    copies = {
        "editor":args.editor,
        "manager":REPO / "launcher/tools/mod_preview.py",
    }
    def client(script, args_list, success=True):
        result = subprocess.run([sys.executable,"-B",script,args.host,*args_list],
                                capture_output=True,timeout=30)
        payload = json.loads(result.stdout)
        require(payload["ok"] == success == (result.returncode == 0),payload)
        return payload["data" if success else "error"]

    root = runs[0][0]
    prior = root / "profile.lock"
    for name, script in copies.items():
        params = [fixture / "library",fixture / "trust.json"]
        initial = client(script,[*params,fixture/"profile.json",prior])
        require(initial["lock"] == common["active"]["lock"] and
                initial["lockSha256"] == common["active"]["lockSha256"],"client divergence")
        require(client(script,[*params,root/"both.json"],False) == common["conflict"],"conflict divergence")
        if name == "manager":
            require(initial["preview"]["changes"] == {}, "false-positive changes")
            switch = args.output / "alternate.json"
            switch.write_text(json.dumps({"base":"pal4.base","enabled":["demo.b","demo.c"],
                                          "capabilities":["effects.hitFlash"]}),encoding="utf8")
            changed = client(script,[*params,switch,prior])
            require(changed["lock"] == common["alternate"]["lock"] and
                    {"resources","providers","hooks"} <= set(changed["preview"]["changes"]),
                    "wrong manager preview")
            initial["afterSwitch"] = changed["preview"]
        else:
            inspection = initial["inspection"]
            require(inspection["hooks"] == common["active"]["lock"]["hooks"],"wrong hook trace")
            for target in inspection["hooks"]:
                point = inspection["functions"][target]
                source = REPO / "tools/mods/examples" / target.split("/")[0] / point["source"]
                require(point["name"].split(".")[-1] in source.read_text(encoding="utf8").splitlines()[point["line"]-1],
                        "editor source line did not point at declaration")
        (args.output / (name+".json")).write_text(json.dumps(initial,indent=2)+"\n","utf8")
    (args.output/"profile.lock").write_bytes(prior.read_bytes())
    result = {"systems":summary,"clients":list(copies),"lockSha256":common["active"]["lockSha256"],
              "sameInstallationResults":True,"evidence":common}
    (args.output/"report.json").write_text(json.dumps(result,indent=2)+"\n","utf8")
    print("Matched",len(runs),"installations, two clients and one lock:",result["lockSha256"])


if __name__ == "__main__":
    main()
