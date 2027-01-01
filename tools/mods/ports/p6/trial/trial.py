"""Translate the local author's two staged scenes to portable engine operations."""
import json
import re

ID="beifeng7p.dream_trial"
NAME="色关：帐里人"


def actor(key,**kw):
    return dict(op="actor",id=key,**kw)


def call(name,*args):
    return dict(op="call",name=name,args=list(args))


def person(key,model,position,yaw,**kw):
    return dict(id=key,model=model,position=position,yaw=yaw,visible=False,**kw)


def cast(bow):
    return [
        person("hero","101",[-24,19.9,-150],270),
        person("double","DTY",[-24,19.9,-150],270),
        person("asleep","DTY",[-24,19.9,-150],270,variant="DTY_by"),
        person("illusion","DTC",[-23,19.9,-184],270),
        person("eyes","DTC",[-23,19.9,-184],270,variant="DTC_ys"),
        person("red","DTR",[1,19.9,-186.5],347),
        person("soft","DTR",[1,19.9,-186.5],325,variant="DTR_yy"),
        person("guardian","DTG",[-73,1.1,-78],44),
        person("bow","JQD",list(bow.BOW_POSITION),0,object=True,variant="JQD1",
               rotation=list(bow.BOW_ROTATION),scale=bow.BOW_SCALE)
    ]


def enemy(deity):
    skills=[]
    for table,identity,entries in deity.TRIAL_ROWS:
        for key,(base,edits) in entries.items():
            row=dict(id=key,base=base,fields={k:v for k,v in edits.items() if k!=identity})
            if table=="Monster":
                boss=row
            else:
                skills.append(dict(row,table=table))
    return dict(boss,skills=skills)


