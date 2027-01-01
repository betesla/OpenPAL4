"""Only retrieve short, directly referenced gameplay SFX; never an audio archive."""
from assets import ef,options,RELEASES,check,HERE,sha
import convert
import json
import re
from pathlib import Path
import urllib.parse


def approved(rec):
    return bool(re.fullmatch(r'gamedata/palsound/w[def][0-9]{3}\.wav',rec['path'].lower())
                and 44<=rec['size']<=1024*1024)


def evidence(args,release):
    m=ef.tagged_manifest(args.cache,release,True)
    sounds={Path(f['path']).name.lower():f for f in m['files'] if approved(f)}
    refs={}
    for rec in m["files"]:
        path=rec["path"]
        if path.lower().endswith("/pal4db.db"):
            tables=convert.parse(ef.tagged_source(args.cache,release,rec,True))["tables"]
            for key in ("Monster","Role"):
                t=tables[key]
                for row in t["rows"]:
                    for field,value in zip(t["fields"],row):
                        if field["name"].startswith("SOUND_WOUNDED") and str(value).lower() in sounds:
                            refs[str(value).lower()]=[path,key,field["name"],row[0]]
        if not path.lower().endswith(".eft"):continue
        file=args.workspace/"cache"/rec["sha256"]
        if not file.is_file():continue
        raw=ef.checked(rec,file.read_bytes()).lower()
        if b'playsound3dtask' not in raw:continue
        for key in sounds:
            marker=b"attr_sound3d_soundfile"+len(key).to_bytes(4,"little")+key.encode()
            if marker in raw:refs.setdefault(key,[path,"PlaySound3DTask","Attr_Sound3D_SoundFile"])
    return sounds,refs


def main():
    p=options()
    p.add_argument("--fetch",action="store_true")
    args=p.parse_args()
    check(not args.workspace.resolve().is_relative_to(HERE.parents[3]),"private output only")
    for key in args.ids:
        r=RELEASES[key]
        sounds,refs=evidence(args,r)
        print(key,len(refs),"explicit SFX; not approved:",sorted(sounds.keys()-refs.keys()),flush=True)
        (args.workspace/(key+"-sfx.json")).write_bytes(convert.dump(refs))
        for name,source in refs.items():
            rec=sounds[name]
            file=args.workspace/"cache"/rec["sha256"]
            if not file.exists() and args.fetch:
                check(approved(rec) and source,"missing skill event evidence")
                raw=ef.checked(rec,ef.fetch(ef.tag_base(r)+urllib.parse.quote(rec["path"]),rec["size"]))
                check(raw[:4]==b'RIFF' and raw[8:12]==b'WAVE',"not original game SFX")
                file.write_bytes(raw)
            if file.exists():ef.checked(rec,file.read_bytes())


if __name__=="__main__":
    main()
