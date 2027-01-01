"""Rebuild navigation data from Aither's own v0.3.60 route tables. No DLL execution."""
import argparse
import hashlib
import json
import re
from pathlib import Path

ROUTE = 'world room label event at spawn yaw from to slot value fly notice active portal object visible via command'.split()
TRANSIT = 'stage source world room event function spawn story through then intermediate from to'.split()
SLOTS = dict(none=0, portrait=11, crickets=12, courage=13, phoenix=14, daozhen=15, sword=16, ming=17, yan=18)
COMMANDS = dict(collectWine=dict(item=3253, ensure=99, function='func7002'),
                expireWine=dict(clearTimer=True, function='func2004'),
                collectGems=dict(item=3126, ensure=13, below=13, hide='tip', function='func7019'),
                deliverGems=dict(item=3126, minimum=13, function='func2006'))


def verified(path, digest):
    blob = path.read_bytes()
    if hashlib.sha256(blob).hexdigest() != digest:
        raise ValueError('unexpected upstream source: ' + str(path))
    return blob.decode('utf-8-sig')


def records(source, name, fields):
    for raw in re.findall(r'\b' + name + r'\{((?:[^{}]|\{[^{}]*\})*)\}', source):
        row = re.sub(r'//[^\n]*', '', raw)
        row = row.replace('kCaveApproach', '[1100,67.03,360]').replace('kCaveFacing', '33')
        row = row.replace('{', '[').replace('}', ']').replace('nullptr', 'null')
        # Only an opening literal may have an L prefix. Q14L" ends in data.
        row = re.sub(r'(^|,)\s*L"', r'\1"', row)
        row = re.sub(r'Quest::(\w+)', lambda m: str(SLOTS[m[1]]), row)
        row = re.sub(r'RouteAction::(\w+)', r'"\1"', row)
        row = re.sub(r'(?<=\d)\.f\b', '', row)
        row = re.sub(r'(?<=\d)f\b', '', row)
        try:
            values = json.loads('[' + row.strip().rstrip(',') + ']')
        except ValueError as exc:
            raise ValueError(raw) from exc
        if not (12 if name == 'Route' else 7) <= len(values) <= len(fields):
            raise ValueError(raw)
        yield {k:v for k,v in zip(fields, values) if v is not None and v is not False and v != []}


def extract(folder):
    source = verified(folder/'fox_waypoints.cpp', '6f81579b1ff5fdfc74637226bc0f469f43f3922599951ac6c0845495a5b7ba8b')
    inc = verified(folder/'generated_routes.inc', '2b1da34b19ef20342302c1ecaaca3a0c9703c407ab50b6bed0392a83473d46e0')
    routes = list(records(source.replace('#include "generated_routes.inc"', inc), 'Route', ROUTE))
    transits = list(records(source, 'SceneTransit', TRANSIT))
    for r in routes:
        if r['slot'] == 13 and not r['value']:
            r['leader'] = 0
        if 'command' in r:
            r['command'] = COMMANDS[r['command']]
        if not r['slot'] and not r.get('portal') and r['from'] in (71200,100100) and r['room']=='QN05':
            r['entry'] = dict(slot=13, value=2, function='func1009', notice='进入弟子房即触发五毒兽支线，继续？')
    for t in transits:
        if t['stage'] == 31100:
            t['alternate'] = dict(object='cover03', room='3A', function='func1005', spawn=[-300.4,0.3,465.8])
    blocks = []
    for world, stages in dict(Q06=[91200,101400,120100], Q09=[90100,90800], Q13=[131100],
                             M14=[100200], M15=[130100], M19=[161100], M13=[90300]).items():
        blocks.extend(dict(world=world, stage=s, via=world=='Q09') for s in stages)
    blocks.extend([dict(world='Q06', to=70500), dict(world='Q09', via=True, slot=15, value=2, to=140100),
                   dict(world='M13', slot=15, value=1), dict(world='M13', slot=17, value=2)])
    return dict(format=1, key='open_waypoints', blocks=blocks, transits=transits, routes=routes)


def serialize(data):
    def dump(value):
        return json.dumps(value, ensure_ascii=False, separators=(',',':'))
    return '{\n'+',\n'.join(dump(k)+':'+('[\n'+',\n'.join(map(dump,v))+'\n]' if isinstance(v,list) else dump(v))
                           for k,v in data.items())+'\n}\n'


if __name__ == '__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder',type=Path)
    cli.add_argument('output',type=Path)
    opts=cli.parse_args()
    data=extract(opts.folder)
    print(len(data['routes']), 'routes,', len(data['transits']), 'transits')
    opts.output.write_text(serialize(data),encoding='utf8',newline='\n')
