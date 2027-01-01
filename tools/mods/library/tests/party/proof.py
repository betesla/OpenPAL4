"""Fail-closed checks for completed real M01 route logs. No player or platform calls."""
from fixture import ORIGINAL, PIN, need
import re

LINE='shizi.four_party'
DEMO='shizi.pal3_battle_demo'
SKIP='aither.battle_skip'
CASES={'four':LINE,'three':LINE,'defer':LINE,'solo':LINE,'timeline':DEMO,'manual':DEMO,'restore':DEMO,
       'skip':SKIP,'cancel':SKIP}
FOUR='b73ef8cb73bbff9b093a4d972d167461914e6737317c27cc4f6d8102d6528bcc'
def source(case):
    return PIN if case in ('solo','skip','cancel') else FOUR
def check_stage(rows,case):
    expected=1 if source(case)==PIN else 4
    roster=[1001+i for i in range(expected)]
    seats=roster[:3] if case=='three' else roster
    # ObserveInput iterates Roster.Players(), including reserves! Only a staged player's
    # live model has an animation and an active action facet. Manager registration is not enough.
    frames=[r for r in rows if r.get('application_state_id')==3 and r.get('actors') and 1<=r['system_phase']<=5]
    need(frames,'no active encounter')
    def active(r):
        return sorted(a['record_id'] for a in r['actors'] if a['player'] and a['animation'] and
                      a['facet_state'] and a['action_progress'] is not None)
    first=frames[0]
    actors=[x for x in first['actors'] if x['player']]
    need(sorted(a['record_id'] for a in actors)==roster,'wrong team in registry')
    need(len({a['actor'] for a in first['actors']})==len(first['actors']),'duplicate actor')
    enemies=[x for x in first['actors'] if not x['player']]
    need(len(enemies)==2 and all(x['record_id']==2501 and x['hp']==30 for x in enemies),'not the two stock M01 2501s')
    initial=[f for f in frames if f['system_phase'] in (1,2)]
    need(any(active(f)==seats for f in initial),'no simultaneous lineup: '+str([active(f) for f in initial[:4]]))
    if case=='three':
        need(all(1004 not in active(f) for f in initial),'fourth unexpectedly staged at opening')
    for x in actors:
        _,level,hp,maxhp,mp,maxmp,rage=ORIGINAL[x['record_id']-1001]
        need([x['hp'],x['mp'],x['rage']]==[hp,mp,rage],f"opening HP, MP or rage changed: {x}")
        need(x['stats'][0]>=hp and x['stats'][2]>=mp and x['stats'][3]>0,'invalid basic stats')
        if x['record_id']==1001:
            need(x['equipment_definitions']==[3501,0,3586,0,0,0],'lost opening weapon/robe')
        else: need(not any(x['equipment']),'unexpected equipment on original reserve')
    acted=sorted({a['record_id'] for f in frames for a in f['actors'] if a['player'] and
                   (a['turn_count']>0 or f.get('control_actor')==a['actor'])})
    advanced=sorted({a['record_id'] for f in frames for a in f['actors'] if a['player'] and
                     (a['action_progress'] or 0)>0})
    if case not in ('timeline','manual','skip'):
        need(acted,'no ordinary native combat actions')
        need(set(seats)<=set(advanced),'no ATB movement for each staged member: '+str(advanced))
    need(not any(r.get('event','').startswith(('test_player_health','test_monster_health')) for r in rows),
         'forced HP changes not accepted')
    return {'roster':roster,'staged':seats,'acted':acted,'advanced':advanced,
            'initial':[{k:x[k] for k in ('record_id','hp','mp','rage','equipment_definitions','animation')}
                       for x in sorted(actors,key=lambda a:a['record_id'])]}

