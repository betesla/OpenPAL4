"""Upgrade only the replayed 1.4.5 signed director; fail closed if it changes."""

ENTRY="""// Follow the sloping CN11 floor collision, not a straight line
                    // from the sunken stage to the far end of the upper landing.
                    const speed=staging.speed,lane=p[2]+(s.retiring.length?sign*23:0);
                    const start=.001+rank++*staging.interval;
                    const at=(u:number)=>start+(246-u)/speed;
                    const end=at(p[0])+(lane===p[2]?0:.56);
                    s.ready=Math.max(s.ready,Math.ceil((end+.53)*1000));
                    a.path=[[0,246,1.11,lane,270]];
                    if(start>.001)a.path.push([start,246,1.11,lane,270]);
                    for(const [u,v] of stairs)a.path.push([at(u),u,v,lane,270]);
                    if(lane!==p[2])a.path.push([at(p[0]),p[0],p[1],lane,270]);
                    a.path.push([end,p[0],p[1],p[2],270],[end+.14,p[0],p[1],p[2],270],
                        [end+.53,p[0],p[1],p[2],sign>0?360:180]);
                    """

EXIT="""// Procession + Departure: walk to the upper corridor before
        // retiring. Enough space between arrivals to avoid overtaking.
        let nextFoot=0;
        s.retiring.sort((a:any,b:any)=>b.p[0]-a.p[0]).forEach((out:any,i:number)=>{
            const [x,y,z,yaw]=out.p;
            const speed=staging.speed,back=venue.stage[2]-sign*(s.mode==='choose'?52:28);
            const turn=Math.max(.32,Math.abs(back-z)/speed);
            const from=Math.max(.001+i*.32,nextFoot-turn-(104-x)/speed);
            const at=(u:number)=>from+turn+(u-x)/speed;
            nextFoot=at(104)+.86;
            const a=role('out'+i,out.model,out.p,'idle',true);
            a.path.push([from,x,y,z,yaw],[from+turn,x,y,back,90]);
            for(let j=stairs.length-1;j>=0;j--){
                const [u,v]=stairs[j];a.path.push([at(u),u,v,back,90]);
            }
            a.path.push([at(246),246,1.11,back,90],[at(246)+.001,246,-9998.89,back,90]);
            a.clips.push({at:from,clip:'walk',loop:true});
            actors.push(a);
        });
        """

MASK="""const hide=(input.actors||[]).filter((a:any)=>{
            if(a.kind!=='npc')return false;
            if(a.role===venue.npc)return true;
            // Lease only the native dancers on the occupied sunken carpet.
            // Keep the surrounding guests and the upper gallery visible.
            const pos=a.position;
            return pos && pos[0]>=-226 && pos[0]<=109 && pos[2]>=-290 && pos[2]<=111 &&
                Math.abs(pos[1]-venue.stage[1])<4;
        }).slice(0,32).map((a:any)=>a.handle);"""

DRINK="""// Real C19 prop follows the wrist. Keep it beyond the 5-unit
            // near plane even at maximum lift. End before attachment expires.
            if(mode==='drink'||mode==='both'){
                send('camera.look',{eye:[x+.77*sign,y+33,z+4*sign],
                    target:{role:'item0',offset:[0,2,-sign*1.5]},ms:2960});
            }else{
                const target=chat && other?[other[0],35,other[2]]:
                    pour?[x+sign*5,30,z-sign*16]:
                    [eye[0]+3*sign,eye[1]-10,eye[2]-22*sign];
                send('camera.look',{eye,target,ms:3200});
            }
        """

def revise(code):
    def replace(start,end,replacement):
        nonlocal code
        if code.count(start)!=1 or code.count(end)!=1:
            raise ValueError('Unexpected salon director: '+start)
        a=code.index(start)
        b=code.index(end,a+len(start))
        code=code[:a]+replacement+code[b:]
    replace('const [landing,level,foot]=staging.lane;\n                    const start=',"a.clips=[{at:0,clip:'walk'",ENTRY)
    replace('// Rebuild both lanes','s.retiring=[];\n        const plan=',EXIT)
    replace('const hide=(input.actors','\n        send(\'scene.patch\',{hide,actors:',MASK)
    replace('const target=chat && other?',"}else{\n            const outside=",DRINK)
    if code.count("z+sign*(pour?34:12)")!=1:raise ValueError('Unexpected service camera')
    code=code.replace("z+sign*(pour?34:12)", "z+sign*(pour?21:12)")
    anchor="const [x,y,z,az]=seat();\n        if(guest()"
    if code.count(anchor)!=1:raise ValueError('Unexpected build preamble')
    return code.replace(anchor,"""actors.push({id:'interior',model:'salon',path:[[0,0,0,0,0]]});
        const stairs=[[198,1.11],[160,1.11],[144,-10.1],[120,-26.08],[104,-38.88]];
        """+anchor)
