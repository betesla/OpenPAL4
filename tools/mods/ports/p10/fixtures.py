"""Independent gameplay probes. Only public signed resources and exported scripts."""
from pathlib import Path
import argparse, hashlib, json, shutil, subprocess, sys, zipfile

TOOLS=Path(__file__).resolve().parents[2]
def require(pass_,msg):
    if not pass_:raise RuntimeError(msg)
def read(p):return json.loads(p.read_bytes())
def save(p,v):p.write_text(json.dumps(v,ensure_ascii=False,indent=2),encoding="utf8")
def run(*args):
    r=subprocess.run(args,capture_output=True)
    require(not r.returncode,(r.stderr or r.stdout)[:1100])
    return json.loads(r.stdout)["data"]

def make(a):
    build=TOOLS/"build.py"
    if a.seal:
        seal=read(a.seal/"seal.json")["files"]
        require(hashlib.file_digest(a.host.open("rb"),"sha256").hexdigest()==seal["windows/pal4_mod.exe"]["sha256"],"host drift")
        with zipfile.ZipFile(a.seal/"author/sdk.zip") as z:
            for f in ("build.py","compile.cjs","wasm.py","sign.cjs","capability_hints.py","capability_sdk.cjs"):
                require((TOOLS/f).read_bytes()==z.read("tools/"+f),"tool drift")
    root=a.out
    root.mkdir(parents=True,exist_ok=False)
    stock=a.db/"off"
    keys=read(stock/"trust.json")
    packages={"pal4.base":stock/"library/pal4.base.p4mod"}
    def add(owner,resources,caps,ts=None):
        project=root/"src"/owner
        (project/"content").mkdir(parents=True)
        files={}
        for i,(k,spec) in enumerate(resources.items()):
            files[k]=f"content/chunk{i}.json"
            save(project/files[k],spec)
        manifest=dict(format=1,id=owner,version="1.0.0",role="extension",hostApi="^1.0.0",
                      requires=dict(capabilities=["vk."+c+"@1" for c in caps]),resources=files)
        if ts:
            (project/"src").mkdir()
            manifest.update(entry="src/main.ts",provides={"battle.rewards":dict(version="1.0.0",multi=True,
                methods=["identity"],structured={"prize":{"input":"json","output":"json"}})})
            (project/"src/main.ts").write_text("function init(): number { return 0; }\nfunction identity(v: number): number { return v; }\n"+ts,encoding="utf8")
        save(project/"mod.json",manifest)
        pkg=root/(owner+".p4mod")
        keys[owner]=run(sys.executable,"-B",build,project,pkg,"--host",a.host,"--key",a.key)["publicKey"]
        packages[owner]=pkg

    flat,rate,invalid="lab.field","lab.merit","lab.veto"
    # The field file and the settlement script have no dependencies on one another.
    add(flat,{"rules/database/field":dict(schema=1,edits=[dict(table="Monster",id=2501,
        set=dict(CA_MAX_HP=17,CA_EXPERIENCE=31))])},["rules.database","growth.layers"])
    policy=dict(schema=1,handler="prize",enemy=2501)
    party=dict(schema=1,persist=1,content=dict(items=[dict(id="seed",kind="material",name="样品",sell=1)]))
    add(rate,{"rules/rewards/merit":policy,"party/merit":party},
        ["battle.rewards","growth.layers","party.persist","party.content"],"""
function prize(ctx: any): any {
    if (ctx.participants.length < 1 || ctx.enemies.length !== 2 || ctx.rank < 0 || ctx.rank > 4) return {invalid: 1};
    if (ctx.mode === "managed") {
        if (ctx.turns < 1 || ctx.rating < 1 || !ctx.units.length) return {invalid: 2};
        return {experience: ctx.rating * 3, money: 7, items:{seed: 1}};
    }
    if (ctx.base.money !== 20 || ctx.base.xp["1001"] !== 30 || !ctx.drops.length) return {invalid: 3};
    return {experiencePct:160,moneyPct:160,items:{seed:2}};
}
""")
    add(invalid,{"rules/rewards/veto":policy},["battle.rewards","growth.layers"],
        "function prize(ctx: any): any { return {money:1,items:{missing:1}}; }\n")
    if a.world:
        owner=read(a.world/"project/mod.json")["id"]
        keys[owner]=read(a.world/"receipt.json")["data"]["publicKey"]
        packages[owner]=a.world/(owner+".p4mod")
    def profile(name,mods,other=None):
        folder=root/name;lib=folder/"library"
        lib.mkdir(parents=True)
        config=dict(base="pal4.base",enabled=[])
        trust=dict(keys)
        available=dict(packages)
        if other:
            config=read(other/"profile.json")
            trust.update(read(other/"trust.json"))
            for k in config["enabled"]:available[k]=other/"library"/(k+".p4mod")
        config["enabled"].extend(mods)
        owners=["pal4.base",*config["enabled"]]
        for k in owners:shutil.copyfile(available[k],lib/(k+".p4mod"))
        save(folder/"profile.json",config)
        save(folder/"trust.json",{k:trust[k] for k in owners})
        applied=run(a.host,"apply",lib,folder/"trust.json",folder/"profile.json",folder/"profile.lock")
        require(applied["active"] and read(folder/"profile.lock")==applied["lock"],"activation")
        save(folder/"result.json",dict(ok=True,data=applied))
        print(name,applied["lockSha256"],flush=True)
    profile("combined",[flat,rate]);profile("off",[]);profile("flat",[flat]);profile("rate",[rate])
    profile("rollback",[flat,rate,invalid])
    if a.world:profile("spawns",[owner,flat,rate])
    if a.battle:profile("managed",[rate],a.battle)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("db","world","battle","key","host","out","seal"):
        p.add_argument("--"+k,type=Path,required=k not in ("battle","world","seal"))
    make(p.parse_args())
