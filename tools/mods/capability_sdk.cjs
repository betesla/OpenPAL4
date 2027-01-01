"use strict";
// Generate author tooling only. The native table is authoritative; no snapshot
// here is used by the runtime to authorize a package.
const fs=require("node:fs");
const path=require("node:path");
const cp=require("node:child_process");
const os=require("node:os");
const quote=JSON.stringify;
const macro=s=>s.toUpperCase().replace(/[^A-Z0-9]/g,"_");
const events=["story.enter","story.exit","battle.begin","battle.end","combat.damage"];
const scope={
    after:"id:string;events:number",cancel:"id:string"
};
const scene={
    "scene.spawn":["actors:Pal4SceneActor[]; absolute?:boolean; hidePlayers?:boolean; track:string; shift?:number; reverse?:boolean; pivot?:number; distance?:number",
                   "actors:Pal4SceneActor[]; absolute?:boolean; hidePlayers?:boolean; track?:never; duration:number; camera:Pal4CameraKey[]"],
    "scene.close":"",
    "actor.move":"role:string;from:Pal4Point;to:Pal4Point;yaw:number;ms?:number;delay?:number",
    "actor.play":"role:string;clip:string;loop?:boolean;ms?:number;delay?:number",
    "actor.attach":"role:string;carrier:string;bone:number;tilt:number;ms?:number;delay?:number",
    "camera.look":"eye:Pal4Point;target:Pal4Point;ms?:number;delay?:number",
    "camera.reset":"",
    "audio.pause":"paused:boolean",
    "input.claim":"pan:boolean",
    "ui.present":"buttons:{id:number;text:string;slot?:number}[]",
    "ui.notice":"text:string",
    "timeline.at":"ms:number;id:string",
    "wallet.reserve":"amount:number;id:string;ticket?:string",
    "wallet.commit":"","wallet.cancel":""
};
function generate(host){
    const value=JSON.parse(cp.execFileSync(host,["capabilities"],{encoding:"utf8",timeout:15000,maxBuffer:1048576,windowsHide:true}));
    const rows=value.data;
    if(value.ok!==true || !rows || typeof rows!=="object" || Array.isArray(rows) || !Object.keys(rows).length)
        throw Error("Missing native capability descriptors");
    const d=[],h=[],names=new Set();
    const define=(name,v)=>{
        if(names.has(name))throw Error("Duplicate SDK name: "+name);
        names.add(name);h.push("#define "+name+" "+quote(v));
    };
    d.push("// Capability keys are type information, not executable globals.","interface Pal4CapabilityTable {");
    for(const id of Object.keys(rows).sort()){
        const row=rows[id],match=/^vk\.[a-z][a-z0-9_.-]*@([1-9][0-9]*)$/.exec(id);
        if(!match || !row || row.version!==Number(match[1]) || !Number.isSafeInteger(row.budget) || row.budget<=0)
            throw Error("Invalid host capability "+id);
        const name="PAL4_CAP_"+macro(id);
        define(name,id);
        const props=[];
        for(const k of ["version","thread","phase","access","lifetime","budget","optionalFallback"]){
            if(!["version","budget"].includes(k) && (typeof row[k]!=="string" || !row[k].length))
                throw Error("Invalid host field "+id+"."+k);
            props.push("readonly "+k+": "+quote(row[k]));
            define(name+"_"+macro(k.replace(/([a-z])([A-Z])/g,"$1_$2")),row[k]);
        }
        d.push("  readonly "+quote(id)+": {"+props.join("; ")+"};");
    }
    d.push("}","type Pal4Capability = keyof Pal4CapabilityTable;");
    const commands=(kind,ops)=>{
        d.push("type Pal4"+kind+"Command = "+Object.entries(ops).flatMap(([op,spec])=>[spec].flat().map(fields=>"{op:"+quote(op)+";"+fields+"}")).join("\n  | ")+";");
        for(const op of Object.keys(ops))define("PAL4_"+kind.toUpperCase()+"_"+macro(op),op);
    };
    if(rows["vk.combat.formation@1"]){
        d.push('type Pal4GuestId = `${string}:${string}`;',
            'interface Pal4Formation {limit:1|2|3|4|5|6; temporary_roles?:(1001|1002|1003|1004)[]; guests?:Pal4GuestId[]; enemy_hud?:boolean}',
            'interface Pal4Link {skill:string;cost:number;power?:number;window?:number}',
            'interface Pal4BattleSkill {id:string;name:string;target:"enemy"|"self"|"ally"|"down";cost?:number;power?:number;link?:Pal4Link;status?:"none"|"poison"|"stun";duration?:number}',
            'interface Pal4BattleRules {format:1;schedule?:"timeline"|"round";automatic?:boolean;escape?:boolean;tactical?:boolean;skills:Pal4BattleSkill[];maxTurns?:number;positions?:number[];rating?:number[];skip?:boolean}',
            'interface Pal4SceneControl {schema:1;director:"director";pointer:boolean;flight:boolean;bindings:{id:string;key?:string;touch?:[number,number,number,number];label?:string;shift?:boolean}[]}');
        define("PAL4_RESOURCE_FORMATION","combat/formation");
        define("PAL4_RESOURCE_BATTLE","battle/framework");
        define("PAL4_RESOURCE_CONTROL","control/scene");
    }
    if(rows["vk.scope@1"]){
        const list=events.slice(),ops={...scope};
        if(rows["vk.story.await@1"]){list.push("story.await");ops["story.resume"]="branch:boolean";}
        if(rows["vk.story.wait@1"])ops["story.cancel"]="";
        for(const event of list)define("PAL4_EVENT_"+macro(event),event);
        d.push("type Pal4Event = "+list.map(v=>quote(v)).join(" | ")+";",
            "interface Pal4ScopeInput<S=unknown,T=Record<string,unknown>> {event:Pal4Event;scope:string;generation:number;sequence:number;state:S;completed:string[];snapshot:T}");
        commands("Scope",ops);
        d.push("interface Pal4ScopeReply<S=unknown> {state?:S;commands?:Pal4ScopeCommand[]}");
    }
    if(rows["vk.scene.director@1"]){
        d.push("type Pal4Point = [number,number,number];",
            "type Pal4CameraKey = [number,number,number,number,number,number,number];",
            "interface Pal4SceneActor {id:string;model:string;path:[number,number,number,number,number][];clips?:{at:number;clip:string;speed?:number;offset?:number;loop?:boolean}[]}",
            'interface Pal4SceneInput<S=unknown> {event:"enter"|"move"|"choice"|"timer"|"end";state:S;button:number;timer:string;position:Pal4Point;nearNpc:boolean;seed:number;balance:number;ms:number;paused:boolean}');
        const commands8={...scene};
        if(rows["vk.actor.resolve@1"]){
            d.push(
                'interface Pal4Actor {handle:string;kind:"player"|"npc"|"battle"|"guest";role:string;model:string;position:Pal4Point;slot:number;visible:boolean}',
                'interface Pal4PoseRequest {handle:string;bone:number}',
                'interface Pal4Pose extends Pal4PoseRequest {position:Pal4Point;matrix:number[]}',
                'interface Pal4SceneInput<S=unknown> {actors?:Pal4Actor[];samples?:Pal4Pose[]}',
                'interface Pal4InputAction {id:string;key?:string;touch?:[number,number,number,number]}',
                'interface Pal4Viewport {eye:Pal4Point;target:Pal4Point;rect:[number,number,number,number];fov?:number}',
                'interface Pal4CameraInput<S=unknown> {state:S;context:number;elapsed:number;controller:number;actors:Pal4Actor[];speaker:string;target:Pal4Point;action:string;event:"explore"|"story"|"battle";manual:number;pitch:number;fov:number;blocked?:boolean;forward?:Pal4Point;acting:number;health:Record<string,number>;phase:number;hurt:{slot:number;before:number;after:number}[]}',
                'type Pal4CameraReply<S=unknown> = {state:S} & ({yield:true}|{slot:number}|{observer:string;reset?:boolean;target?:Pal4Point;blend?:number;fov:number;zoom:number;lift:number;ahead:number;viewport?:Pal4Viewport|null})',
                'interface Pal4TravelInput<S=unknown> {state:S;event:"open"|"sample"|"handoff"|"loading"|"release";destination:string;from?:string;actors?:Pal4Actor[];crew?:{slot:number;role:string;model:string;equipment:string}[];seats?:number[];rate?:number;blades?:number;progress?:number;clearance?:number;length?:number;elapsed?:number;fast?:boolean;reason?:string;loading?:boolean;ready?:boolean;world?:string;stateId?:number;interrupted?:boolean}',
                'interface Pal4TravelReply<S=unknown> {state:S;groups?:{owner:number;count:number;offset:Pal4Point}[];path:Pal4Point;camera:Pal4Point;attitude:Pal4Point;speed:number;wind:number;pan:number;intensity:number;aim:number;fov:number;poses:{phase:number;sink:number;lean:number;twist:number;sway:number;wrist:number}[]}',
                'type Pal4Anchor = Pal4Point | {role:string;bone?:number;offset?:Pal4Point};',
                'interface Pal4Encounter {op:"battle";key:string;participants:number[];world:string;win:string;loss:string;escape:string;gameOver?:boolean;bgm?:string;camera?:string;groundCamera?:string;initialVitals?:{hp?:"full"|"inherit";mp?:"full"|"inherit"};settlement?:{ticket:string;experience?:number;items?:Record<string,number>;achievement?:string}}',
                'interface Pal4StoryWait {op:"await";name:string;yes:string;no:string;limit:number;cancel?:string;source:"event"|"dialogue"|"battle"|"resource"|"map";target?:string}',
                'type Pal4StoryMode = "before"|"around"|"after"|"exclusive"|"chain";'
            );
            for(const key of ["camera.provider","travel.sample","travel.handoff","actor.resolve","pose.sample","visibility.lease","input.action","checkpoint.publish","checkpoint.migrate","encounter.begin","encounter.settle","outfit.slot","pose.layer","viewport.request"])
                if(rows["vk."+key+"@1"])define("PAL4_CONTRACT_"+macro(key),key);
        }
        if(rows["vk.scene.patch@1"])Object.assign(commands8,{
            "scene.patch":"reset?:boolean;actors?:{role:string;path?:Pal4SceneActor['path'];clips?:Pal4SceneActor['clips'];hidden?:boolean}[];camera?:Pal4CameraKey[];hide?:string[];sample?:Pal4PoseRequest[]",
            "camera.look":"eye:Pal4Anchor;target:Pal4Anchor;ms?:number;delay?:number",
            "hit.bind":"role:string;id:number;radius?:number;offset?:Pal4Point;bone?:number","hit.clear":""
        });
        if(rows["vk.fx.emit@1"])commands8["fx.emit"]="kind:'line'|'burst';from:Pal4Anchor;to?:Pal4Anchor;ms:number;delay?:number;color?:number;size?:number;count?:number";
        commands("Scene",commands8);
        d.push("interface Pal4SceneReply<S=unknown> {state:S;commands:Pal4SceneCommand[]}");
    }
    // These macros implement the existing JSON export ABI (not new imports).
    h.push("#define PAL4_JSON_LIMIT 65536",
        "typedef int32_t pal4_json_callback(const char *input, int32_t length, char *output, int32_t capacity);",
        "#define PAL4_JSON_EXPORT(name) int32_t name(const char *input, int32_t length, char *output, int32_t capacity)",
        "#define PAL4_JSON_WORKSPACE() int32_t pal4_json_buffer(int32_t needed) { static unsigned char space[2*PAL4_JSON_LIMIT]; return needed>=0 && needed<=(int32_t)sizeof(space) ? (int32_t)(uintptr_t)space : 0; }",
        "#define PAL4_JSON_LITERAL(literal) do { static const char data[] = literal; if(capacity < (int32_t)(sizeof(data)-1)) return -1; for(int32_t i=0;i<(int32_t)(sizeof(data)-1);++i) output[i]=data[i]; return (int32_t)(sizeof(data)-1); } while(0)");
    return {dts:d.join("\n")+"\n",header:h.join("\n")+"\n",catalog:JSON.stringify(rows,null,2)+"\n"};
}
module.exports={generate};
if(require.main===module){
    const [host,out,...extra]=process.argv.slice(2);
    if(!host || !out || extra.length)throw Error("usage: node capability_sdk.cjs HOST NEW_DIR");
    const tmp=fs.mkdtempSync(path.join(os.tmpdir(),"pal4-sdk-"));
    try{
        fs.writeFileSync(path.join(tmp,"mod.json"),'{"id":"sdk.reference"}');
        cp.execFileSync(process.execPath,[path.join(__dirname,"compile.cjs"),tmp,path.join(tmp,"stage"),"--host",host],{windowsHide:true});
        fs.mkdirSync(out);
        for(const f of ["pal4.h","pal4.d.ts","capabilities.json"])fs.copyFileSync(path.join(tmp,"stage","sdk",f),path.join(out,f));
    }finally{fs.rmSync(tmp,{force:true,recursive:true});}
}
