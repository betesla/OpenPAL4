"""Extract only the signed document inventory, with no installer or auto-open action."""
import argparse
import io
import json
from pathlib import Path
import re
import zipfile
from upstream import check,sha,fetch,HERE
from extra_fetch import RELEASES,signed,checked

DOC=next(r for r in RELEASES if r["kind"]=="docs")
ID=DOC["id"]
PREFIX="docs/"+ID+"/"
SUFFIXES={".txt",".doc",".docx",".xlsx",".pdf"}


def name(path):
    for part in path.split("/"):
        check(part and part==part.strip() and not part.endswith(".") and
              not re.search(r'[\x00-\x1f\\:*?"<>|\u202a-\u202e\u2066-\u2069]',part) and
              not re.fullmatch(r"(con|prn|aux|nul|com[0-9]|lpt[0-9])",part.split(".")[0],re.I),
              "unsafe document path: "+path)
    ext=Path(path).suffix.lower()
    check(ext in SUFFIXES,"unapproved document extension")
    return ext


def validate(ext,b):
    check(not b.startswith(b"MZ"),"executable document")
    if ext in (".xlsx",".docx"):
        with zipfile.ZipFile(io.BytesIO(b)) as z:
            check("[Content_Types].xml" in z.namelist() and not any(
                re.search(r"activex|vbaproject|embeddings/|\.(bin|exe|dll|js|vbs)$",n,re.I) for n in z.namelist()),
                "unexpected Office embedded content")
    elif ext==".doc":
        check(b.startswith(bytes.fromhex("d0cf11e0a1b11ae1")) and not any(
            tag.encode("utf-16le") in b for tag in ("VBA","Macros","ObjectPool","Ole10Native")),"unexpected OLE")
    elif ext==".pdf":
        check(b.startswith(b"%PDF-") and not re.search(rb"/(JavaScript|JS|Launch|EmbeddedFile|OpenAction)\b",b),
              "unexpected PDF")


def documents(cache,offline):
    source=cache/(ID+".zip")
    if not source.exists() and not offline:
        blob=fetch(DOC["url"],DOC["size"])
        check(sha(blob)==DOC["sha256"],"source archive drift")
        cache.mkdir(parents=True,exist_ok=True)
        source.write_bytes(blob)
    check(source.stat().st_size==DOC["size"] and sha(source.read_bytes())==DOC["sha256"],"bad documents ZIP")
    with zipfile.ZipFile(source) as z:
        m=signed(DOC,z.read("mod.json"),z.read("mod.sig"))
        check(len(z.infolist())==len(m["files"])+2,"unexpected ZIP entries")
        docs={}
        for f in m["files"]:
            path=f["path"]
            if path=="bin/pal4_docs_installer.dll":continue
            check(path.startswith("gamedata/dbqw_docs/") and 0<f["size"]==z.getinfo(path).file_size<=2<<20,
                  "not an approved document")
            rel=path.removeprefix("gamedata/dbqw_docs/")
            ext=name(rel)
            b=checked(f,z.read(path))
            validate(ext,b)
            docs[rel]=b
        check(len(docs)==len(set(n.casefold() for n in docs))==70,"document inventory mismatch")
        return m,docs


def save(path,value):
    path.write_text(json.dumps(value,ensure_ascii=False,indent=2)+"\n",encoding="utf8")


def build(out,m,docs):
    check(not out.resolve().is_relative_to(HERE.parents[3]),"private output only")
    out.mkdir(parents=True,exist_ok=False)
    project=out/"projects"/ID
    content=project/"content"
    content.mkdir(parents=True)
    mod={k:DOC[k] for k in ("id","author","name","version")}
    mod.update(format=1,role="extension",hostApi="^1.0.0",resources={PREFIX+"index.json":"content/index.json"})
    files=[]
    for i,(path,data) in enumerate(docs.items(),1):
        key=f"{i:04d}"+name(path)
        files.append(dict(path=path,title=Path(path).stem,resource=PREFIX+key,size=len(data),sha256=sha(data)))
        (content/key).write_bytes(data)
        mod["resources"][PREFIX+key]="content/"+key
    save(content/"index.json",dict(schema=1,id=ID,files=files))
    save(project/"mod.json",mod)
    save(out/"sources.json",dict(entries=[dict(DOC,project="projects/"+ID,description=m["description"],files=files)]))


def verify(out,docs,export=None):
    root=out/"projects"/ID
    mod=json.loads((root/"mod.json").read_bytes())
    paths=mod["resources"]
    metadata={k:DOC[k] for k in ("id","author","name","version")}
    check(mod==dict(metadata,format=1,role="extension",hostApi="^1.0.0",resources=paths) and
          len(paths)==71 and paths[PREFIX+"index.json"]=="content/index.json","bad inventory")
    index=json.loads((root/"content/index.json").read_bytes())
    check(index["schema"]==1 and index["id"]==ID and [x["path"] for x in index["files"]]==list(docs),"bad index")
    for i,entry in enumerate(index["files"],1):
        path=entry["path"]
        file=f"{i:04d}"+name(path)
        key=PREFIX+file
        data=docs[path]
        check(entry==dict(path=path,title=Path(path).stem,resource=key,size=len(data),sha256=sha(data))
              and paths[key]=="content/"+file and (root/paths[key]).read_bytes()==data,"bad document "+path)
    check({p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()}==set(paths.values())|{"mod.json"},
          "unexpected extra project file")
    if export:
        check(not export.resolve().is_relative_to(HERE.parents[3]) and
              not export.resolve().is_relative_to(out.resolve()),"separate private export directory required")
        export.mkdir(parents=True,exist_ok=False)
        for path,data in docs.items():
            dest=export/path
            dest.parent.mkdir(parents=True,exist_ok=True)
            check(dest.resolve().is_relative_to(export.resolve()),"external link")
            with dest.open("xb") as f:f.write(data)
    print(ID,len(docs),"documents",sum(map(len,docs.values())),"bytes")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("cache","out"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--export",type=Path)
    p.add_argument("--offline",action="store_true")
    p.add_argument("--verify",action="store_true")
    a=p.parse_args()
    m,docs=documents(a.cache,a.offline)
    if not a.verify:build(a.out,m,docs)
    verify(a.out,docs,a.export)
