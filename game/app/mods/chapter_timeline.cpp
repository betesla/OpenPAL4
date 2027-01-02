#include "ui/game/ui_i18n.h"
#include "core/mods/scene_springs.h"
#include "chapter_timeline.h"
#include "live_state.h"
#include "scene_wallet.h"
#include "actor_snapshot.h"
#include "core/mods/scene_patch.h"
#include "core/mods/scene_surface.h"
#include "dev_provider.h"
#include "media/audio/scene_audio.h"
#include <cstdlib>
#include "scene_asset_loader.h"
#include "p0_bridge.h"
#include "party_bridge.h"
#include "core/mods/party.h"
#include "core/mods/scene_timeline.h"
#include "core/mods/scene_director.h"
#include "core/mods/media_track.h"
#include "core/mods/scene_interaction.h"
#include "core/mods/scene_repertoire.h"
#include "core/mods/ui_system.h"
#include "core/characters/actor_playback.h"
#include "core/scene/arena_source.h"
#include "core/session/cg.h"
#include "core/session/game_session.h"
#include "core/session/transient_stage.h"
#include "ui/game/dialog.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace pal4::mods {
namespace {
using namespace portable;

bool exploring(ChapterHost& h) {
    return ChapterWorldReady(h) && h.game && h.players.Prepared() && h.scene_renderer &&
        h.game_camera && h.arena_source && h.application_states &&
        h.application_states->CurrentStateId()==1u && h.controller.Initialized() && h.controller.State().enabled &&
        !h.loading_visible && !h.save_point_active && !h.graphics_handoff && !h.graphics_abandoned &&
        h.scene_ui.game_state!=10 && h.scene_ui.game_state!=2 &&
        !h.story_choice.View().visible && !h.world_map.View().visible && !h.trade.View().visible &&
        !h.quest_dialog.Visible() && !h.sliding_puzzle.visible() && !h.jigsaw_puzzle.visible() &&
        !(h.scene_cg && h.scene_cg->Active()) &&
        !(h.camera_tracks && (h.camera_tracks->Playing() || h.camera_tracks->Waiting())) &&
        (!h.game->Depth() || h.game->State()==ScriptState::finished) &&
        !(h.dialog && h.dialog->Visible());
}

void lookAt(GameCameraSystem& camera,const SceneFrame& f) {
    const auto dx=f.target[0]-f.eye[0], dy=f.target[1]-f.eye[1], dz=f.target[2]-f.eye[2];
    const auto horizontal=std::hypot(dx,dz);
    constexpr float degrees=180.f/std::numbers::pi_v<float>;
    camera.SetParameters(0,f.target,{std::atan2(dx,dz)*degrees,std::atan2(-dy,horizontal)*degrees,0},
                         std::hypot(horizontal,dy));
}

struct Player {
    std::shared_ptr<Actor> actor;
    std::uint32_t handle{};
    std::unique_ptr<ActorPlayback> playback;
    std::string lastClip;
    std::unique_ptr<secondary::Instance> spring;
};

struct Stage final:TransientStage {
    SceneTimeline timeline;
    std::vector<std::unique_ptr<Player>> players;
    const std::uint64_t generation;
    const std::uint64_t partyRevision;
    const bool usesParty;
    std::unique_ptr<SceneAudio> audio;
    std::optional<MediaTrack> mediaTrack;
    std::string subtitleText,markerState;
    std::uint64_t hintGeneration{},hintId{};
    bool retired{},audience{};
    int report{-1};

    Stage(ChapterHost& h,GameCameraSystem& view,const SceneSpec& spec)
        :TransientStage(h,view,spec.hidePlayers),timeline(spec,h.players.Slots().at(h.players.Leader()).position),
         generation(h.scene_load_generation),partyRevision(ActiveParty().revision()),
         usesParty(std::any_of(spec.actors.begin(),spec.actors.end(),[](const auto& a){return !a.party.empty();})) {}

