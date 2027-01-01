"""Apply the deterministic safe dialogue-camera policy to the audited P8 source."""
START='    const speaker=x.speaker.toLowerCase();'
END='    return result;'
REPLACEMENT='''    // Portrait is presentation only. Use a validated explicit entity or the
    // original game's real camera target point; never infer identity by image.
    const o=x.dialogueObservation;
    let look:any=null, blocked:boolean=false;
    if(o && o.schema===1){
        if(o.speaker && Array.isArray(o.speaker.position)){
            look=o.speaker.position;
        }else if(o.camera && o.camera.source==="game-camera.pose.target" && Array.isArray(o.camera.position)){
            look=o.camera.position;
        }
        if(o.occlusion && typeof o.occlusion.blocked==="boolean")blocked=o.occlusion.blocked;
    }
    if(story && (!look || lengthTo(aimAt(hero,60),look)<=15))return {state:s,yield:true};
    if(story && (!x.manual || x.elapsed-x.manual>1300)){
        result.target=look;
        const dist=lengthTo(aimAt(hero,60),look);
        if(!blocked)result.fov=Math.min(x.fov,Math.max(30,360/Math.PI*Math.atan(95/dist)));
    }
    if(s.inset || (story && look && blocked)){
        const target=s.inset?aimAt(hero,50):look;
        const dir=x.forward;
        result.viewport={target,eye:[target[0]+dir[0]*134,target[1]+11,target[2]+dir[2]*134],
            fov:47,rect:[.67,.12,.30,.30]};
    }
'''
def upgrade_dialogue(source):
 text=source.replace('\r\n','\n').replace('\r','\n')
 if text.count(START)!=1:raise ValueError('unexpected director dialogue policy')
 first=text.index(START);last=text.index(END,first)
 return text[:first]+REPLACEMENT+text[last:]
