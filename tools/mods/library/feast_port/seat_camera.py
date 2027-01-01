"""1.4.5. A first-person cutaway mesh must never be filmed from outside."""
REST="""if(s.eyes)send('camera.look',{eye:{role:'viewer',offset:[0,47,-side()*22]},target:[staging.offsets[s.seat],1,venue.stage[2]]});"""
OLD="""if(s.eyes && (mode==='drink'||mode==='both'))
            send('camera.look',{eye:{role:'viewer',offset:[0,49,-sign*7]},target:{role:'item0',offset:[0,0,-sign*14]},delay:150,ms:2600});
        else send('camera.look',{eye:[x+sign*68,y+59,z-sign*124],target:[x,y+23,z-sign*12],ms:3200});"""
REST_NEW="""if(s.eyes)send('camera.look',{eye:[x+.77*side(),y+30,z-4*side()],target:[staging.offsets[s.seat],-4,venue.stage[2]]});"""
NEW="""// rw_eyes: stay inside DFV. gaze.frameTable: only film DTV externally.
        const pour=mode==='pour',chat=mode==='talk'||mode==='review';
        if(s.eyes){
            const eye=[x+.77*sign,y+30,z-4*sign];
            const other=venue.seats[s.guestSeat];
            const target=chat && other?[other[0],35,other[2]]:
                pour?[x+sign*5,30,z-sign*16]:
                mode==='tip'?[eye[0]+3*sign,eye[1]-10,eye[2]-22*sign]:
                [eye[0]+4.1*sign,eye[1]-10,eye[2]-10*sign];
            send('camera.look',{eye,target,ms:3200});
        }else{
            const outside=s.seat%2?1:-1;
            const eye=[x+(pour?outside*69:sign*52),y+(pour?98:53),z+sign*(pour?34:12)];
            const target=pour?[x+2.5*sign,y+25,z-sign*17.5]:[x,y+22,z-sign*10];
            send('camera.look',{eye,target,ms:3200});
        }"""
TOGGLE="}else if(k===14){s.eyes=!s.eyes;"
MODE="const performing=s.mode==='show',sign=side(),dx=staging.offsets[s.seat];"
def revise(code):
    # Outside a performance the author always seats the camera. In particular
    # never leave the directed track selected when returning to the roster.
    code=code.replace("\r\n","\n")
    for old,new in ((REST,REST_NEW),(OLD,NEW),
        (MODE,MODE+"\n        if(!performing)s.eyes=true;"),
        (TOGGLE,"}else if(k===14 && (s.busy||s.mode!=='show')){show(s.busy?'请稍候':'开舞后可切换舞台机位');\n    "+TOGGLE)):
        if code.count(old)!=1:
            raise ValueError('Unexpected seat camera source: '+old[:40])
        code=code.replace(old,new)
    return code
