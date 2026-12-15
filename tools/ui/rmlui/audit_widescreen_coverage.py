"""Compare measured RmlUi rectangles with historical injection intentions.

Read-only review tool: never applies rules or declares visual/gameplay parity.
Differences include intentional redesigns and must be reviewed, not suppressed.
"""
import argparse
import csv
import json
from collections import Counter
from pathlib import Path
from project_paths import RMLUI_ASSETS


def audit(assets,geometry,rules,width,height):
    source=json.loads((assets/'source-map.json').read_text(encoding='utf-8'))
    by_id={row['id']:row for row in source}
    with geometry.open(encoding='utf-8') as stream:
        measured=list(csv.DictReader(stream,delimiter='\t'))
    history=json.loads(rules.read_text(encoding='utf-8'))
    scale=min(width/800,height/600)
    pad_x,pad_y=(width-800*scale)/2,(height-600*scale)/2
    wide=width/height>4/3
    profiles=[]
    def resolve_control(window_name):
        page,_,name=window_name.partition('/')
        return [row for row in source
                if row['layout'].casefold()==(page+'.xml').casefold()
                and row['name'] in (name,window_name)]
    for profile in history['profiles']:
        results=[]
        # Rules affect local window positions. A child's screen rectangle also
        # includes adjustments of any ruled ancestors (notably battle avatars).
        local_rules={rule['window_name'].split('/')[-1]:rule for rule in profile['rules']}
        def shift(rule):
            if not wide:return 0
            mode=rule['horizontal_mode']
            if mode in ('left_edge','stretch_between_edges'):return -pad_x
            if mode=='right_edge':return pad_x
            if mode=='offset_by_padding_factor':return pad_x*rule['horizontal_padding_factor']
            if mode=='preserve':return 0
            raise ValueError('unknown historical horizontal mode: '+mode)
        for rule in profile['rules']:
            # Export file casing and the runtime's explicit layout prefix can
            # differ. Resolve a unique source file, retaining exact control names.
            candidates=resolve_control(rule['window_name'])
            result={'id':rule['id'],'control':rule['window_name'],'mode':rule['horizontal_mode']}
            if len(candidates)!=1:
                result['status']='source-missing-or-ambiguous';results.append(result);continue
            original=candidates[0]
            live=[row for row in measured if row['layout']==original['layout'] and row['control']==original['name']]
            if len(live)!=1:
                result['status']='measurement-missing';results.append(result);continue
            row=live[0]
            if row['visible']!='1':
                result['status']='hidden-needs-runtime-review';results.append(result);continue
            x,y,w,h=original['absolute_box'];mode=rule['horizontal_mode']
            expected=[x*scale+pad_x,y*scale+pad_y,w*scale,h*scale]
            expected[0]+=shift(rule)
            if wide and mode=='stretch_between_edges':expected[2]+=2*pad_x
            if wide:expected[1]+=rule['widescreen_y_offset']*scale
            ancestor=by_id.get(original['parent_id']);inherited=[]
            while ancestor:
                parent_rule=local_rules.get(ancestor['name'].split('/')[-1])
                if parent_rule:
                    expected[0]+=shift(parent_rule)
                    if wide:expected[1]+=parent_rule['widescreen_y_offset']*scale
                    inherited.append(parent_rule['window_name'])
                ancestor=by_id.get(ancestor['parent_id'])
            actual=[float(row[key]) for key in ['x','y','width','height']]
            delta=[a-e for a,e in zip(actual,expected)]
            result.update(source_layout=original['layout'],ruled_ancestors=inherited,actual=actual,historical_expected=expected,delta=delta,
                          status='aligned-geometry' if max(map(abs,delta))<=1 else 'difference-needs-review')
            results.append(result)
        triggers=resolve_control(profile['trigger_window_name'])
        trigger_source={'status':'resolved' if len(triggers)==1 else 'source-missing-or-ambiguous',
                        'candidate_count':len(triggers)}
        if len(triggers)==1:
            trigger_source.update(layout=triggers[0]['layout'],control=triggers[0]['name'])
        profiles.append({'id':profile['id'],'trigger':profile['trigger_window_name'],
                         'trigger_source':trigger_source,
                         'pillarbox_policy':profile['pillarbox_policy'],'rules':results,
                         'status':'preservation-policy-needs-visual-review' if not results else 'measured'})
    counts=Counter(row['status'] for profile in profiles for row in profile['rules'])
    trigger_counts=Counter(profile['trigger_source']['status'] for profile in profiles)
    return {'viewport':[width,height],'historical_profiles':len(profiles),'rule_counts':dict(counts),
            'trigger_source_counts':dict(trigger_counts),
            'acceptance':'review evidence only; intentional differences, clipping, dynamic overlays and input require separate checks',
            'profiles':profiles}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets',type=Path,required=True)
    parser.add_argument('--geometry',type=Path,required=True)
    parser.add_argument('--rules',type=Path,default=RMLUI_ASSETS/'widescreen_rules.json')
    parser.add_argument('--size',required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args();width,height=map(int,args.size.split('x'))
    result=audit(args.assets,args.geometry,args.rules,width,height)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(result['rule_counts'],ensure_ascii=False))
