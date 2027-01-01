"""Shared local signer and host-session checks for persistent official rule sets."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def encoded(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"))


def exercise(host, official, tmp, profiles, *, api, extension, method, alternate, vectors, provider_source=None):
    API, EXT = api, extension
    library = tmp/"library"
    library.mkdir()
    shutil.copyfile(official/"library/pal4.base.p4mod", library/"pal4.base.p4mod")
    key = tmp/"local.pem"
    public = subprocess.check_output(["node", HERE.parent/"sign.cjs", "keygen", key], text=True).strip()
    trust = tmp/"trust.json"
    trust.write_text(encoded({"pal4.base": json.loads((official/"trust.json").read_bytes())["pal4.base"],
                              EXT: public}))
    specs = json.loads((HERE/"pal4.base/mod.json").read_bytes())["provides"][API]["structured"]
    spec = specs[method]
    target = "@service/"+API+"::"+method+"(json)->json"
    digest = hashlib.sha256(("pal4.service.json.v1:"+target+":"+
                             encoded([spec["input"],spec["output"]])).encode()).hexdigest()
    project = tmp/"extension"
    (project/"src").mkdir(parents=True)
    (project/"src/main.ts").write_text("function init():number { return 0; }\n"+alternate+"\n",
                                       encoding="utf8")
    manifest = dict(format=1, role="extension", id=EXT, entry="src/main.ts", version="1.0.0",
                    hostApi="^1.0.0", requires=dict(interfaces={API:"^1.0.0"}),
                    hooks=[dict(target=target,phase="replace",fingerprint=digest,handler="alternate")])

    def package():
        (project/"mod.json").write_text(encoded(manifest))
        artifact = library/(EXT+".p4mod")
        artifact.unlink(missing_ok=True)
        subprocess.run([sys.executable, "-B", HERE.parent/"build.py", project, artifact,
                        "--host", host, "--key", key], check=True, timeout=60)

    def session(enabled, reject=False, select_provider=False):
        commands = [dict(op="activate", profile=dict(base="pal4.base", enabled=enabled), request="test")]
        if select_provider:
            commands[0]["profile"]["providers"] = {API: EXT}
        cases = [] if reject else list(vectors(bool(enabled)))
        for method, args, _ in cases:
            if set(args) != set(specs[method]["input"]):
                raise ValueError(("bad vector", method))
            commands.append(dict(op="service.json", api=API, handler=method, version="^1.0.0", value=args))
        proc = subprocess.run([host, "session", library, trust], check=True, capture_output=True,
                              input="".join(encoded(c)+"\n" for c in commands).encode(), timeout=60)
        ready, activated, *replies = map(json.loads, proc.stdout.splitlines())
        if ready.get("data") != {"protocol":1} or len(replies) != len(cases):
            raise RuntimeError("unexpected session transcript")
        if reject:
            if activated.get("error", {}).get("code") != "branch.required":
                raise RuntimeError(activated)
            return
        if not activated["ok"] or bool(activated["data"]["lock"].get("saveBranch")) != bool(enabled):
            raise RuntimeError(activated)
        if {m for m, _, _ in cases} != set(specs):
            raise RuntimeError("missing vector")
        for (method, args, expected), reply in zip(cases, replies):
            if not isinstance(expected, dict):
                expected = {"value": expected}
            if not reply["ok"] or reply["data"]["result"] != expected or reply["data"].get("fallback"):
                raise RuntimeError((method, args, expected, reply))

    session([])
    # Providing the policy (not only intercepting the base service) also
    # requires a private campaign. Resolution rejects before guest execution.
    hook = manifest.pop("hooks")
    requirements = manifest.pop("requires")
    manifest["provides"] = {API: dict(version="1.0.0", structured={method:spec})}
    (project/"src/main.ts").write_text("function init():number { return 0; }\n"+
        alternate.replace("function alternate(", "function "+method+"(")+"\n", encoding="utf8")
    package()
    session([EXT], reject=True, select_provider=True)
    if provider_source is not None:
        manifest["provides"][API]["structured"] = specs
        manifest["requires"] = {"capabilities":["vk.save.branch@1"]}
        (project/"src/main.ts").write_text("function init():number { return 0; }\n"+provider_source+"\n", encoding="utf8")
        package()
        session([EXT], select_provider=True)
    del manifest["provides"]
    manifest.update(hooks=hook, requires=requirements)
    (project/"src/main.ts").write_text("function init():number { return 0; }\n"+alternate+"\n",
                                       encoding="utf8")
    package()
    session([EXT], reject=True)
    manifest["requires"]["capabilities"] = ["vk.save.branch@1"]
    package()
    session([EXT])
    session([])
    if profiles:
        profiles.mkdir(parents=True, exist_ok=False)
        for name, enabled in (("stock", []), ("replacement", [EXT])):
            root = profiles/name
            shutil.copytree(library, root/"library")
            shutil.copyfile(trust, root/"trust.json")
            (root/"profile.json").write_text(encoded(dict(base="pal4.base", enabled=enabled)))
            subprocess.run([host, "apply", root/"library", root/"trust.json", root/"profile.json",
                            root/"profile.lock"], timeout=60, check=True, stdout=subprocess.DEVNULL)
            lock = json.loads((root/"profile.lock").read_bytes())
            if bool(lock.get("saveBranch")) != bool(enabled):
                raise RuntimeError("profile branch mismatch")
    print("PASS:", api, "signed vectors, provider/hook branch denial, replacement, restored base")
