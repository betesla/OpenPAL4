"""Copy a named original DAT unchanged into a fresh private slot directory."""
import argparse, hashlib, json, shutil, struct
from pathlib import Path

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--slot',type=int,default=2);a=p.parse_args()
    if a.slot<0 or a.slot>99:raise ValueError('slot range')
    source=a.source.resolve(strict=True);data=source.read_bytes()
    if data.startswith(b'P4LAY'):raise ValueError('only cold original DAT; layered save not accepted')
    size=struct.unpack_from('<i',data)[0]
    if size<0 or size>256 or len(data)<4+size+52:raise ValueError('invalid original header')
    name=data[4:4+size].decode('gbk');header=struct.unpack_from('<13I',data,4+size)
    out=a.out.resolve();out.mkdir(parents=True,exist_ok=False);(out/'save').mkdir();target=out/'save'/f'{a.slot}.dat';target.write_bytes(data)
    report={'source':str(source),'slot':a.slot,'sha256':hashlib.sha256(data).hexdigest(),'headerLocation':name,'story':header[9],'arenaRecordId':header[11],'copiedUnchanged':target.read_bytes()==data,'money':'not inspected','position':'not inspected'}
    (out/'receipt.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf8');print(json.dumps(report,ensure_ascii=False))
if __name__=='__main__':main()
