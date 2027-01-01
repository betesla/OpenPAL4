#include "story_content.h"
#include "p0_bridge.h"
#include "core/mods/content_registry.h"
#include "core/combat/encounter_scope.h"
#include "core/combat/composition.h"
#include "core/scene/application_states.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/gameplay_database.h"
#include "core/session/game_session.h"
#include "core/session/story_room_view.h"
#include "core/session/presented_camera.h"
#include "core/session/transient_stage.h"
#include "core/characters/actor_playback.h"
#include "core/characters/actor_dff_source.h"
#include "core/scene/camera_tracks.h"
#include "core/resources/mounted_resource.h"
#include "core/scene/bsp_scene.h"
#include "core/effects/world_material_filtering.h"
#include <memory>

namespace pal4::mods {
namespace {
using namespace portable;
using story::Json;
using story::Require;
Json resource(std::string_view owner,std::string_view key,bool room){
    story::Registry definitions;
    for(const auto& [_,src]:SelectedContent("story/content/"))
        if(src.package==owner)definitions.add(src.package,Json::parse(src.text));
    const auto& list=room?definitions.rooms:definitions.enemies;
    auto it=list.find({std::string(owner),std::string(key)});
    Require(it!=list.end(),"unbound private resource "+std::string(key));
    return it->second;
}

// The room owns its own world upload and camera. Never move the authoritative
// player to it. No world, NPC, script or save-cache records are swapped.
struct Room {
    struct Performer {
        unsigned id{};
        std::string model;
        Point3 position{},rotation{};
        float scale{1},opacity{1};
        std::unique_ptr<ActorPlayback> playback;
        Matrix matrix()const{
            auto m=InstanceMatrix(position,rotation);
            for(auto k:{0,1,2,4,5,6,8,9,10})m[k]*=scale;
            return m;
        }
    };
    ChapterHost* host{};
    std::string owner;
    std::uint64_t rev{},generation{};
    std::unique_ptr<ArenaResources> instance;
    std::vector<std::unique_ptr<Actor>> actors;
    std::unique_ptr<GameCameraSystem> camera;
    std::unique_ptr<ChapterSceneRenderer> renderer;
    std::unique_ptr<CameraTracks> tracks;
    std::map<std::string,Performer> cast;
    Performer* moving{};
    Point3 from{},to{};
    float opacityFrom{},opacityTo{},elapsed{},duration{},clock{};
    bool waiting{};
    std::uint64_t cameraToken{};
    void show(Performer& p,bool visible){
        if(renderer->HasDynamicWorldActor(p.id)==visible)return;
        if(!visible){
            p.playback.reset();
            renderer->RemoveDynamicWorldActor(p.id);
            return;
        }
        renderer->AddDynamicWorldActor(p.id,*actors.at(p.id-1),p.matrix());
    }
    void pose(Performer& p,const Json& cue){
        const auto visible=cue.value("visible",renderer->HasDynamicWorldActor(p.id));
        show(p,visible);
        p.rotation[1]=cue.value("yaw",p.rotation[1]);
        from=p.position;to=cue.value("position",p.position);
        opacityFrom=p.opacity;opacityTo=cue.value("opacity",p.opacity);
        elapsed=0;duration=cue.value("seconds",0.f);
        if(visible && cue.contains("clip")){
            if(!p.playback){
                auto& actor=*actors.at(p.id-1);
                p.playback=std::make_unique<ActorPlayback>(actor,p.model,
                    [](std::string_view){return std::optional<std::vector<std::uint8_t>>{};},
                    ActorMessageCallback{},false,actor.clip_loader,renderer->DynamicWorldActorAnimationConsumer(p.id));
            }
            const auto clip=story::Name(cue.at("clip"));
            Require(p.playback->SelectCaseInsensitive(clip),"missing action "+p.model+"/"+clip);
            p.playback->SetRestart(cue.value("loop",false));
            p.playback->Advance(0.f);
            if(cue.value("wait",false))duration=p.playback->Duration();
        }
        moving=&p;advance(0.f);
    }
    void advance(float dt){
        if(tracks){
            for(const auto& result:tracks->Advance(dt)){
                Require(result.error.empty(),result.error);
                if(result.token.sequence==cameraToken)waiting=false;
            }
            camera->Update(dt,instance?instance->world:host->arena->world);
        }
        if(moving){
            auto& p=*moving;
            elapsed+=dt;
            const float t=duration>0?std::min(elapsed/duration,1.f):1.f;
            for(unsigned k=0;k<3;++k)p.position[k]=from[k]+t*(to[k]-from[k]);
            const auto opacity=opacityFrom+t*(opacityTo-opacityFrom);
            if(renderer->HasDynamicWorldActor(p.id)){
                renderer->SetDynamicWorldActorTransform(p.id,p.matrix());
                if(opacity!=p.opacity)
                    renderer->SetDynamicWorldActorColour(p.id,0xffffffu|(std::uint32_t(opacity*255.f)<<24));
            }
            p.opacity=opacity;
            if(t==1.f)moving=nullptr;
        }
        for(auto& item:cast)if(item.second.playback && dt>0)item.second.playback->Advance(dt);
    }
    std::size_t frames{};
    ~Room(){
        cast.clear();
        if(renderer)for(std::size_t n=actors.size();n;--n){
            try{
                if(renderer->HasDynamicWorldActor(unsigned(n)))
                    renderer->RemoveDynamicWorldActor(unsigned(n));
            }catch(...){} // renderer teardown still releases the complete private world
        }
    }
};
thread_local std::unique_ptr<Room> room;
bool drawRoom(ChapterHost& host,int width,int height,const std::function<void(RenderDevice&)>& readback){
    if(!room || room->host!=&host || room->rev!=contentRevision ||
       room->generation!=host.scene_load_generation || !host.application_states ||
       host.application_states->CurrentStateId()!=1u || !host.prepare_scene_target || !host.game_camera)return false;
    auto& renderer=*room->renderer;
    const auto& camera=room->camera?*room->camera:*host.game_camera;
    const auto view=camera.RenderPose(float(width)/height,0,GameCameraFit::preserve_vertical_widescreen);
    host.prepare_scene_target(width,height);
    renderer.BeginFrame(view,host.render_scene_seconds,nullptr);
    try {
        ObservePresentedCamera(view,true);
        renderer.ApplySceneRenderState();
        renderer.DrawWorld();
        renderer.DrawScenePass();
        renderer.ClearSceneRenderState();
        if(readback)readback(renderer.Backend().device());
    }catch(...){
        try{renderer.ClearSceneRenderState();}catch(...){}
        try{renderer.EndFrame();}catch(...){}
        throw;
    }
    renderer.EndFrame();
    if(!room->frames++)host.trace<<"content room presented actors="<<room->actors.size()<<std::endl;
    return true;
}

using Records=std::map<std::int32_t,OriginalCombatRecord>;
struct Encounter {
    std::string owner;
    int id{},base{};
    bool gameOver{};
    std::uint64_t rev{};
    struct Addition {
        Records OriginalCombatData::* table;
        Records::node_type record;
        int id{};
    };
    std::vector<Addition> rows;
    std::weak_ptr<OriginalCombatData> mounted;
    void take(OriginalCombatData& proof,Records OriginalCombatData::* table,int key){
        auto row=(proof.*table).extract(key);
        Require(!row.empty(),"missing prepared combat row");
        rows.push_back({table,std::move(row),key});
    }
    void mount(ChapterHost& host,const EncounterTarget& target){
        auto db=target.catalog.lock();
        Require(db && target.host==&host && target.frame && rev==contentRevision && mounted.expired(),
                "stale encounter target");
        // Check all keys before moving preallocated map nodes. No original
        // row is replaced and existing references stay valid.
        for(auto& row:rows)
            Require(!row.record.empty() && !((*db).*row.table).contains(row.id),"occupied temporary combat row");
        for(auto& row:rows)((*db).*row.table).insert(std::move(row.record));
        mounted=db;
        encounterReturnFrame=gameOver?nullptr:target.frame;
        host.trace<<"content encounter mounted id="<<id<<" template="<<base<<" owner="<<owner<<std::endl;
    }
    void release() noexcept {
        if(auto db=mounted.lock())
            for(auto& row:rows)((*db).*row.table).erase(row.id);
        mounted.reset();
    }
};
thread_local Encounter encounter;
void append(Records& table,const Json& record,const char* identity){
    const auto id=story::Integer(record.at("id"));
    const auto base=story::Integer(record.at("base"));
    Require(!table.contains(id) && table.contains(base),"occupied ID or missing template "+std::to_string(id));
    auto row=table.at(base);
    row.fields[identity]=static_cast<std::uint32_t>(id);
    if(record.contains("fields"))for(const auto& [name,value]:record.at("fields").items()){
        auto it=row.fields.find(name);
        Require(it!=row.fields.end(),"unknown field "+name);
        auto& field=it->second;
        if(std::holds_alternative<float>(field))field=value.get<float>();
        else if(std::holds_alternative<std::string>(field))field=value.get<std::string>();
        else{
            Require(value.is_number_integer() && value.get<double>()>=INT32_MIN &&
                    value.get<double>()<=UINT32_MAX,"expected integral field "+name);
            field=static_cast<std::uint32_t>(value.get<std::int64_t>());
        }
    }
    table.emplace(id,std::move(row));
}
void extend(OriginalCombatData& db,const Json& spec){
    if(spec.contains("skills"))for(const auto& row:spec.at("skills")){
        const auto name=row.at("table").get<std::string>();
        append(name=="Skill"?db.skills:name=="Magic"?db.magic:db.stunt,row,"ID");
    }
    append(db.monsters,spec,"MONSTER_ID");
    const auto& record=db.monsters.at(story::Integer(spec.at("id")));
    for(const auto& [name,value]:record.fields)if(name.starts_with("MONSTER_MAGIC_")){
        const auto id=std::get<std::uint32_t>(value);
        if(id && spec.contains("fields") && spec.at("fields").contains(name))
            Require(db.magic.contains(id)||db.stunt.contains(id),"unknown spell or stunt");
    }
    if(spec.contains("skills"))for(const auto& row:spec.at("skills")){
        if(row.at("table")=="Skill")continue;
        auto& data=row.at("table")=="Magic"?db.magic:db.stunt;
        auto v=data.at(story::Integer(row.at("id"))).Find("ATTACHED_SKILL");
        Require(v && db.skills.contains(std::get<std::uint32_t>(*v)),"missing attached skill");
    }
}
}
void EnterStoryRoom(portable::ChapterHost& h,std::string_view owner,std::string_view key){
    Require(!room && !ChapterStage(h) && h.scene_renderer && h.arena_source && h.arena && h.game_camera,
            "room renderer busy or unavailable");
    auto spec=resource(owner,key,true);
    auto world=story::Name(spec.at("world")),scene=story::Name(spec.at("room"));
    auto next=std::make_unique<Room>();
    next->host=&h;next->owner=owner;next->rev=contentRevision;next->generation=h.scene_load_generation;
    auto& src=*h.arena_source;
    const auto& here=h.arena->description;
    if(world!=here.world || scene!=here.scene){
        Require(spec.contains("spawn"),"explicit spawn required in another room");
        next->instance=std::make_unique<ArenaResources>(LoadArenaResources(world,scene,
            [&](std::string_view name){return src.Read(name);},
            [&]{return src.ReadOriginalCollision(world,scene);},true,
            [&](const SceneGob& gob,const auto& dff){return src.ReadOriginalObjectCollision(gob,dff);},
            [&]{return src.ReadOriginalDescription(world,scene,h.original_scenes,scene);},
            [&](std::string_view kind){return src.ReadOriginalEnvironment(world,scene,kind);},
            [&]{
                if(!spec.contains("geometry"))return src.ReadOriginalWorld(world,scene);
                // Private geometry borrows the stock material dictionary,
                // light maps, UV tracks and collision. Never overlay a world
                // member in the normal map's shared CPK namespace.
                const auto root="gamedata\\PALWorld\\"+world+"\\"+scene+"\\";
                const auto key="story-scenes/"+std::string(owner)+"/"+story::Name(spec.at("geometry"))+".bsp";
                auto file=gameResources.open(key);
                Require(bool(file),"missing private geometry "+key);
                auto config=src.ReadObjectMember(root,scene+"_ltMap.cfg");
                const auto tex=[&](std::string_view name){return src.TryReadOriginalTexture(root,name);};
                const auto bsp=file.bytes(32u<<20);
                auto result=ReadBspScene(bsp,config?std::optional<std::span<const std::uint8_t>>(*config):std::nullopt,tex,tex);
                const auto flr=src.ReadObjectMember(root,"world.flr");
                const auto modes=ReadWorldMaterialModes(flr?std::optional<std::span<const std::uint8_t>>(*flr):std::nullopt);
                if(auto uv=src.ReadObjectMember(root,scene+".uva"))
                    result.uv_dictionary=std::make_shared<const std::vector<std::uint8_t>>(std::move(*uv));
                PrepareWorldTextureFiltering(result,modes[0]);return result;
            },
            [&](const SceneNpc& npc){return src.ReadOriginalActorResource("gamedata\\PALActor\\"+npc.resource+"\\",npc.resource,{},true);},
            [&](const SceneGob& gob){return src.ReadOriginalActorResource(gob.resource_directory,gob.model,
                gob.type==8?std::string_view{}:std::string_view(gob.variant),true);},
            [&](std::string_view member){return src.ReadSceneMember(member);},scene));
    }
    next->renderer=std::make_unique<ChapterSceneRenderer>(h.scene_renderer->Backend(),ChapterShadowMode::disabled);
    next->renderer->LoadArena(next->instance?*next->instance:*h.arena,src);
    if(spec.contains("spawn")){
        next->camera=std::make_unique<GameCameraSystem>();
        next->camera->SetParameters(0,spec.at("spawn").get<Point3>(),{0.f,8.f,0.f},180.f);
    }
    next->clock=h.render_scene_seconds;
    if(spec.contains("camera")){
        Require(bool(next->camera),"authored camera requires a spawn");
        next->camera->SetCollision(false);
        next->tracks=std::make_unique<CameraTracks>(*next->camera,[](std::string_view path)
            ->std::optional<std::vector<std::uint8_t>>{
                auto file=gameResources.open(path);
                if(!file)return {};
                return file.bytes(8u<<20);
            });
        const auto prepared=next->tracks->Prepare(world,scene,story::Name(spec.at("camera")));
        Require(std::get<std::int32_t>(prepared.value)!=0,"missing room camera");
    }
    if(spec.contains("actors"))for(const auto& actor:spec.at("actors")){
        auto name=story::Name(actor.at("model"));
        const auto object=actor.value("object",false);
        const auto folder=(object?"gamedata\\PALObject\\":"gamedata\\PALActor\\")+name+"\\";
        const auto variant=actor.value("variant",std::string{});
        auto source=src.ReadOriginalActorResource(folder,name,object?variant:std::string{},true);
        if(!object && !variant.empty()){
            // PALActor expressions replace only the face slot on this
            // instance. Never rewrite the dictionary or share live state.
            Require(bool(source.dff_source),"missing actor binding");
            const auto& textures=source.dff_source->textures;
            const auto face=std::find_if(textures.begin(),textures.end(),[&](const auto& t){
                return story::Module(t.name)==story::Module(name+"_1");
            });
            Require(face!=textures.end(),"actor has no expression slot");
            auto image=src.ReadOriginalTexture(folder,variant);
            auto& target=source.mesh.textures.at(face->texture);
            image.filter=target.filter;image.address=target.address;
            target=std::move(image);
        }
        next->actors.emplace_back(std::make_unique<Actor>(std::move(source)));
        const auto id=unsigned(next->actors.size());
        auto& p=next->cast[actor.value("id","@"+std::to_string(id))];
        p.id=id;p.model=name;p.position=actor.at("position").get<Point3>();
        p.rotation=actor.value("rotation",Point3{0.f,actor.value("yaw",0.f),0.f});
        p.scale=actor.value("scale",1.f);
        next->show(p,actor.value("visible",true));
    }
    room=std::move(next);
    storyRoomDraw=drawRoom;
    h.trace<<"content room enter="<<owner<<"/"<<key<<" source="<<world<<"/"<<scene<<std::endl;
}
void LeaveStoryRoom(portable::ChapterHost& h,std::string_view owner) noexcept{
    if(!room || room->host!=&h || room->owner!=owner)return;
    storyRoomDraw=nullptr;
    const auto frames=room->frames;
    room.reset();
    h.trace<<"content room leave="<<owner<<" frames="<<frames<<std::endl;
}
void PlayStoryCue(portable::ChapterHost& h,std::string_view owner,const nlohmann::json& s){
    Require(room && room->host==&h && room->owner==owner,"unbound room cue");
    if(s.at("op")=="camera"){
        Require(bool(room->tracks),"missing room camera track");
        const auto name=story::Name(s.at("shot"));
        auto response=room->tracks->RunSingle({1,++room->cameraToken},name,s.value("wait",true));
        Require(std::get<std::int32_t>(response.value)!=0,"failed camera shot "+name);
        room->waiting=response.suspend;
        room->advance(0.f);
        h.trace<<"content room shot="<<name<<std::endl;
    }else{
        const auto id=story::Name(s.at("id"));
        room->pose(room->cast.at(id),s);
        h.trace<<"content room actor="<<id<<" clip="<<s.value("clip","")<<std::endl;
    }
}
bool StoryCueBusy(portable::ChapterHost& h,std::string_view owner){
    Require(room && room->host==&h && room->owner==owner &&
            h.scene_load_generation==room->generation,"stale private room");
    const auto now=h.render_scene_seconds;
    const auto dt=std::clamp(now-room->clock,0.f,1.f);
    room->clock=now;
    room->advance(dt);
    return room->waiting || room->moving;
}
int BindStoryEnemy(portable::ChapterHost& h,std::string_view owner,std::string_view key,bool gameOver){
    Require(!encounterOwner,"another encounter is active");
    auto data=resource(owner,key,false);
    // Reject bad references before the state machine can accept a battle.
    auto proof=ReadOriginalCombatData(ReadGameplayDatabasePackage(h.game_data));
    extend(proof,data);
    const auto id=story::Integer(data.at("id"));
    Encounter next;
    next.owner=owner;next.id=id;next.base=story::Integer(data.at("base"));next.rev=contentRevision;
    next.gameOver=gameOver;
    next.take(proof,&OriginalCombatData::monsters,id);
    if(data.contains("skills"))for(const auto& spec:data.at("skills")){
        const auto& table=spec.at("table");
        next.take(proof,table=="Skill"?&OriginalCombatData::skills:
                        table=="Magic"?&OriginalCombatData::magic:&OriginalCombatData::stunt,
                  story::Integer(spec.at("id")));
    }
    if(h.application_states->CombatComposition().IsRuntimeBound())next.mount(h,encounterTarget);
    encounter=std::move(next);
    encounterOwner=&h;
    encounterOverlay=[](ChapterHost& host,const EncounterTarget& target){
        encounter.mount(host,target);
    };
    return id;
}
void UnbindStoryEnemy(portable::ChapterHost& h,std::string_view owner) noexcept{
    if(encounterOwner!=&h || encounter.owner!=owner)return;
    encounter.release();
    encounterReturnFrame=nullptr;encounterOverlay=nullptr;encounterOwner=nullptr;encounter={};
    h.trace<<"content encounter released owner="<<owner<<std::endl;
}
}
