"""Port the offline v4 rules from the exact RW archive. No native payload or room discovery."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

from catalog import verify_archive

TOOLS = Path(__file__).resolve().parents[1]
ID = "lab.parallel"
API = "parallel.rules"
MODULE_HASH = "119408750e89097a2fc79b44fb89ad2fa248acaaf77c90f5a3d3333c14a496a8"
SCHEMA = {"capacity":"i32", "self":"string", "peers":"json", "text":"string"}
POLICY = """
function init(): number { return 0; }
function policy(q: {capacity:number, self:string, peers:unknown, text:string}) {
  const peers = readPeers(q.peers, q.self, q.capacity);
  return { capacity:validCapacity(q.capacity), chat:validChat(q.text),
           members:peers === null ? null : peers.map(display) };
}
"""


def write(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2), encoding="utf8")


def project(folder, archive):
    original = verify_archive(archive, "beifeng7p.parallel")
    with zipfile.ZipFile(archive) as package:
        source = package.read("bin/helper/net/protocol.js")
    if hashlib.sha256(source).hexdigest() != MODULE_HASH:
        raise ValueError("not the reviewed protocol")
    js = source.decode("utf8").replace("\r\n", "\n")
    # Select only the pure validators. The reference and port receive identical test vectors.
    constants = [re.search("^const "+key+" = .+$", js, re.M)[0]
                 for key in ("MAX_CAPACITY","validCapacity","validId")]
    signatures = {"display":"row:any", "hasFields":"value:any, fields:string[]",
                  "validChat":"text:string", "readPose":"value:any",
                  "readPeers":"value:unknown, self:string, capacity:number"}
    functions = [re.search(r"^function "+name+r"\(.*?^\}", js, re.M|re.S)[0] for name in signatures]
    reference = "\n".join(constants + functions)
    translated = reference.replace("= n =>", "= (n:number) =>").replace("= id =>", "= (id:unknown) =>")
    for key, args in signatures.items():
        translated = re.sub(r"function "+key+r"\([^)]+\)", "function "+key+"("+args+")", translated)
    # ES2020, no Node Buffer. Once the v4 check limits text to 120 Unicode code points,
    # the maximum length is 480 UTF-8 bytes. Explicitly count the bytes for clarity.
    translated = translated.replace("Object.hasOwn(value, field)", "Object.prototype.hasOwnProperty.call(value, field)")
    translated = translated.replace("Buffer.byteLength(text)", "utf8Length(text)")
    translated += """
function utf8Length(text:string):number {
  let bytes=0;
  for (const ch of text) {
    const n=ch.codePointAt(0)!;
    bytes += n<128 ? 1 : n<2048 ? 2 : n<65536 ? 3 : 4;
  }
  return bytes;
}
""" + POLICY
    (folder/"src").mkdir(parents=True)
    (folder/"src/main.ts").write_text(translated, encoding="utf8")
    (folder/"content").mkdir()
    write(folder/"content/session.json", {"format":1,"service":"network.session"})
    write(folder/"mod.json", dict(format=1, id=ID, role="extension", version=original["version"],
          hostApi="^1.0.0", entry="src/main.ts", resources={"network/session":"content/session.json"},
          requires={"capabilities":["network.session"]}, provides={API:dict(version="1.0.0",multi=False,
          structured=dict(policy={"input":SCHEMA,"output":{"capacity":"bool","chat":"bool","members":"json"}}))}))
    return reference


def vectors():
    peer = dict(id="0123456789abcdefabcd", scene="M01_1", actor=3, action=6, x=1.5, y=-2, z=0, yaw=0.4)
    default = dict(capacity=2, self="0"*20, peers=[peer], text="月下见")
    for n in range(1,10):
        yield dict(default, capacity=n)
    for text in ["", "前空格 ", "\x07", "你"*120, "你"*121, "🌙"*120, "\u200e", "很高兴认识你"]:
        yield dict(default, text=text)
    for change in [dict(id="0"*20),dict(id="x"*20),dict(action=7),dict(actor=-1),
                   dict(scene="A"*32),dict(x=1e6),dict(yaw=101),dict(extra=True),dict(scene="")]:
        yield dict(default, peers=[dict(peer,**change)])
    seven = [dict(peer, id=f"{i:020x}") for i in range(1,8)]
    for peers in (None,[],[peer,peer],seven,seven+[peer]):
        yield dict(default, capacity=8, peers=peers)


def verify(args):
    out, host = args.out, args.host
    out.mkdir(parents=True,exist_ok=False)
    js = project(out/"project",args.archive)
    cases=list(vectors())
    oracle = js + """