def program(src,portraits,voices):
    steps=[]
    add=steps.append
    speakers=[]
    def basic(name,args):
        if name=="giTalk":
            voice=voices[args[0]]
            speakers.append(voice)
            add(dict(op="dialogue",text=args[0],voice=voice[:-4]))
        elif name=="giWait":
            add(dict(op="wait",seconds=args[0]))
        elif name=="giSetPortrait":
            add(call(name,portraits[args[0]][0] if args[0] in portraits else args[0],args[1]))
        elif name in ("giFlashOutBlack","giFlashInBlack","giScriptMusicPlay","giScriptMusicStop",
                      "giSetFullHP","giSetFullMP"):
            if args and args[0]=="@DREAM_TRIAL_BGM@":
                args[0]="DTR"
            add(call(name,*args))
        else:
            return False
        return True

    def calls(text):
        for line in text.splitlines():
            hit=re.fullmatch(r'\s*(gi\w+)\((.*)\);\s*',line)
            if hit:
                arg=hit[2].replace("dream_trial_leader","0")
                yield hit[1],json.loads("["+arg+"]")

    briefing=(src/"briefing.cs.inc").read_text("utf8")
    if "maze_var2 >= 99" not in briefing:
        raise ValueError("wine branch missing")
    for name,args in calls(briefing):
        if name=="giTalk":
            if len(speakers)==3:
                add({"op":"branch","if":{"global":2,"cmp":"ge","value":99},
                     "yes":"full","no":"timeout"})
                add(dict(op="label",name="full"))
            elif len(speakers)==4:
                add(dict(op="jump",to="drank"))
                add(dict(op="label",name="timeout"))
        if not basic(name,args):
            if name not in ("giCameraRunSingle","giPlayerDoAction","giPlayerUnHoldAct","giPlayerEndAction"):
                raise ValueError(name)
            add(call(name,*args))
        # The shot and portrait AFTER wine response B belong to both paths.
        if name=="giTalk" and len(speakers)==5:
            add(dict(op="label",name="drank"))
    if len(speakers)!=9:
        raise ValueError("unexpected briefing")
    add(dict(op="checkpoint",name="threshold"))
    add(call("giFlashOutBlack",1.5,True,True))
    add(call("giPlayerEndAction",0))
    add(dict(op="room",key="chamber"))
    # The authoritative characters never enter this room. Sleep doubles,
    # wardrobe and the bow are independent instances with original poses.
    add(actor("asleep",visible=True,clip="C11",loop=True))
    add(actor("eyes",visible=True,clip="C11",loop=True))
    add(dict(op="wait",seconds=.2))
    scene=(src/"scene_entry.cs.inc").read_text("utf8")
    scene=scene[scene.index('giCameraRunSingle("001", true);'):]
    names={"DREAM_TRIAL_ILLUSION":"illusion","DREAM_TRIAL_TIANHE":"double",
           "DREAM_TRIAL_DEITY":"guardian",0:"hero"}
    for name,args in calls(scene):
        if basic(name,args):
            continue
        if name=="giCameraRunSingle":
            add(dict(op="camera",shot=args[0],wait=args[1]))
        elif name=="giNpcResetEmotion":
            current=names[args[0]]
            add(actor({"double":"asleep","illusion":"eyes"}[current],visible=False))
            add(actor(current,visible=True,clip="C11",loop=True))
        elif name=="giNpcSetEmotion":
            if args[1]!="DTR_yy":
                raise ValueError("unknown facial transition")
            add(actor("red",visible=False))
            add(actor("soft",visible=True,clip="C10",loop=True))
            names[args[0]]="soft"
        elif name in ("giNpcDoAction","giPlayerDoAction"):
            opts=dict(clip=args[1],loop=args[2]==0,visible=True)
            if args[3]:
                opts["wait"]=True
            add(actor(names[args[0]],**opts))
        elif name=="giPlayerSetVisible":
            add(actor("hero",visible=args[1],clip="C11"))
        elif name=="giPlayerSetPosRot":
            add(actor(names[args[0]],position=args[1:4],yaw=args[4]))
        elif name=="giPlayerSetPos":
            add(actor("hero",position=args[1:4]))
        elif name=="giPlayerWalkTo":
            add(actor("hero",position=args[1:4],clip="C02",loop=True,seconds=.55))
            add(actor("hero",clip="C01",loop=True))
        elif name in ("giPlayerSetAng","giNpcSetAng"):
            add(actor(names[args[0]],yaw=args[1]))
        elif name=="giNpcDelete":
            add(actor(names[args[0]],visible=False))
        elif name=="giNpcCreate":
            names[args[0]]={"DTR":"red","DTG":"guardian"}[args[1]]
        elif name=="giNpcBlendOut":
            add(actor(names[args[0]],opacity=0,seconds=args[1]))
        elif name=="giSetObjectVisible":
            if args[0]!="DREAM_TRIAL_BOW":
                raise ValueError("unrecognized prop")
            add(actor("bow",visible=args[1]))
        elif name=="giPlayerEndAction":
            add(actor("hero",clip="C01",loop=True))
        elif name=="giStartCombat":
            add(dict(op="battle",key="boss",world=args[0],party=[1001],
                     win="won",loss="lost",escape="lost",gameOver=True,
                     bgm="P39",camera="CA7",groundCamera="CA13"))
            add(dict(op="label",name="lost"))
            add(dict(op="leave"))
            add(dict(op="original"))
            add(dict(op="label",name="won"))
        elif name not in {"giPlayerResetEmotion",
                         "giNpcEndAction","giPlayerUnHoldAct","giSetNpcVisible",
                         "giIMMBegin","giIMMEnd","giPlayerOutTeam","giPlayerInTeam",
                         "giPlayerLock","giPlayerSetLeader","giAddCombatMonster",
                         "giConfigCombatBgm","giConfigCombatParam","giConfigCombatCamera",
                         "giConfigCombatGroundCamera","giArenaLoad"}:
            raise ValueError("untranslated instruction: "+name)
    if sorted(speakers)!=sorted(voices.values()) or len(speakers)!=62:
        raise ValueError("voice coverage changed")
    add(dict(op="leave"))
    add(dict(op="resume"))
    # Resume M10's own authoritative cleanup and progress write, then
    # intercept just the final fade-in of this successful continuation.
    node=dict(format=1,module="M10",entry="shiyi001",
              anchor=dict(op="giCameraRunSingle",occurrence=1,count=7,expected=["007",True]),
              resumeAt=dict(op="giFlashOutBlack",occurrence=0,count=1,expected=[1.5,True,True]),steps=steps)
    finish=dict(format=1,module="M10",entry="shiyi001",skipAnchor=True,afterNode="trial",
                anchor=dict(op="giFlashInBlack",occurrence=0,count=1,expected=[1.5,True]),
                when=[{"global":0,"cmp":"eq","value":61003}],
                steps=[call("giArenaLoad","M10","10","",True),dict(op="resume")])
    return node,finish
