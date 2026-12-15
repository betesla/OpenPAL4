"""Run real giShowPoetry callbacks in the hidden Windows player and audit source XML.

This is a bounded SDK script fixture after actual archive loading, not natural
story progression. Both layouts must reveal, pause, fade and resume their callers.
"""
import argparse
import json
from pathlib import Path, PureWindowsPath
import re
import shutil
import struct
import xml.etree.ElementTree as ET
from PIL import Image
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest


def source_geometry(path):
    letters = {}
    def visit(node, parent):
        props = {p.get('Name'): p.get('Value') for p in node.findall('Property')}
        values = [float(n) for n in re.findall(r'[-+]?(?:\d*\.)?\d+(?:[eE][-+]?\d+)?', props['UnifiedAreaRect'])]
        assert len(values) == 8
        x,y,w,h = parent
        left,top,right,bottom = [values[i]*parent[2+(i%4//2)] + values[i+1] for i in range(0,8,2)]
        width,height = right-left,bottom-top
        if 'UnifiedMaxSize' in props:
            maximum = [float(n) for n in re.findall(r'[-+]?(?:\d*\.)?\d+', props['UnifiedMaxSize'])]
            width = min(width, maximum[0]*w+maximum[1])
            height = min(height, maximum[2]*h+maximum[3])
        box = [x+left,y+top,width,height]
        if re.fullmatch(r'No\d\d', node.get('Name')):
            letters[node.get('Name')] = (box,props['Image'])
        for child in node.findall('Window'):
            visit(child, box)
    visit(ET.parse(path).getroot().find('Window'), [0,0,800,600])
    assert len(letters) == 28
    return letters


def run(build, baseline, original, output, width=800, height=600):
    build,baseline,original,output = (Path(p).resolve() for p in (build,baseline,original,output))
    assert not output.exists()
    sources=[baseline/name for name in ('config.cfg','pal4.set','gamedata/ui.cpk','save/0.dat')]
    hashes={str(p):digest(p) for p in sources}
    output.mkdir(parents=True)
    case=output/'player';install=clone(baseline,case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe',install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat','png'):
        shutil.copy2(baseline/f'save/0.{suffix}',install/f'save/0.{suffix}')
    config=bytearray((install/'config.cfg').read_bytes())
    for name,value in (('width',width),('height',height),('fullscreen',0)):
        token=name.encode();assert config.count(token)==1
        struct.pack_into('<i',config,config.index(token)+len(token),value)
    (install/'config.cfg').write_bytes(config)
    receipt=launch(case,'poetry');game=receipt['gameplay'];runtime=install/'runtime'
    assert game['scope']=='actual native giShowPoetry with RmlUi'
    assert game['waiting_layouts']==2 and game['line_pauses']==8 and game['nonwaiting_calls']==2
    for flag in ('exact_opacity_floats','replacement_timer_cancelled','missing_resource_recovered','normal_owner_retired'):
        assert game[flag],flag
    assert game['bounded_script_fixture'] and not game['natural_story_entry']
    assert 'Native audio startup: master=0; automated=1' in (case/'stdout.log').read_text(encoding='utf-8')
    trace=[json.loads(line) for line in (runtime/'poetry-alpha.jsonl').read_text(encoding='utf-8').splitlines()]
    assets={}
    for path in (original/'imagesets').glob('*.imageset'):
        root=ET.fromstring(path.read_bytes());assets[root.get('Name')]=(path,root)
    checked_pixels=0;source_hashes={}
    for index in (0,1):
        xml=original/f'layouts/PoetryWindow{index}.xml';source_hashes[str(xml)]=digest(xml)
        letters=source_geometry(xml)
        geometry=json.loads((runtime/f'poetry-geometry-{index}.json').read_text(encoding='utf-8'))
        assert geometry['index']==index
        for i,box in enumerate(geometry['letters']):
            expected=letters[f'No{i+1:02}'][0]
            assert all(abs(a-b)<.02 for a,b in zip(box,expected)),(index,i,box,expected)
        rows=[row for row in trace if row['index']==index]
        assert len(rows)>1200 and any(all(a==1 for a in row['alpha']) for row in rows)
        assert all(len(row['alpha'])==28 and all(0<=a<=1 for a in row['alpha']) for row in rows)
        for letter in (7,14,21,28):
            held=[row for row in rows if row['letter']==letter and row['paused']]
            assert 1.45<=len(held)/60<=1.55,(index,letter,len(held))
            assert all(row['alpha']==held[0]['alpha'] for row in held)
        if (width,height)==(800,600):
            frame=Image.open(runtime/f'poetry-{index}-pause-7.png').convert('RGB')
            for i in range(7):
                box,image=letters[f'No{i+1:02}']
                match=re.fullmatch(r'set:(\S+) image:(\S+)',image);assert match
                path,root=assets[match[1]];source_hashes[str(path)]=digest(path)
                glyph=next(n for n in root if n.get('Name')==match[2])
                x,y,w,h=(int(glyph.get(k)) for k in ('XPos','YPos','Width','Height'))
                atlas=path.with_name(PureWindowsPath(root.get('Imagefile')).name);source_hashes[str(atlas)]=digest(atlas)
                pixels=Image.open(atlas).convert('RGBA').crop((x,y,x+w,y+h))
                assert [w,h]==box[2:]
                for py in range(1,h-1):
                    for px in range(1,w-1):
                        if all(pixels.getpixel((px+dx,py+dy))[3]==255 for dx in (-1,0,1) for dy in (-1,0,1)):
                            assert frame.getpixel((round(box[0])+px,round(box[1])+py))==pixels.getpixel((px,py))[:3],(index,i,px,py)
                            checked_pixels+=1
    if (width,height)==(800,600):assert checked_pixels>50
    assert hashes=={str(p):digest(p) for p in sources}
    result=dict(status='passed',scope='Windows giShowPoetry ordinary view and original XML/images',frame_size=[width,height],
                gameplay=game,source_files_unchanged=True,source_hashes=hashes,poetry_source_hashes=source_hashes,
                geometry_letters=56,alpha_trace_rows=len(trace),source_opaque_pixels_checked=checked_pixels,
                executable_sha256=digest(install/'OpenPAL4-RmlUi.exe'),receipt=str(case/'acceptance.json'),
                receipt_sha256=digest(case/'acceptance.json'),all_ui_migrated=False)
    (output/'acceptance.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(result),flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('build','baseline','original','output'):parser.add_argument('--'+name,required=True)
    parser.add_argument('--width',type=int,default=800);parser.add_argument('--height',type=int,default=600)
    args=parser.parse_args();run(args.build,args.baseline,args.original,args.output,args.width,args.height)
