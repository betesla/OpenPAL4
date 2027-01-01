"""Exercise the pinned old and upgraded real TS reducer with Node 24; no media."""
import argparse
from pathlib import Path
import subprocess
if __package__:
    from .invitation import revise
else:
    from invitation import revise


HARNESS = r"""
const assert=(ok:any,why:string)=>{if(!ok)throw Error(why)};
function test(index:number,pledge:boolean,book:boolean,stop:boolean,seed:number){
    let state:any={}, slots:any[]=[], position=[-96.35,1.1,233.45];
    const g=venue.guests[index], who=cast.find((r:any)=>r.id===g.id).family;
    const buttons=()=>slots.map(b=>b.id);
    const act=(key=-1,event="choice",balance=50000,timer="")=>{
        if(event==="choice"){
            const item=slots.find(b=>b.id===key);
            assert(item && slots.find(b=>b.slot===press(item.slot))===item,"missing or masked button "+key);
        }
        let out=direct({state,position,event,button:key,balance,timer,seed:seed++,ms:24000,
            nearNpc:false,settings:{music_volume:85,strength:100}});
        state=out.state;slots=out.commands.find((c:any)=>c.op==="ui.present").buttons;
        return out.commands;
    };
    const cmd=(a:any[],op:string)=>a.find(c=>c.op===op);
    const roles=(a:any[])=>cmd(a,"scene.spawn").actors;
    const partner=(a:any[])=>roles(a).some((r:any)=>r.id==="companion"&&r.model===g.id);
    const hide=(a:any[],v:boolean)=>a.some(c=>c.op==="scene.patch"&&c.actors?.some((r:any)=>r.role==="companion"&&r.hidden===v));
    function returned(a:any[]){
        const timer=a.find(c=>c.op==="timeline.at"&&c.id==="seated");
        const out=roles(a).find((r:any)=>r.id.startsWith("out")&&r.model===g.id);
        assert(out&&partner(a)&&timer&&timer.ms>1000*out.path.at(-1)[0]&&hide(a,true)&&!buttons().includes(11),"double body");
        const reveal=act(-1,"timer",50000,"seated");
        assert(hide(reveal,false)&&buttons().includes(11)&&!state.returning,"guest return");
    }
    act(-1,"enter");act(0);
    for(let j=0;j<=index;j++)act(1);
    position=[-25.95,7.5,314.25];act(-1,"move");
    assert(partner(act(0)),"initial seating");
    if(pledge)act(12);
    let a=act(0),col=-1,draws=0;
    const family=()=>state.line.map((n:number)=>cast[n].family);
    for(;draws<52;draws++){
        let line=family();assert(line.length===6&&new Set(line).size===6,"duplicate line");
        col=line.indexOf(who);
        if(col!==-1){
            assert(pledge&&!partner(a)&&cast[state.line[col]].id===g.id,"wrong invited costume");
            break;
        }
        a=act(6);
        if(modern)assert(!family().some((v:string)=>line.includes(v)),"redrawn departing identity");
    }
    if(!pledge){assert(col===-1,"uninvited guest");return draws}
    assert(col>=0,"guest never drawn");
    if(modern&&!book&&!stop){
        const prior=family();
        const next=act(6);
        assert(!family().some((v:string)=>prior.includes(v)),"redrawn guest");
        returned(next);return draws;
    }
    const pick=book?col:(col+1)%6;
    act(pick);
    if(modern&&book){
        const before=state.line[pick];
        act(6);assert(state.line[pick]===before,"lost retained pick");
        const others=[0,1,2,3,4,5].filter(n=>n!==pick).slice(0,4);
        for(const n of others)act(n);
        const saved=JSON.stringify(state);
        assert(!cmd(act(6),"scene.spawn")&&JSON.stringify(state)===saved,"five can redraw");
        for(const n of others)act(n);
    }
    assert(!cmd(act(7,"choice",0),"wallet.reserve")&&state.guest===index,"insufficient funds");
    const price=cmd(act(7),"wallet.reserve").amount;
    assert(state.guest===index&&state.pledged&&state.guestSeat===0,"reserved too early");
    assert(cmd(act(1),"wallet.cancel")&&state.guest===index&&state.pledged,"withdraw guest");
    act(7);
    const plan=act(0);
    assert(cmd(plan,"wallet.commit")&&state.paid===price&&state.mode==="show","purchase");
    if(book){
        assert(price===1000&&!partner(plan)&&roles(plan).some((r:any)=>r.id==="solo0"&&r.model===g.id),"selected performer");
        if(modern)assert(state.guest===-1&&state.guestSeat===-1&&!state.pledged,"not released on payment");
    }else{
        returned(plan);
        assert(state.guest===index&&state.pledged,"released non-performer");
    }
    const tip=act(1);
    assert(cmd(tip,"wallet.reserve").amount===10&&cmd(tip,"wallet.commit"),"tip");
    act(-1,"timer",50000,"idle");
    if(stop)act(2);
    const finish=stop?act(2):act(-1,"end");
    const retained=partner(finish)&&buttons().includes(11);
    assert(retained===(!modern||!book),"unexpected return or missing companion");
    if(modern&&book){
        act(8);assert(buttons().includes(1),"freed seat not available");
        act(1);assert(state.guest===0&&state.guestSeat===1&&!state.pledged,"new invitation");
    }
    return draws;
}
for(let i=0;i<3;i++){
    for(const stop of [false,true])test(i,true,true,stop,11+i);
    if(modern){
        test(i,false,false,false,100+i);
        test(i,true,false,false,25+i);
        test(i,true,false,true,37+i);
    }
}
console.log(modern?"PASS: 15 invitation scenarios":"REPRODUCED: six 1.4.6 unintended companion returns");
"""


def verify(raw):
    code=raw.decode("utf8")
    candidate=revise(code)
    for malformed in (code+"\n",candidate,code.replace("wallet.commit","wallet.cancel")):
        try:revise(malformed)
        except ValueError:continue
        raise AssertionError("unrecognized director accepted")
    for source,modern in ((code,"false"),(candidate,"true")):
        subprocess.run(["node","--input-type=commonjs-typescript","-"],
                       input=(source+"\nconst modern="+modern+";\n"+HARNESS).encode(),
                       timeout=20,check=True)


if __name__=="__main__":
    ap=argparse.ArgumentParser()
    ap.add_argument("--previous",required=True,type=Path)
    verify(ap.parse_args().previous.read_bytes())
