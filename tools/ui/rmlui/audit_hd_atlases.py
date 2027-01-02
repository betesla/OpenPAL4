"""Audit the kit against *all* original UI imagesets and the CPK directory."""
import argparse
from collections import defaultdict
import csv
from io import StringIO
import json
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile

from hd_live_art import kit_key
from pack_hd_ui import kit_data, load_json
from deploy_runtime_assets import digest


def stock_paths(entries):
    parts = {}
    for line in entries.read_text(encoding='utf-8-sig').splitlines():
        key, parent, kind, leaf = line.split('\t')
        parts[key] = parent, kind, leaf.strip('"')
    paths = set()
    for key, (_, kind, _) in parts.items():
        if kind != 'file':
            continue
        names = []
        while key != '0':
            key, _, leaf = parts[key]
            names.append(leaf)
        paths.add('/'.join(reversed(names)).lower())
    return paths


def original_keys(original, paths):
    keys = set()
    for name in sorted(p for p in paths if p.endswith('.imageset')):
        path = original/name
        if not path.is_file():
            raise ValueError('export missing stock definition: '+name)
        root = ElementTree.parse(path).getroot()
        for node in root.findall('Image'):
            keys.add(root.attrib['Name']+'|'+node.attrib['Name'])
    return keys


def write_csv(path, headings, rows):
    with path.open('w', encoding='utf-8-sig', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(headings)
        writer.writerows(rows)


def audit(kit, original, entries, ui, output):
    stock = stock_paths(entries)
    old = original_keys(original, stock)
    manifest = load_json(ui/'manifest.json')
    atlas = manifest['texture_atlas']
    if atlas['kit_sha256'] != digest(kit):
        raise ValueError('deployment and kit do not match')
    bound = {**atlas['frame_bindings'], **atlas['live_bindings']}
    pages = defaultdict(set)
    index = {k:page for k,page,*_ in (line.split('\t') for line in
             (ui/'sprites/atlas.txt').read_text(encoding='ascii').splitlines())}
    for item in manifest['project_images']:
        if isinstance(item.get('source'), str) and item['source'] in bound:
            pages[item['source']].add(index[item['file']])
    sprites = {kit_key(k):v['file'].removeprefix('../') for k,v in load_json(ui/'sprite-map.json').items()}
    for k in atlas['live_bindings']:
        pages[k].add(index[sprites[atlas['live_sources'].get(k,k)]])
    links = defaultdict(set)
    with ZipFile(kit) as archive:
        root, _, rows = kit_data(archive)
        prefix = root+'08 无字图集/'
        members = list(csv.DictReader(StringIO(archive.read(prefix+'图集与贴图清单.csv').decode('utf-8-sig'))))
        actual = {s.removeprefix(prefix+'ui/') for s in archive.namelist()
                  if s.startswith(prefix+'ui/') and s.lower().endswith(('.png','.dds','.jpg','.tga'))}
        if actual != {r['相对路径'] for r in members}:
            raise ValueError('unlisted or missing kit textures')
        for name in archive.namelist():
            if name.startswith(prefix+'ui/layouts/') and name.endswith('.xml'):
                for node in ElementTree.fromstring(archive.read(name)).iter('Window'):
                    for prop in node.findall('Property'):
                        value = prop.get('Value','')
                        if value.startswith('set:'):
                            links[kit_key(value)].add(Path(name).stem+':'+node.get('Name',''))
    output.mkdir(parents=True, exist_ok=True)
    additions = sorted(rows.keys()-old)
    details = []
    counts = defaultdict(int)
    for k in additions:
        file, _, empty = rows[k]
        if empty:
            status = '透明占位'
        elif k in atlas['frame_bindings']:
            status = '已接入装饰或控件'
        elif k in atlas['live_bindings']:
            status = '已接入无字状态'
        elif k == 'A8000|A8000':
            status = '世界地图，保留原坐标系'
        elif k == 'Abiaoti40|Sample01logo':
            status = '保留项目高清标志'
        elif not links[k]:
            status = '制作包布局未直接引用'
        else:
            status = '未接入，保留项目控件'
        if k in bound and not pages[k]:
            raise ValueError('missing atlas page: '+k)
        counts[status] += 1
        details.append((file,k,status,';'.join(sorted(links[k])),';'.join(bound.get(k,[])),';'.join(sorted(pages[k]))))
    write_csv(output/'new-slices.csv',['图集','新增资源键','处理','包内布局引用','项目绑定','物理页'],details)
    inventory = []
    for row in members:
        file = row['相对路径']
        new = file.lower() not in stock
        keys = [k for k in additions if rows[k][0]==file]
        note = ('旧版备份' if file.endswith('_old.png') else
                '无独立定义，已用高清金框九片' if file.endswith('PanelPrize_frame.png') else
                '世界地图' if file.endswith('/A8000.png') else
                '新增框图' if new and set(keys)&bound.keys() else '其他新增' if new else '原路径')
        inventory.append((file,note,row['宽'],row['高'],row['坐标文件'],len(keys),
                          sum(rows[k][2] for k in keys),len(bound.keys()&set(keys))))
    write_csv(output/'textures.csv',['文件','分类','宽','高','定义文件','新增键','其中占位','其中已接入'],inventory)
    return dict(files=len(inventory), new_files=sum(r[1]!='原路径' for r in inventory),
                stock_keys=len(old), kit_keys=len(rows), missing_original=len(old-rows.keys()),
                new_keys=len(additions), status=dict(counts))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('kit','original','entries','ui','output'):
        parser.add_argument('--'+arg, type=Path, required=True)
    print(json.dumps(audit(**vars(parser.parse_args())), ensure_ascii=False))
