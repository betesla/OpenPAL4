"""Migrate the registered field observer without changing battle or dialogue identity."""
from hashlib import sha256
from pathlib import Path

def upgrade_observer(source):
    text=source.replace("\r\n","\n").replace("\r","\n")
    fn="function director(x:any):any{"
    begin="    const roles=x.actors.filter("
    end='    if(x.action==="inset")'
    if any(text.count(k)!=1 for k in (fn,begin,end)):
        raise ValueError("unexpected director boundaries")
    first,i,j=map(text.index,(fn,begin,end))
    if not first<i<j or sha256(text[i:j].encode()).hexdigest()!="3bfbb3ff3e686d55e7c61cf466befde39204c436a9cde510e58a61deb684dc6c":
        raise ValueError("unrecognized legacy observer")
    helper=Path(__file__).with_name("observer.ts").read_text("utf8").rstrip()
    return (text[:first]+helper+"\n"+text[first:i]+
            "    const hero=fieldObserver(x,s,story,cycle);\n"
            "    if(!hero)return {state:s,yield:true};\n"+text[j:])
