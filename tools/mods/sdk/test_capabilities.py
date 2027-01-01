"""Generate SDK files; build and run signed TS and freestanding C guests. No game."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
TOOLS = HERE / 'tools' if (HERE / 'tools/build.py').is_file() else HERE.parent
TS = """
function init():number {return 0;}
function resume(input:Pal4ScopeInput):Pal4ScopeReply {
    const version:Pal4CapabilityTable["vk.rules.database@2"]["version"]=2;
    const cap:Pal4Capability="vk.scope@1";
    const budget:Pal4CapabilityTable[typeof cap]['budget']=64;
    return {commands:[{op:"story.resume",branch:budget>0 && input.sequence>0},
                      {op:"after",id:"next",events:1}]};
}
function experiment(input:Pal4Actor):Pal4SceneCommand[] {
    const binding:Pal4Anchor={role:input.role,bone:0};
    return [{op:"scene.patch",sample:[{handle:input.handle,bone:0}]},
            {op:"fx.emit",from:binding,kind:"burst",ms:450,count:5},
            {op:"camera.look",eye:binding,target:[1,2,3]},
            {op:"hit.bind",role:input.role,id:2}];
}
function direct(input:Pal4SceneInput):Pal4SceneReply {
    return {state:input.state,commands:[{op:"ui.present",buttons:[{id:1,text:"OK"}]},
            {op:"wallet.reserve",amount:1,id:"test"},{op:"wallet.cancel"}]};
}
"""
C = r"""
_Static_assert(PAL4_CAP_VK_RULES_DATABASE_2_VERSION == 2, "wrong ordered schema version");
_Static_assert(PAL4_CAP_VK_RULES_DATABASE_1_BUDGET == 4096, "legacy rules budget");
_Static_assert(PAL4_CAP_VK_RULES_DATABASE_2_BUDGET == 24576, "ordered suite budget");
_Static_assert(PAL4_CAP_VK_SCOPE_1_BUDGET == 64, "unexpected event budget");
_Static_assert(PAL4_CAP_VK_POSE_SAMPLE_1_BUDGET == 32, "pose batch limit");
_Static_assert(sizeof(PAL4_SCENE_FX_EMIT)==8, "scene operations");
int init(void){return 0;}
PAL4_JSON_WORKSPACE()
PAL4_JSON_EXPORT(resume) {
    if (!input || length <= 0) return -1;
    PAL4_JSON_LITERAL("{\"commands\":[{\"op\":\"" PAL4_SCOPE_STORY_RESUME "\",\"branch\":true},"
                      "{\"op\":\"" PAL4_SCOPE_AFTER "\",\"id\":\"next\",\"events\":1}]}");
}
"""


def run(*args):
    p = subprocess.run(args, capture_output=True, timeout=90)
    if p.returncode:
        raise RuntimeError((p.stdout + p.stderr).decode('utf8','replace')[:1500])
    return p.stdout


def write(path, value):
    path.write_text(json.dumps(value, indent=2), encoding='utf8')


def check_sdk(root, caps):
    if json.loads((root/'capabilities.json').read_bytes()) != caps:
        raise ValueError("capability catalog mismatch")
    ts = (root/'pal4.d.ts').read_text(encoding='utf8')
    c = (root/'pal4.h').read_text(encoding='utf8').splitlines()
    for key, row in caps.items():
        symbol = 'PAL4_CAP_' + re.sub('[^A-Z0-9]', '_', key.upper())
        line, = [x for x in ts.splitlines() if x.startswith('  readonly "' + key + '":')]
        if f'#define {symbol} "{key}"' not in c:
            raise ValueError(key)
        for name, value in row.items():
            val = json.dumps(value, ensure_ascii=False)
            macro = re.sub('([A-Z])', r'_\1', name).upper()
            if f'readonly {name}: {val}' not in line or f'#define {symbol}_{macro} {val}' not in c:
                raise ValueError(f'missing {key}.{name}')


def main(args):
    root = args.out.resolve()
    root.mkdir(parents=True)
    lib = root/'library'
    lib.mkdir()
    host = args.host.resolve()
    caps = json.loads(run(host,'capabilities'))['data']
    run('node',TOOLS/'capability_sdk.cjs',host,root/'sdk')
    check_sdk(root/'sdk', caps)
    shutil.copyfile(args.base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
    trust = {'pal4.base': json.loads((args.base/'trust.json').read_bytes())['pal4.base']}
    profile = dict(base='pal4.base',enabled=[])
    with tempfile.TemporaryDirectory(dir=root) as temp:
        key = Path(temp)/'test.pem'
        public = run('node',TOOLS/'sign.cjs','keygen',key).decode().strip()
        for ext, source in [('ts',TS),('c',C)]:
            owner = 'example.scope' + ext
            profile['enabled'].append(owner)
            project = root / owner
            (project/'src').mkdir(parents=True)
            filename = 'src/main.'+ext
            (project/filename).write_text(source,encoding='utf8')
            mod = dict(format=1,role='extension',version='1.0.0',hostApi='^1.0.0',id=owner,
                       requires=dict(capabilities=['vk.scope@1','vk.story.await@1']),
                       events={'story.await':'resume'})
            mod['entry' if ext=='ts' else 'wasmSource'] = filename
            write(project/'mod.json',mod)
            sdk = root/(owner+'-sdk')
            run(sys.executable,'-B',TOOLS/'build.py',project,lib/(owner+'.p4mod'),
                '--key',key,'--host',host,'--clang',args.clang.resolve(),'--sdk',sdk)
            trust[owner] = public
            check_sdk(sdk,caps)
        # Exporting extra IDE hints cannot change the signed bytes of old projects.
        legacy = root/'legacy'
        (legacy/'src').mkdir(parents=True)
        write(legacy/'mod.json',dict(format=1,id='example.legacy',role='extension',
              version='1.0.0',hostApi='^1.0.0',wasmSource='src/main.c'))
        (legacy/'src/main.c').write_text('int init(void){return 0;}',encoding='utf8')
        for index, extra in enumerate(([],['--sdk',root/'legacy-sdk'])):
            run(sys.executable,'-B',TOOLS/'build.py',legacy,root/f'legacy{index}.p4mod',
                '--key',key,'--host',host,'--clang',args.clang.resolve(),*extra)
        check_sdk(root/'legacy-sdk',caps)
        if (root/'legacy0.p4mod').read_bytes() != (root/'legacy1.p4mod').read_bytes():
            raise ValueError('SDK export changed package bytes')
    bad = root/'bad'
    shutil.copytree(root/'example.scopets',bad)
    (bad/'src/main.ts').write_text(TS.replace('wallet.cancel','wallet.invalid'),encoding='utf8')
    p = subprocess.run(['node',TOOLS/'compile.cjs',bad,root/'invalid-stage','--host',host],
                       capture_output=True,timeout=60)
    if not p.returncode or b'wallet.invalid' not in p.stderr:
        raise ValueError('bad scene operation was not diagnosed: '+str(p.stderr[:400]))
    write(root/'trust.json',trust)
    write(root/'profile.json',profile)
    plan = json.loads(run(host,'plan',lib,root/'trust.json',root/'profile.json'))['data']
    write(root/'lock.json',plan['lock'])
    requests = [dict(op='activate',profile=profile,request='sdk',lock=plan['lock'])]
    for owner in profile['enabled']:
        requests.extend(dict(op='scope.emit',owner=owner,event='story.await',scope='sdk',
                             snapshot={},close=closing) for closing in (False,True,True))
    payload = ''.join(json.dumps(r)+'\n' for r in requests).encode()
    p = subprocess.run([host,'session',lib,root/'trust.json'],input=payload,capture_output=True,timeout=45)
    replies = list(map(json.loads,p.stdout.splitlines()))
    if p.returncode or len(replies)!=len(requests)+1 or not all(r['ok'] for r in replies):
        raise RuntimeError(str([r for r in replies if not r['ok']])[:800]+str(p.stderr[:300]))
    results = []
    for i, (req, reply) in enumerate(zip(requests[1:],replies[2:])):
        data = reply['data']['results']
        expected = dict(branch=True,sequence=2 if i%3==1 else 1,completed=['next'] if i%3==1 else [])
        if data != {req['owner']:expected}:
            raise ValueError(data)
        results.append(data)
    receipt = dict(hostSha256=hashlib.sha256(host.read_bytes()).hexdigest(),capabilities=sorted(caps),
                   lockSha256=plan['lockSha256'],legacyArchiveIdentical=True,invalidCommandRejected=True,events=results)
    write(root/'receipt.json',receipt)
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('host','base','clang','out'):
        parser.add_argument('--'+option,required=True,type=Path)
    main(parser.parse_args())
