"""Extract the signed, textual AS subset; do not open the music module."""
import json
from pathlib import Path
import re
from assets import check,sha,ef,RELEASES

RELEASE=RELEASES["dbqw.foam_2nd_v26"]


def materialize(cache,dest):
    result={}
    dest.mkdir(exist_ok=False,parents=True)
    for rec in ef.tagged_manifest(cache,RELEASE,True)["files"]:
        path=rec["path"]
        if not re.fullmatch(r"gamedata/editdata/script/(?:[mq]\d\d\.cs|script\.cs|worldmap\.csb)",path.lower()):continue
        stem=Path(path).stem.lower()
        check(stem not in result,"duplicate source module")
        raw=ef.tagged_source(cache,RELEASE,rec,True)
        check(raw.startswith(b"// Structured") and b"\0" not in raw,"not script source")
        # A .csb extension is not sufficient: worldMap in this tag is AS text.
        text=raw.decode("gbk").replace("\r\n","\n")
        check(not any(k in text for k in ("#include","#pragma")),"unexpected compiler directives")
        body=text.encode("utf8")
        check(len(body)<=768<<10,"source too large")
        (dest/(stem+".as")).write_bytes(body)
        result[stem]=dict(source=path,sha256=rec["sha256"],converted=sha(body),
                          bytes=len(body),functions=len(re.findall(r"(?m)^(void|string)\s+\w+\(",text)))
    check(len(result)==36 and sum(v["bytes"] for v in result.values())<=6<<20,"module inventory")
    return result


if __name__=="__main__":
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("cache",type=Path)
    p.add_argument("out",type=Path)
    args=p.parse_args()
    print(len(materialize(args.cache,args.out)),"source modules")
