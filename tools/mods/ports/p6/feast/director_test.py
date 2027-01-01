"""Exercise each actual signed TS director through the headless game host."""
from pathlib import Path
import argparse,json,subprocess

def run(root,host):
    profile=json.loads((root/'profile.json').read_bytes())
    owner=profile['enabled'][0]
    lock=json.loads((root/'lock.json').read_bytes())
    if not __debug__:raise RuntimeError("Run director_test without -O")
    modern=lock['packages'][owner]['version'] in ('1.4.0','1.1.0')
    first=[-96.35,1.1,233.45];second=[-25.95,7.5,314.25];far=[500,1,500]
    position=first
    def op(operation,**kwargs):
        proc.stdin.write(json.dumps(dict(op=operation,**kwargs)).encode()+b'\n')
        proc.stdin.flush()
        reply=json.loads(proc.stdout.readline())
        if not reply['ok']:raise RuntimeError(str(reply)[:500])
        return reply['data']
    state={};slots={};records=[]
    def event(button=-1,kind='choice',balance=50000,timer='idle',ms=20000,near=False):
        nonlocal state,slots
        if kind=='choice':
            value=op('ui.action',owner=owner,handler='press',value=button)['result']
            button=slots[value]
        snapshot=dict(event=kind,state=state,button=button,timer=timer,seed=len(records)+5,
                      balance=balance,ms=ms,paused=False,position=position,nearNpc=near)
        if modern and owner=='local.feast':
            snapshot.update(actors=[dict(kind='npc',role='4041',handle='example')],samples=[])
        data=op('service.json',api='scene.director',version='^1.0.0',owner=owner,handler='direct',value=snapshot)
        result=data['result']
        assert data['provider']==owner
        state=result['state']
        commands={c['op']:c for c in result['commands']}
        slots={b['slot']:b['id'] for b in commands['ui.present']['buttons']}
        records.append(dict(snapshot=snapshot,result=result))
        return commands
    with subprocess.Popen([host,'session',root/'library',root/'trust.json'],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        try:
            assert json.loads(proc.stdout.readline())['ok']
            op('activate',request='test',profile=profile,lock=lock)
            event(kind='enter')
            if owner=='local.trio':
                one=event(0)['scene.spawn']['actors']
                two=event(0)['scene.spawn']['actors']
                assert len(one)==len(two)==3 and one[1]['model']==two[0]['model']
                if modern:
                    focus=event(3)
                    assert focus['camera.look']['target']['role']=='solo1'
                    assert focus['scene.patch']['actors'][0]['path'][1][3]==-51
                    assert event(3)['scene.patch']['reset'] is True
                trio=event(1)
                assert trio['scene.spawn']['track']=='t2'
                if modern:assert trio['fx.emit']['kind']=='burst'
                event(kind='end');event(2)
                assert not any(c['op'].startswith('wallet.') for r in records for c in r['result']['commands'])
            else:
                if modern:
                    position=far
                    event(kind='move');event(0);assert state['mode']=='lobby'
                    event(kind='move',near=True);event(0,near=True);assert state['mode']=='room' and 1 not in slots
                    event(15);position=first;event(kind='move')
                event(0);event(1)
                if modern:
                    assert 'scene.spawn' not in event(0) and state['guestSeat']==0
                    position=second;event(kind='move')
                table=event(0)
                if modern:assert table['scene.patch']['hide']==['example']
                assert state['mode']=='table'
                drink=event(11)
                assert 'actor.attach' in drink
                if modern:assert drink['camera.look']['target']['role']=='item0'
                event(kind='timer')
                pour=event(13)
                assert 'actor.attach' in pour
                if modern:assert pour['fx.emit']['kind']=='line'
                event(kind='timer')
                for n in range(1,6):
                    lineup=event(n-1)
                    if modern:
                        assert 'hit.bind' in lineup and 'scene.patch' not in event(0,ms=10)
                        assert not state['picks']
                        event(kind='timer',timer='ready')
                    step=event(0)
                    if modern:
                        path=step['scene.patch']['actors'][0]['path']
                        assert abs(path[1][3]-path[0][3])==32
                    first=state['line'][0]
                    rotated=event(6)
                    if modern:
                        assert sum(r['id'].startswith('out') for r in rotated['scene.spawn']['actors'])==5
                        event(kind='timer',timer='ready')
                    assert state['line'][0]==first and len(set(state['line']))==6
                    for i in range(1,n):event(i)
                    if n==5:
                        event(5);assert len(state['picks'])==5
                    assert 'wallet.reserve' not in event(7,balance=0)
                    offer=event(7)
                    if modern:assert 'hit.clear' in offer
                    price=offer['wallet.reserve']['amount']
                    assert 10*n<=price<=1000*n
                    assert 'wallet.cancel' in event(1)
                    event(7)
                    plan=event(0)
                    assert plan['scene.spawn']['track']=='t'+str(n-1) and 'wallet.commit' in plan
                    assert sum(a['id'].startswith('solo') for a in plan['scene.spawn']['actors'])==n
                    assert event(0)['audio.pause']['paused']
                    assert not event(0)['audio.pause']['paused']
                    tip=event(1)
                    assert tip['wallet.reserve']['amount']==10
                    if modern:assert tip['fx.emit']['kind']=='burst'
                    event(kind='timer')
                    event(kind='end')
                assert 'scene.close' in event(15)
            op('activate',request='off',profile=dict(base='pal4.base',enabled=[]))
        finally:proc.stdin.close()
    assert proc.returncode==0
    (root/'receipts.json').write_text(json.dumps(records,ensure_ascii=False),'utf8')
    print(owner,len(records),'events passed')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=Path,default=Path('I:/PAL4/objs/mod-s4/p8/feast'))
    p.add_argument('--host',type=Path,default=Path('I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'))
    args=p.parse_args()
    for case in ('trio','festival'):run(args.root/case,args.host)
