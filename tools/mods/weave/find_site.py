"""Search an engine's offline ABI catalog. Never guess addresses or overloads."""
import argparse
import json
from pathlib import Path


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("catalog",type=Path)
    cli.add_argument("query",help="ID or case-insensitive qualified name fragment")
    cli.add_argument("--shared",action="store_true",help="require PC and Android inputs")
    cli.add_argument("--channel",help="print a mod.json hook for one exact match")
    cli.add_argument("--handler",default="handle")
    cli.add_argument("--limit",type=int,default=20)
    args=cli.parse_args()
    matches=[r for r in json.loads(args.catalog.read_bytes())["functions"]
             if (args.query in (r["id"],r["autoId"]) or args.query.casefold() in r["signature"].casefold())
             and (not args.shared or {"windows","android"}.issubset(r["platforms"]))]
    if args.channel:
        if len(matches)!=1:cli.error(f"{len(matches)} matches: select one ID first")
        if args.channel not in matches[0]["sites"]:cli.error("channel unavailable")
        phase="replace" if args.channel=="replace" else "after" if args.channel in ("exit","result") else "before"
        print(json.dumps(dict(matches[0]["sites"][args.channel],phase=phase,handler=args.handler),indent=2))
    else:
        print(json.dumps({"total":len(matches),"matches":[
             {k:r[k] for k in ("id","autoId","signature","return","platforms","source","line")} |
             {"channels":list(r["sites"])} for r in matches[:max(1,args.limit)]]},indent=2))


if __name__=="__main__":
    main()
