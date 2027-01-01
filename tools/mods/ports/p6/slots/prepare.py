"""Generate isolated, native-round-tripped P6 slots; never overwrite a directory."""
import argparse, hashlib, json, subprocess
from pathlib import Path

def main():
    p=argparse.ArgumentParser()
    for key in ('tool','data','wine','chenzhou','flight','output'):p.add_argument('--'+key,type=Path,required=True)
    a=p.parse_args();root=a.output.resolve();root.mkdir(parents=True,exist_ok=False);save=root/'save';save.mkdir(); result={}
    cases=[(12,a.wine,['-85','-3','-70','-1','-','-','-']),
           (13,a.chenzhou,['-96.35','1.11','233.45','50000','Q04','CN11','-']),
           (14,a.flight,['-1995','-182','4668','-1','-','-','-'])]
    for slot,source,params in cases:
        source=source.resolve(strict=True);target=save/(str(slot)+'.dat');original=hashlib.file_digest(source.open('rb'),'sha256').hexdigest()
        run=subprocess.run([str(a.tool),str(a.data),str(source),str(target),*params],capture_output=True,text=True,encoding='utf8',check=True)
        check=subprocess.run([str(a.tool),str(a.data),str(target),'inspect'],capture_output=True,text=True,encoding='utf8',check=True)
        if slot==12 and ('source world=M10 area=1' not in check.stdout or 'wine item3253=99' not in check.stdout):raise ValueError('wrong wine source')
        if original!=hashlib.file_digest(source.open('rb'),'sha256').hexdigest():raise ValueError('source changed')
        result[str(slot)]={'source':str(source),'sourceSha256':original,'outputSha256':hashlib.file_digest(target.open('rb'),'sha256').hexdigest(),'nativeWrite':run.stdout,'nativeRead':check.stdout}
    (root/'receipt.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
    print(json.dumps(result,ensure_ascii=False,indent=2))
if __name__=='__main__':main()