def behaviour(case,text):
    need(not any(s in text for s in ('battle.framework rollback','formation.control disabled',
         'interaction policy disabled','battle.director missing effect','battle.director effect rejected',
         'battle.director cleanup','battle.director motion skipped')),'rollback or failed effect')
    selected=CASES[case]
    data={}
    if selected==LINE:
        n=3 if case=='three' else 4
        need(f'formation.control loaded owner={LINE} seats={n}' in text,'wrong initial lineup')
        if case in ('four','defer'):
            need('formation.control stage layout seats=4 roster=4' in text,'no four-seat layout')
        else:need('formation.control stage layout seats=4' not in text,'unexpected four-seat layout')
        changed=re.findall(r'formation\.control changed owner=[^\r\n]+',text)
        if case=='defer':
            need(len(changed)==1 and 'input=F10 seats=3 deferred=1' in changed[0],'not a single deferred F10')
            data['deferred']=changed[0]
        else:need(not changed,'unrequested lineup toggle')
    if selected==SKIP:
        events=re.findall(r'interaction combat (prompt phase=[1-5]|(?:confirmed|cancelled|native victory) rank=\d+)',text)
        need(events and events[0].startswith('prompt phase=') and text.count('interaction combat prompt')==1,
             'missing or repeated skip prompt')
        need(events[1:]==(['confirmed rank=4','native victory rank=4'] if case=='skip' else ['cancelled rank=4']),
             'wrong skip decision: '+str(events))
        data['interaction']=events
    else:need('interaction combat ' not in text,'unexpected skip')
    if selected==DEMO:
        need(text.count('battle.director open owner=')==1 and
             'battle.director open owner='+DEMO+' allies=4 enemies=2' in text,'director roster')
        if case=='restore':
            need(text.count('battle.framework cancel')==1 and 'battle.director commit' not in text
                 and 'battle.director paid' not in text,'failed cancellation')
        else:
            need('battle.framework cancel' not in text,'director unexpectedly yielded')
            commit=re.findall(r'battle\.director commit turns=(\d+) rating=(\d+) result=(\d+)',text)
            need(len(commit)==1 and int(commit[0][0])>0 and commit[0][2]=='1','not one committed victory')
            turns,rating,_=map(int,commit[0])
            need(rating==max(1,5-turns//8),'wrong director rating')
            events=re.findall(r'battle\.director event ([^\r\n]+)',text)
            need(any('普攻' in e and '→' in e for e in events),'no real director attack')
            clips=re.findall(r'battle\.director motion target=([0-3]) clip=([\w-]+) hold=',text)
            need(clips,'no applied party animation')
            data.update(turns=turns,rating=rating,events=events,clips=[list(x) for x in clips],
                        effects=re.findall(r'battle\.director effect (\w+) actor=',text))
    else:need('battle.director open' not in text,'unexpected director')
    return data

def audit(case,folder,profile,android,expected_seed):
    from compare_battle import inspect,events
    basic=inspect(folder,profile,android)
    need(basic['source']==source(case) and basic['combatSeed']==expected_seed,'wrong fixture or seed')
    logs=folder if android else folder/'logs'
    rows=events(logs/'combat-inputs.jsonl')
    evidence=check_stage(rows,case)
    path=logs/'runtime.log'
    trace=behaviour(case,path.read_text('utf8',errors='replace'))
    if CASES[case]==DEMO:
        from timeline.accept import evidence as check
        check(path,'cancel' if case=='restore' else 'victory',[],False,None,None)
    before,after=basic['before'],basic['after']
    for record in (before,after):
        need(sorted(x['role'] for x in record['players'])==evidence['roster'],'team changed on field')
    paid=after['money']-before['money']
    xp={str(r['role']):r['experience'] for r in after['players']}
    for r in before['players']:xp[str(r['role'])]-=r['experience']
    need(paid>0 and any(x>0 for x in xp.values()),'no real native victory rewards')
    if case=='skip':
        need(paid==20 and xp=={'1001':30},'rank 4 must settle two unmultiplied 2501 rewards')
    return dict(case=case,route=basic,party=evidence,trace=trace,moneyDelta=paid,xpDelta=xp)

def parity(one,two):
    for name in ('case','route','moneyDelta','xpDelta'):
        need(one[name]==two[name],'different PC/device '+name)
    for key in ('roster','staged','initial'):
        need(one['party'][key]==two['party'][key],'different PC/device '+key)
    for key in ('turns','rating'):
        need(one['trace'].get(key)==two['trace'].get(key),'different PC/device '+key)