    void build(const SceneSpec& original,bool preview) {
        const auto& spec=timeline.spec();
        origin=host.players.Slots().at(host.players.Leader()).position;
        nativeActors=original.interaction.contains("director") && original.interaction.value("nativeActors",false);
        const auto track=GetContent("media/track/"+spec.key.substr(6));
        if(track && !preview){
            const auto scene=GetContent(spec.key);
            if(!scene || scene->author.empty() || scene->author!=track->author)throw std::runtime_error("Media track signer differs from scene");
            mediaTrack=MediaTrack::Bind(track->text,original);
        }
        const secondary::Profiles profiles(original.interaction);
        const auto members=ActiveParty().scene();
        auto& renderer=*host.scene_renderer;
        SceneAssetLoader assets;
        std::map<std::pair<std::string,std::set<std::string>>,std::shared_ptr<Actor>> cache;
        auto token=0x6d000000u;
        const auto frame=timeline.frame();
        for (const auto& a:spec.actors) {
            auto model=a.object.empty()?a.model:a.object;
            if (!a.party.empty()) {
                const auto found=std::find_if(members.begin(),members.end(),[&](const auto& c){return c.id==a.party;});
                if (found==members.end()) throw std::runtime_error("Party member not in scene: "+a.party);
                model=found->model;
            }
            const bool scoped=scene_assets::scoped(a.model);
            if (scoped) model="stage_"+a.model.substr(6);
            if (!portable_path(model) || model.find('/')!=std::string::npos)
                throw std::runtime_error("Expected PALActor/PALObject basename: "+model);
            const auto directory=(a.object.empty()?"gamedata\\PALActor\\":"gamedata\\PALObject\\")+model+"\\";
            const auto& pose=frame.actors.at(players.size());
            auto& p=*players.emplace_back(std::make_unique<Player>());
            if (scoped) {
                std::set<std::string> clips;
                for(const auto& cue:a.clips)clips.insert(cue.clip);
                auto& shared=cache[{a.model,std::move(clips)}];
                if(!shared)shared=std::make_shared<Actor>(assets.load(spec.owner,a));
                p.actor=shared;
                host.trace<<"stage asset key="<<spec.key<<" owner="<<spec.owner<<" instance="<<a.id
                          <<" model="<<a.model<<" clips="<<p.actor->clips.size()<<std::endl;
            } else p.actor=std::make_shared<Actor>(host.arena_source->ReadOriginalActorResource(directory,model,{},true));
            do { ++token; } while (renderer.HasDynamicWorldActor(token));
            renderer.AddDynamicWorldActor(token,*p.actor,InstanceMatrix(pose.position,pose.yaw));
            p.handle=token;
            if (a.clips.empty()) continue;
            if(scoped){
                const auto binding=profiles.models.find(a.model.substr(6));
                if(binding!=profiles.models.end())
                    p.spring=std::make_unique<secondary::Instance>(profiles,binding->second);
            }
            p.playback=std::make_unique<ActorPlayback>(*p.actor,model,
                [this,directory,prefix=model+"\\",object=!a.object.empty(),scoped](std::string_view member) {
                    // Private clips have no CPK AMF side effects or fallback.
                    if (scoped) return std::optional<std::vector<std::uint8_t>>{};
                    if (!member.starts_with(prefix)) throw std::runtime_error("Foreign animation member");
                    if (!object) return ReadActorMember(host,member);
                    return host.arena_source->ReadObjectMember(directory,member.substr(prefix.size()));
                },ActorMessageCallback{},false,ActorClipLoader{},renderer.DynamicWorldActorAnimationConsumer(token));
        }
        sample();
    }
#include "chapter_timeline_gesture.inc"
    bool table{};
#include "chapter_timeline_attachment.inc"
#include "chapter_timeline_effects.inc"
    void tuneSprings(const Json& op){
        const auto role=op.value("role",std::string{});
        const int strength=directed::index(op.at("strength"),0,140);
        std::size_t affected=0;
        for(std::size_t i=0;i<players.size();++i){
            if(!role.empty() && timeline.spec().actors[i].id!=role)continue;
            if(auto& spring=players[i]->spring){
                spring->strength=strength;
                ++affected;
            }
        }
        if(!role.empty() && !affected)throw std::invalid_argument("Unknown spring actor");
        host.trace<<"stage spring strength="<<strength<<" instances="<<affected<<std::endl;
    }
    void sample() {
        if(activeStage==this)live::stage.ms=std::uint64_t(timeline.seconds()*1000.);
        bones.clear();props.clear();
        auto f=tracks.sample(timeline);
        if(table)poseTable(f);
        else if(audience && f.actors.size()>1){
            auto eye=f.actors[1].position;eye[1]+=48;
            const auto dx=f.target[0]-eye[0],dz=f.target[2]-eye[2];
            if(dx*dx+dz*dz>25)f.eye=eye;
        }
        effects(f);
        const auto mediaMs=static_cast<std::uint64_t>(timeline.seconds()*1000.);
        if(mediaTrack){
            const auto* cue=mediaTrack->subtitle(mediaMs);const auto next=cue?cue->text:std::string{};
            if(next!=subtitleText && host.interaction_hints){
                if(hintId)host.interaction_hints->Close(hintGeneration,hintId);
                subtitleText=next;hintId=0;
                if(cue){host.interaction_hints->ShowMessage(cue->text,0.5f,0.84f,float(cue->end-mediaMs)/1000.f);
                    const auto& view=host.interaction_hints->View();hintGeneration=view.generation;hintId=view.id;}
            }
            std::string marker;
            if(const auto* mark=mediaTrack->marker(mediaMs))marker=mark->name;
            if(activeStage==this)live::stage.marker=marker;
            if(marker!=markerState){markerState=marker;host.trace<<"stage media marker state="<<marker<<" ms="<<mediaMs<<std::endl;}
        }
        for (std::size_t i=0;i<players.size();++i) {
            auto& p=*players[i];
            auto pose=f.actors[i];
            if(mediaTrack)if(const auto* cue=mediaTrack->expression(timeline.spec().actors[i].id,mediaMs)){
                pose.clip=cue->clip;pose.time=double(mediaMs-cue->start)/1000.;pose.loop=false;
            }
            host.scene_renderer->SetDynamicWorldActorTransform(p.handle,InstanceMatrix(pose.position,pose.yaw));
            if (!p.playback) continue;
            if (p.lastClip!=pose.clip) {
                if (!p.playback->SelectCaseInsensitive(pose.clip))
                    throw std::runtime_error("Unavailable animation "+timeline.spec().actors[i].id+"/"+pose.clip);
                p.lastClip=pose.clip;
            }
            // Absolute sampling publishes real hierarchy matrices, without
            // advancing combat/AMF or replaying messages when seeking backwards.
            const auto seconds=pose.sample(p.playback->Duration());
            if(!p.spring)p.playback->Seek(seconds);
            else if(p.spring->sample(p.actor->dff_source.get(),p.lastClip,seconds,[&]{p.playback->Seek(seconds);})){
                host.trace<<"stage spring pose id="<<timeline.spec().actors[i].id<<" handle="<<p.handle
                          <<" clip="<<p.lastClip<<" frame="<<p.spring->motion.frames
                          <<" seconds="<<seconds<<" chains="<<p.spring->rig.chains.size()
                          <<" strength="<<p.spring->strength<<" maxDelta="<<p.spring->drift<<std::endl;
            }
        }
        attach(f);
        attachments(f);
        aim(f);
        lookAt(camera,f);
        publishSurface(f);
        if (report!=int(timeline.seconds())) {
            report=int(timeline.seconds());
            const auto eye=camera.Pose().eye;
            host.trace<<"stage sample key="<<timeline.spec().key<<" t="<<timeline.seconds()
                      <<" camera="<<eye[0]<<','<<eye[1]<<','<<eye[2];
            for (std::size_t i=0;i<players.size();++i) {
                const auto& p=*players[i];
                const auto& pos=f.actors[i].position;
                host.trace<<" actor="<<timeline.spec().actors[i].id<<" xyz="<<pos[0]<<','<<pos[1]<<','<<pos[2];
                if (p.playback) host.trace<<" clip="<<p.playback->Action()<<" time="<<p.playback->Time();
            }
            host.trace<<std::endl;
        }
    }
    void control(const SceneCommand& cmd) {
        if(cmd.operation=="seek"){
            if(audio && !audio->seek(static_cast<std::uint64_t>(cmd.value))){
                host.trace<<"stage audio seek unsupported key="<<timeline.spec().key<<std::endl;
                return;
            }
            if(audio)host.trace<<"stage audio seek accepted ms="<<cmd.value<<std::endl;
            timeline.seek(cmd.value/1000.);sample();
        }else if(cmd.operation=="pause" || cmd.operation=="resume"){
            const bool paused=cmd.operation=="pause";
            if(audio && !audio->pause(paused))throw std::runtime_error("Failed to change media pause state");
            if(audio)host.trace<<"stage audio pause="<<int(paused)<<std::endl;
            timeline.pause(paused);
        }
    }
    bool advance(float delta){
        if(!audio)return timeline.advance(delta);
        const auto ms=audio->milliseconds();
        if(!ms || timeline.seconds()>=timeline.spec().duration)return false;
        if(int(*ms/1000)!=report)
            host.trace<<"stage audio rendered key="<<timeline.spec().key<<" ms="<<*ms<<std::endl;
        timeline.seek(double(*ms)/1000.);
        return true;
    }
    void retire() override {
        if (retired) return;
        if(audio)audio->stop();
        if(hintId && host.interaction_hints)host.interaction_hints->Close(hintGeneration,hintId);
        if (activeStage==this){
            surface::frame={};
            if(nativeActors)actors::release(timeline.spec().owner);
            activeStage=nullptr;live::stage={};
        }
        std::size_t removed=0;
        for (auto& p:players) {
            p->playback.reset();
            if (p->handle && host.scene_renderer && host.scene_renderer->HasDynamicWorldActor(p->handle)) {
                host.scene_renderer->RemoveDynamicWorldActor(p->handle);
                if (!host.scene_renderer->HasDynamicWorldActor(p->handle)) ++removed;
            }
            p->handle=0;
        }
        players.clear();
        retired=true;
        host.trace<<"stage exit key="<<timeline.spec().key<<" t="<<timeline.seconds()<<" removed="<<removed<<std::endl;
    }
    ~Stage() { if (!retired) retire(); }
};
}