const cases=JSON.parse(require('node:fs').readFileSync(0,'utf8'));
console.log(JSON.stringify(cases.map(q=>({
  capacity:validCapacity(q.capacity), chat:validChat(q.text),
  members:readPeers(q.peers,q.self,q.capacity)?.map(display)??null
}))));
"""
    expected=json.loads(subprocess.check_output(["node","-e",oracle],input=json.dumps(cases).encode()))
    library=out/"library"
    library.mkdir()
    shutil.copyfile(args.official/"library/pal4.base.p4mod",library/"pal4.base.p4mod")
    with tempfile.TemporaryDirectory() as tmp:
        key=Path(tmp)/"lab.pem"
        public=subprocess.check_output(["node",TOOLS/"sign.cjs","keygen",key],text=True).strip()
        subprocess.run([sys.executable,"-B",TOOLS/"build.py",out/"project",library/(ID+".p4mod"),
                        "--host",host,"--key",key],check=True,stdout=subprocess.DEVNULL)
    base=json.loads((args.official/"trust.json").read_bytes())["pal4.base"]
    write(out/"trust.json",{"pal4.base":base,ID:public})
    profile=dict(base="pal4.base",enabled=[ID])
    write(out/"profile.json",profile)
    unapproved=subprocess.run([host,"plan",library,out/"trust.json",out/"profile.json"],capture_output=True)
    if not unapproved.returncode or json.loads(unapproved.stdout)["error"]["code"]!="capability.missing":
        raise ValueError("no explicit capability was granted")
    # A private test profile. No production settings are changed; no sockets opened here.
    profile["capabilities"]=["network.session"]
    write(out/"profile.json",profile)
    plan=json.loads(subprocess.check_output([host,"plan",library,out/"trust.json",out/"profile.json"]))["data"]
    write(out/"lock.json",plan["lock"])
    write(out/"plan.json",plan)
    commands=[dict(op="activate",profile=profile,request="test")]
    commands.extend(dict(op="service.json",api=API,handler="policy",version="^1.0.0",value=case) for case in cases)
    commands.extend([dict(op="activate",profile=dict(base="pal4.base",enabled=[]),request="off"),commands[1]])
    transcript=subprocess.check_output([host,"session",library,out/"trust.json"],
        input=b"".join(json.dumps(c).encode()+b"\n" for c in commands))
    _,active,*rows=map(json.loads,transcript.splitlines())
    if not active["ok"] or not rows[-2]["ok"] or rows[-1].get("error",{}).get("code")!="service.unavailable":
        raise ValueError((active,rows[-2:]))
    for i,(value,row) in enumerate(zip(expected,rows[:-2],strict=True)):
        if row.get("data",{}).get("result")!=value:
            raise ValueError((i,value,row))
    result=dict(id=ID,protocolSource=MODULE_HASH,cases=len(cases),disabled="service.unavailable",
                lock=plan["lockSha256"],scope="offline policy, not RW network compatibility")
    write(out/"rules.json",result)
    print(json.dumps(result))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("out","host","official","archive"):
        p.add_argument("--"+name,type=Path,required=True)
    verify(p.parse_args())
