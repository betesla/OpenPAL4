"""Verify navigation releases offline; optional CLI resolves real signed packages and settings."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import sys
import zipfile

from waypoint_extract import extract, serialize, records, ROUTE

HERE = Path(__file__).resolve().parents[1]
FOX, CLICK, LEADER = 'aither.fox_waypoints', 'walktools.click_move', 'aither.town_leader'


def load(path):
    return json.loads(path.read_text(encoding='utf8'))


def require(condition, reason):
    if not condition:
        raise RuntimeError(reason)


def verify(baseline, original):
    index = load(baseline/'sources.json')['entries']
    for name in (FOX, CLICK, LEADER):
        src = (HERE if (HERE/name/'mod.json').is_file() else baseline)/name
        meta = load(src/'mod.json')
        for field in ('author', 'name'):
            require(meta[field] == index[name][field], f'{name}: {field} drift')
        if meta['version'] != index[name]['version']:
            origin = meta['origin']
            require(origin['id'] == name and all(origin[k] == index[name][k] for k in
                    ('version', 'author', 'sha256', 'sourceKey')), f'{name}: unverified edition')
            require(tuple(map(int, meta['version'].split('.'))) >
                    tuple(map(int, origin['version'].split('.'))), f'{name}: edition rollback')
        for key, path in meta['resources'].items():
            doc = load(src/path)
            if key == 'navigation/waypoints':
                sample = 'Route{ "L","Q14L", L"entry L", "evL", {0,0,0},{},90,0,10,Quest::none,0,false }'
                parsed, = records(sample, 'Route', ROUTE)
                require([parsed[k] for k in ('world','room','label','event')] == ['L','Q14L','entry L','evL'],
                        'wide string prefix damaged data')
                portals = [r for r in doc['routes'] if r.get('portal') and r['world'] == 'Q14']
                require([(r['room'], r['event']) for r in portals if r['label'] == '入口 · Q14L'] ==
                        [('LN01','ev_Q14_LN01_2'), ('Q14B','ev_Q14_Q14B_20')], 'missing Q14L labels')
                require([r['event'] for r in portals if r['room'] == 'Q14L'] ==
                        ['ev_Q14_Q14L_2', 'ev_Q14_Q14L_3'], 'missing Q14L exits')
                require(len(doc['routes']) == 1807 and len(doc['transits']) == 87, 'route count')
                require(sum(bool(r.get('portal')) for r in doc['routes']) == 530, 'portal count')
                require([r['command']['function'] for r in doc['routes'] if 'command' in r] ==
                        ['func7002', 'func2004', 'func7019', 'func2006'], 'trial branch lost')
                require('vk.save.branch@1' in meta['requires']['capabilities'], 'requires isolated save')
                if original:
                    require(serialize(extract(original)) == (src/path).read_text(encoding='utf8'), 'route drift')
            elif key == 'interaction/leader':
                require(len(doc['worlds']) == 14 and sum(map(len, doc['stories'].values())) == 108 and
                        doc['plotAnchors'][0]['world'] == 'Q13', 'incomplete leader handoff')
            elif key == 'navigation/click':
                require(len(meta['settings']) == 8 and doc['toggle'] == 'Ctrl+Alt+M', 'missing movement option')
                require(all(doc[k] == k for k in meta['settings']), 'unused movement option')
            else:
                raise RuntimeError('unrecognized navigation key: ' + key)
        if original and name != LEADER:
            package = original/(name+'.zip')
            require(sha256(package.read_bytes()).hexdigest() == index[name]['sha256'], name + ': source mismatch')
            with zipfile.ZipFile(package) as archive:
                fields = json.loads(archive.read('mod.json'))['panel'][0]['fields']
            require(set(meta['settings']) == {f['id'] for f in fields}, 'original setting keys')
            for f in fields:
                default = f['default'] if f['id'] != 'speed_multiplier' else round(f['default']*10)
                require(default == meta['settings'][f['id']]['default'], 'setting default ' + f['id'])
    print('navigation catalog/data OK')


def resolve(args):
    sys.path.insert(0, str(args.baseline))
    from assemble import profile
    for suffix, ids, settings in [
        ('normal', [LEADER], {}),
        ('walk', [CLICK], {CLICK: {'speed_multiplier': 15, 'auto_detour': False}}),
        ('waypoints', [FOX], {FOX: {'open_waypoints': ''}}),
        ('combo', [FOX, CLICK, LEADER], {FOX: {'open_waypoints': 'Ctrl+J'}})
    ]:
        lock = profile(args.host, args.base, args.dist, args.out/suffix, ids, settings)['lock']
        for name, key in [(FOX, 'navigation/waypoints'), (CLICK, 'navigation/click'), (LEADER, 'interaction/leader')]:
            require(lock['resources'].get(key) == (name if name in ids else None), suffix + ': provider ' + name)
        for name, values in settings.items():
            for field, value in values.items():
                require(lock['settings'][name][field] == value, suffix + ': ' + field)


def receipts(path):
    log = path.read_text(encoding='utf8', errors='replace')
    require('navigation cancelled:' not in log and 'navigation transit expired' not in log, 'navigation failed')
    for event in (r'navigation loaded rows=1807 transits=87 click=1', r'navigation menu portals=0 rows=[1-9]',
                  r'navigation landed M01/1 event=ev_M01_1_7', r'navigation walk goal=', r'navigation walk arrived'):
        require(re.search(event, log), 'missing game receipt: ' + event)
    print('M01 combo game receipts OK')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--baseline', type=Path, default=HERE)
    cli.add_argument('--original', type=Path, help='verified ZIPs and pinned upstream source tables')
    for option in ('host', 'base', 'dist', 'out', 'log'):
        cli.add_argument('--' + option, type=Path)
    args = cli.parse_args()
    verify(args.baseline, args.original)
    if args.host:
        if not all((args.base, args.dist, args.out)):
            cli.error('host needs --base --dist --out')
        resolve(args)
    if args.log:
        receipts(args.log)
