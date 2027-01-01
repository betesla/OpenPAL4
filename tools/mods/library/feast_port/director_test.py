"""Exercise each actual signed TS director through the headless game host."""
from pathlib import Path
import argparse,json,subprocess

def run(root,host):
    profile=json.loads((root/'profile.json').read_bytes())
    owner=profile['enabled'][0]
    filename = 'profile.lock' if (root/'profile.lock').exists() else 'lock.json'
    lock=json.loads((root/filename).read_bytes())
    if not __debug__:raise RuntimeError("Run director_test without -O")
    modern=lock['packages'][owner]['version'] in ('1.4.0','1.4.1','1.4.2','1.4.3','1.4.4','1.4.5','1.4.6','1.4.7','1.1.0')
    salon=lock['packages'][owner]['version'] in ('1.4.6','1.4.7')
    seats=salon or lock['packages'][owner]['version']=='1.4.5'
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
        if lock['packages'][owner]['version'] in ('1.4.3','1.4.4','1.4.5','1.4.6','1.4.7'):
            snapshot['settings']=lock['settings'][owner]
        if modern and owner=='beifeng7p.dance_stage':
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
                models={x['id']:x['model'] for x in table['scene.spawn']['actors']}
                assert models['viewer']=='dfv' and models['viewer3']=='dtv'
                if seats:
                    # No dance track at the table. Never expose the cutaway.
                    assert 'scene.patch' not in event(14) and state['eyes']
                    seated=event(13);assert seated['actor.attach']['carrier']=='viewer'
                    if salon:
                        assert models['interior']=='salon'
                        assert seated['camera.look']['target']['role']=='item0'
                        assert seated['camera.look']['ms']<seated['actor.attach']['ms']
                    else:assert seated['camera.look']['eye']==table['camera.look']['eye']
                    event(kind='timer')
                else:
                    mask=event(14)['scene.patch']['actors']
                    assert mask==[{'role':'viewer','hidden':True},{'role':'viewer3','hidden':False}]
                    seated=event(13);assert seated['actor.attach']['carrier']=='viewer3'
                    event(kind='timer');event(14)
                # Restore a full cup for the original double-drink case.
                refill=event(13);assert refill['actor.attach']['carrier']=='server'
                event(kind='timer')
                drink=event(11)
                assert 'actor.attach' in drink
                if seats and not salon:assert drink['camera.look']['eye']==table['camera.look']['eye']
                elif modern:assert drink['camera.look']['target']['role']=='item0'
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
                    if lock['packages'][owner]['version'] in ('1.4.2','1.4.3','1.4.4','1.4.5','1.4.6','1.4.7'):
                        assert plan['audio.gain']['percent']==state['volume']
                        assert plan['actor.spring']['strength']==state['strength']
                        before=state['volume'];lower=event(5);assert lower['audio.gain']['percent']==max(0,before-5)
                        if lock['packages'][owner]['version'] in ('1.4.3','1.4.4','1.4.5','1.4.6','1.4.7'):assert lower['settings.persist']=={'op':'settings.persist','key':'music_volume','value':state['volume']}
                        before=state['volume'];assert event(6)['audio.gain']['percent']==min(100,before+5)
                        before=state['strength'];lower=event(7);assert lower['actor.spring']['strength']==max(0,before-5)
                        if lock['packages'][owner]['version'] in ('1.4.3','1.4.4','1.4.5','1.4.6','1.4.7'):assert lower['settings.persist']=={'op':'settings.persist','key':'strength','value':state['strength']}
                        before=state['strength'];assert event(8)['actor.spring']['strength']==min(140,before+5)
                    assert event(0)['audio.pause']['paused']
                    assert not event(0)['audio.pause']['paused']
                    if seats and n%2:
                        swap=event(14)
                        assert swap['scene.patch']['actors']==[{'role':'viewer','hidden':True},{'role':'viewer3','hidden':False}]
                    tip=event(1)
                    if seats:
                        assert tip['fx.emit']['from']['role']==('viewer3' if n%2 else 'viewer')
                        assert (tip['camera.look']['eye']==table['camera.look']['eye'])==(n%2==0)
                        assert 'scene.patch' not in event(14)  # gesture lease
                    assert tip['wallet.reserve']['amount']==10
                    if modern:assert tip['fx.emit']['kind']=='burst'
                    event(kind='timer')
                    event(kind='end')
                assert 'scene.close' in event(15)
                if lock['packages'][owner]['version']=='1.4.7':
                    # Real enter / invite / pledge; do not inject a lineup or patch state.
                    position=[-96.35,1.1,233.45]
                    event(kind='move');event(0);event(1)
                    position=second;event(kind='move')
                    invited=event(0)['scene.spawn']['actors']
                    guest=next(x['model'] for x in invited if x['id']=='companion')
                    event(12);batch=event(0)
                    for _ in range(40):
                        event(kind='timer',timer='ready')
                        col=next((int(x['id'][4:]) for x in batch['scene.spawn']['actors']
                                  if x['id'].startswith('slot') and x['model']==guest),None)
                        if col is not None:break
                        batch=event(6)
                    assert col is not None and state['pledged'] and state['guest']==0
                    event(col)
                    assert event(7)['wallet.reserve']['amount']==1000
                    assert 'wallet.cancel' in event(1) and state['guest']==0
                    event(7);booked=event(0)
                    assert 'wallet.commit' in booked and state['guest']==state['guestSeat']==-1 and not state['pledged']
                    assert any(x['id']=='solo0' and x['model']==guest for x in booked['scene.spawn']['actors'])
                    finished=event(kind='end')
                    assert 11 not in slots and not any(x['id']=='companion' for x in finished['scene.spawn']['actors'])
                    assert 'scene.close' in event(15)
            op('activate',request='off',profile=dict(base='pal4.base',enabled=[]))
        finally:proc.stdin.close()
    assert proc.returncode==0
    (root/'receipts.json').write_text(json.dumps(records,ensure_ascii=False),'utf8')
    print(owner,len(records),'events passed')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--root',type=Path,required=True);p.add_argument('--host',type=Path,required=True)
    args=p.parse_args();run(args.root,args.host)
