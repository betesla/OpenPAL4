"""北风7P 1.2.9 feast.inc draw/returnGuest/nextBatch/paid → VK 1.4.7."""
import hashlib

SCRIPT146 = '406c76e477b9d466b1290d3cfd553a5a36d8771cfc27cc01580cf078a0614796'


def revise(code):
    if hashlib.sha256(code.encode('utf8')).hexdigest() != SCRIPT146:
        raise ValueError('expected the audited 1.4.6 director')
    def replace(before, after):
        nonlocal code
        if code.count(before) != 1:
            raise ValueError('invitation anchor mismatch: ' + before)
        code = code.replace(before, after)

    replace('    const away=()=>guest()', """    // Identity is the cast family, not a particular costume or translated label.
    const familyOf=(model:string)=>cast.find((a:any)=>a.id===model).family;
    const sameGuest=(a:any)=>guest() && a.family===familyOf(guest().id);
    const away=()=>guest()""")
    replace('.some((r:any)=>r.id===guest().id);', '.some(sameGuest);')
    replace('guestSeat:-1,retiring:[]', 'guestSeat:-1,returning:false,retiring:[]')
    replace('if(guest() && name===guest().name){', """if(s.retiring.some((a:any)=>familyOf(a.model)===name))continue;
                if(sameGuest(cast[id])){""")
    replace('        let nextFoot=0;', """        // A companion not kept for this song returns after the exit walk.
        // Do not show two copies while a new line is appearing.
        let nextFoot=0,returnAt=0;
        s.returning=false;""")
    replace("            a.clips.push({at:from,clip:'walk',loop:true});",
            """            if(guest() && familyOf(out.model)===familyOf(guest().id))
                returnAt=Math.ceil(1000*(at(246)+.001))+1;
            a.clips.push({at:from,clip:'walk',loop:true});""")
    replace("        if(s.mode==='choose'){\n            bindCast();", """        if(returnAt && guest() && !away()){
            s.returning=true;
            send('scene.patch',{actors:[{role:'companion',hidden:true}]});
            send('timeline.at',{ms:returnAt,id:'seated'});
        }
        if(s.mode==='choose'){
            bindCast();""")
    replace("        if(input.timer==='ready')s.ready=0;", """        if(input.timer==='ready')s.ready=0;
        if(input.timer==='seated' && s.returning && guest() && !away()){
            s.returning=false;
            send('scene.patch',{actors:[{role:'companion',hidden:false}]});
        }""")
    replace("if(k===0){retireLine(true);s.mode='show';s.paid+=quote();build();send('wallet.commit');",
            """if(k===0){
            // A quote, a cancelled reservation or a tip is not a booking.
            // The host publishes this candidate only after wallet.commit.
            if(selected().some(sameGuest)){
                s.guest=-1;s.guestSeat=-1;s.pledged=false;s.returning=false;
            }
            retireLine(true);s.mode='show';s.paid+=quote();build();send('wallet.commit');""")
    replace("else if(k===6){retireLine(true);draw();build();}",
            """else if(k===6){
            if(s.picks.length===5)show('五人已齐，可开场或撤下一人。');
            else{retireLine(true);draw();build();}
        }""")
    replace('            if(guest()&&!away()){','            if(guest()&&!away()&&!s.returning){')
    return code