struct ChapterTimeline::State {
    SceneCatalog catalog;
    std::optional<std::uint64_t> revision,automatic;
    std::unique_ptr<GameCameraSystem> view;
    std::unique_ptr<Stage> stage;
    std::vector<SceneCommand> pending;

#include "chapter_timeline_venue.inc"
#include "chapter_timeline_repertoire.inc"
#include "chapter_timeline_director.inc"

    void stop() {
        clearDirectors();
        clearPanel();
        release();
        if (stage) stage->retire();
        stage.reset(); view.reset();
    }
    void refresh() {
        if (revision==contentRevision) return;
        stop();
        pending.clear();
        automatic.reset();
        revision=contentRevision;
        catalog={};
        SceneCatalog next;
        for (const auto& [key,src]:SelectedContent("scene/")) {
            if (src.author.empty()) throw std::runtime_error("Missing scene signer");
            next.add(key,src.package,src.text);
        }
        catalog=std::move(next);
    }
    void enter(ChapterHost& h,const SceneSpec& scene,bool preview=false,bool confirm=false) {
        if (activeStage && activeStage!=stage.get()) throw std::runtime_error("Another stage owns the chapter");
        // A scene receipt can join/move actors for this entrance. If assets
        // fail to bind, do not leave the party projection partially applied.
        auto before=ActiveParty();
        auto camera=std::make_unique<GameCameraSystem>();
        camera->SetCollision(false);
        std::unique_ptr<Stage> next;
        try {
            if (!preview && !DispatchPartyEvent("scene",static_cast<std::int32_t>(h.arena->description.id&0x7fffffff)))
                throw std::runtime_error("Party rejected scene entry");
            next=std::make_unique<Stage>(h,*camera,scene);
            next->build(catalog.all().at(scene.key),preview);
            if(!preview && !scene.audio.empty()){
                next->audio=std::make_unique<SceneAudio>();
                if(!next->audio->start("scene-audio/"+scene.owner+"/"+scene.audio+".mp3"))
                    throw std::runtime_error("Failed to open scene audio");
                h.trace<<"stage audio started key="<<scene.key<<" source="<<scene.audio<<std::endl;
            }
            if(confirm && (!venue::live || !venue::live->confirm()))
                throw std::runtime_error("Scene reservation expired");
        } catch (...) {
            ActiveParty()=std::move(before);
            throw;
        }
        if(stage)stage->retire();
        view=std::move(camera);
        stage=std::move(next);
        activeStage=stage.get();
        live::stage={scene.key,scene.owner,{},stage->players.size(),0};
        h.trace<<"stage enter key="<<scene.key<<" generation="<<h.scene_load_generation
               <<" actors="<<stage->players.size()<<" dynamic="<<h.scene_renderer->DynamicWorldActorCount()<<std::endl;
    }
    bool tick(ChapterHost& h,float delta) {
        refresh();
        if (catalog.all().empty()) return false;
        if (!exploring(h)) { pending.clear(); stop(); return false; }
        if (stage && (stage->retired || &stage->host!=&h || stage->generation!=h.scene_load_generation ||
                      (stage->usesParty && stage->partyRevision!=ActiveParty().revision()))) stop();
        const auto& desc=h.arena->description;
        const auto matches=[&](const SceneSpec& s){return s.map.empty() || s.map==desc.world+"/"+desc.scene || (s.interaction.contains("alternate") && s.interaction.at("alternate")==desc.world+"/"+desc.scene);};
        if (automatic!=h.scene_load_generation) {
            automatic=h.scene_load_generation;
            if (pending.empty()) for (const auto& [key,s]:catalog.all())
                if (s.autoStart && matches(s)) pending.push_back({key,"play",0});
        }
        directorTick(h,matches);
        nearby(h,matches);
        scriptedInput(h);
        bool changed=false;
        for (const auto& command:std::exchange(pending,{})) {
            const auto& spec=catalog.all().at(command.key);
            if (!matches(spec)) continue;
            const auto& op=command.operation;
            if(spec.interaction.contains("director")){
                direct(h,spec,"choice",command.value);
            }else if(spec.interaction.contains("roster")){
                tableAction(h,spec,command);
            }else if(!spec.interaction.is_null()){
                interaction(h,spec,command);
            }else if (op=="play") {
                release();
                enter(h,spec);
            } else {
                if (!stage || stage->timeline.spec().key!=spec.key) continue;
                if (op=="stop") stop();
                else stage->control(command);
            }
            h.trace<<"stage control key="<<spec.key<<" action="<<op<<" value="<<command.value<<std::endl;
            changed=true;
        }
        if (!stage) return false;
        if (!changed && !stage->timeline.paused()) {
            if (!stage->advance(delta)) {
                const auto& current=catalog.all().at(stage->timeline.spec().key);
                if(current.interaction.contains("director")){
                    stage->retire();stage.reset();view.reset();ui::scenePan={};
                    directors.at(current.key).timers.clear();direct(h,current,"end");return bool(stage);
                }
                if(stage->table && selection.playing){finishSong(h,catalog.all().at(table.key));return true;}
                stop(); return false;
            }
            stage->sample();
        }
        return true;
    }
};

ChapterTimeline::ChapterTimeline():state_(std::make_unique<State>()) {
    BindSceneActions([this](auto owner,auto method,auto result) {
        auto& s=*state_;
        if (s.revision!=contentRevision || s.pending.size()>=16) return;
        if (auto cmd=s.catalog.action(owner,method,result)) s.pending.push_back(std::move(*cmd));
    });
}
ChapterTimeline::~ChapterTimeline() {
    BindSceneActions({});
    Stop();
}
void ChapterTimeline::Stop() {
    state_->pending.clear();
    state_->stop();
}
bool ChapterTimeline::Cancel() {
    const bool active=state_->stage && !state_->stage->retired;
    Stop();
    return active;
}
bool ChapterTimeline::Tick(portable::ChapterHost& h,float delta,bool available) {
    if (!available) { Stop(); return false; }
    try { return state_->tick(h,delta); }
    catch (const std::exception& e) {
        const int held=venue::live ? venue::live->held : 0;
        Stop();
        if(held)h.trace<<"venue abort released="<<held<<" held="<<(venue::live ? venue::live->held : 0)<<std::endl;
        h.trace<<"stage rejected: "<<e.what()<<std::endl;
        return false;
    }
}
}
