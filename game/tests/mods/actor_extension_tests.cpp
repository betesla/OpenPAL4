#include "core/extensions/actors/actors.h"
#include "core/extensions/actors/render_policy.h"
#include "core/characters/actor_dff_source.h"
#include "core/characters/actor_playback.h"
#include "app/mods/content_provider.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace pal4::actors;
using namespace pal4::portable;

void Check(bool ok,const char* what) {
    if (!ok) throw std::runtime_error(what);
}
constexpr Matrix identity{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
Actor MakeActor(unsigned clips=3) {
    Actor actor;
    actor.frames.push_back({-1,identity});
    actor.palettes.push_back({0,identity});
    actor.influences.push_back({{0,0,0,0},{1,0,0,0}});
    actor.mesh.vertices.resize(1);
    actor.bind_normals=std::vector<Vector>{{1,0,0}};
    actor.render_bindings.emplace().materials.push_back({255,255,255,77});
    for (unsigned i=1;i<=clips;++i) {
        AnimationClip clip;
        clip.name="C"+std::to_string(100+i).substr(1);
        clip.duration=1;
        AnimationTrack track;
        track.frame=0;
        track.keys.push_back({0,{0,0,0,1},{0,0,0}});
        track.keys.push_back({1,{0,0,0,1},{1,0,0}});
        clip.tracks.push_back(track);
        actor.clips.push_back(clip);
    }
    return actor;
}

void PlaybackTest(const pal4::mods::TextContent& input) {
    auto actor=MakeActor();
    const auto read=[](std::string_view){return std::optional<std::vector<std::uint8_t>>{};};
    std::vector<Vertex> output;
    std::vector<Matrix> frames;
    const auto original=[&]{
        ActorPlayback player(actor,"101",read);
        player.Sample(output,&frames);
        Check(frames.at(0)==identity && output.at(0).position[2]==0,"unmodified playback");
    };
    original();
    {
        auto lease=Mount(std::optional{input});
        Check(lease->ApplyMaterial("101",actor),"local channel patch");
        Check(actor.render_bindings->materials.at(0)==std::array<std::uint8_t,4>{160,205,230,77},
              "merge preserves alpha");
        Check(!lease->ApplyMaterial("104",actor),"unrelated model");
        ActorPlayback player(actor,"101",read);
        player.SampleFrames(frames);
        Check(frames.at(0)[14]==0.375f,"pose stack");
        player.Sample(output);
        Check(output.at(0).position[0]==0.125f && output.at(0).position[2]==0.375f,"real playback skin");
        player.Sample(output,&frames);
        Check(output[0].position[2]==0.375f && frames[0][14]==0.375f,"multipass");
        Check(actor.frames.at(0).local==identity && actor.mesh.vertices[0].position[0]==0,"source unchanged");
    }
    original();
}

void NativeTest(const pal4::mods::TextContent& input) {
    auto actor=MakeActor();
    actor.frames.push_back({0,identity});
    actor.dff_source=std::make_shared<ActorDffSource>();
    RegisterModel(actor,"101");
    Actor copy=actor;
    Check(ModelOf(copy)=="101" && ModelOf(MakeActor()).empty(),"DFF owner identity");
    {
        auto lease=Mount(std::optional{input});
        std::array<Matrix,2> snapshot{identity,identity};
        auto policy=lease->Decorate(ModelOf(copy),"C01",copy,snapshot);
        Check(policy.owner==input.package && policy.generation==input.generation && policy.lock==input.lock
              && policy.posed && !policy.shadow && snapshot[0][12]==.125f && snapshot[0][14]==.375f
              && std::abs(snapshot[1][14]-.525f)<1e-6f && copy.frames[1].local==identity,"native frozen pose");
        std::array<DrawAppearance,2> materials{};
        materials[0].visible=true;
        materials[0].color=materials[1].color={1,1,1,.5f};
        policy.Apply(materials);
        Check(materials[0].color[0]==.42f && std::abs(materials[0].color[1]-.738f)<1e-6f
              && materials[0].color[3]==.5f && materials[0].modulate_material==true
              && materials[1].color[0]==1 && !materials[1].modulate_material,"native RGB only");
        snapshot={identity,identity};
        Check(!lease->Decorate("103","C01",copy,snapshot).Enabled() && snapshot[0]==identity,"other actor");
        const auto walk=lease->Decorate("101","C02",copy,snapshot);
        Check(walk.tint[1]==.82f && snapshot[1][14]==.375f,"no stale idle overlay");
        copy.borrowed_skin_bind_frames=std::vector<Matrix>(2,identity);
        snapshot={identity,identity};
        const auto shadow=lease->Decorate("101","C01",copy,snapshot);
        Check(shadow.shadow && shadow.tint==Vector{1,1,1} && snapshot[0][14]==.375f,"shadow stays neutral");
    }
    Check(!Active() && actor.frames[0].local==identity,"unmounted leaves original pose");
}

void AtomicTest(pal4::mods::TextContent input) {
    auto json=nlohmann::json::parse(input.text);
    std::vector<std::string> required;
    const auto fixture=MakeActor(90);
    for (const auto& clip:fixture.clips) {
        const auto id="action."+clip.name;
        required.push_back(id);
        json["group"]["actions"][id]=clip.name;
    }
    input.text=json.dump();
    auto lease=Mount(std::optional{input});
    Catalog catalog;
    for (auto key:{"106","107","story"}) {
        catalog[std::string("model.")+key]={"demo.costume.rig.v1",std::make_shared<Actor>(MakeActor(90))};
        catalog[std::string("shadow.")+key]={"demo.costume.rig.v1",std::make_shared<Actor>(MakeActor())};
    }
    Check(lease->Bind(catalog,required),"full bind");
    auto installed=lease->Current();
    Check(installed->scenes.at("explore").body==catalog.at("model.106").actor &&
          installed->scenes.at("combat").body==catalog.at("model.107").actor &&
          installed->scenes.at("story").shadow==catalog.at("shadow.story").actor &&
          installed->actions.at("action.C90")=="C90" && installed->author==input.author,"atomic selection");
    for (const auto* scene:{"explore","combat","story"}) {
        const auto frame=installed->SampleScene(scene,"action.C90",0.25f);
        Check(frame.body.at(0).position[0]==0.25f && frame.shadow.at(0).position[0]==0.25f,"shared shadow pose");
    }
    auto bad=catalog;
    bad.erase("shadow.story");
    Check(!lease->Bind(bad,required) && lease->Current()==installed,"shadow fallback");
    bad=catalog;
    bad.at("model.106").rig="unrelated";
    Check(!lease->Bind(bad,required) && lease->Current()==installed,"rig fallback");
    bad=catalog;
    bad.at("model.107").actor=std::make_shared<Actor>(MakeActor(89));
    Check(!lease->Bind(bad,required) && lease->Current()==installed,"one missing animation");
    auto invalid=std::make_shared<Actor>(MakeActor(90));
    invalid->clips[0].tracks[0].frame=2;
    bad.at("model.107").actor=invalid;
    Check(!lease->Bind(bad,required) && lease->Current()==installed,"invalid track");
}

void Samples() {
    auto actor=MakeActor();
    Stack stack(actor,{
        [](auto,std::span<Matrix> m){m[0][13]+=1;},
        [](auto,std::span<Matrix> m){m[0][13]*=2;}
    },{
        [](Sample t,std::span<Vertex> v,std::span<Vector> n){
            v[0].position[1]+=3;
            n[0][1]=t.revision==99?std::numeric_limits<float>::quiet_NaN():1;
        },
        [](auto,std::span<Vertex> v,std::span<Vector> n){v[0].position[1]*=2;n[0][1]+=1;}
    });
    std::vector<Matrix> pose;
    unsigned revision=0;
    for (float time:{0.25f,0.75f,0.5f,0.f,1.f}) {
        SampleActorClipFrames(actor,&actor.clips[0],time,AnimationTimeMode::clamp,pose);
        Sample sample{0,time,0,++revision};
        for (int pass=0;pass<3;++pass) {
            const auto* batch=stack.Evaluate(sample,pose);
            Check(batch && batch->vertices[0].position[0]==time && batch->vertices[0].position[1]==10,
                  "forward/reverse/seek skin");
            Check(std::abs(batch->normals[0][1]-2/std::sqrt(5.f))<1e-5f,"normal chain");
        }
        Check(stack.Evaluations()==revision,"same sample integrated twice");
    }
    Check(stack.Evaluate({0,0,0,98},{})->vertices[0].position[0]==1,"bad count fallback");
    pose[0][12]=15;
    Check(stack.Evaluate({0,0,0,99},pose)->vertices[0].position[0]==1,"bad normal fallback");
}

void Travel(const pal4::mods::TextContent& input) {
    auto lease=Mount(std::optional{input});
    std::array<unsigned,3> legal{0,1,2};
    for (const auto view:{View::explore,View::story,View::hit,View::menu,View::explore}) {
        const auto role=lease->Select(view,0,3,0,legal);
        Check(role.trigger==3 && role.leader==(view==View::explore?2u:0u) &&
              role.observer==(view==View::explore?1u:0u),"leader/trigger/observer");
    }
    Check(lease->Select(View::explore,0,3,0,{}).leader==0,"leader retired");
    Journey trip;
    auto route=lease->Travel();
    Check(!trip.Begin("low",route,100199,true,false) && !trip.Begin("locked",route,100200,false,false)
          && !trip.Begin("teleport",route,100200,true,true),"base eligibility");
    using E=Journey::Event;
    unsigned count=0;
    Journey::Commit commit=[&](std::string_view token,std::string_view target){
        ++count;
        Check(target=="pal4.shennong" && !trip.OwnsControl() && !trip.Advance(token,E::skip,commit),"reentry");
    };
    for (auto event:{E::coldFailure,E::skip,E::arrive}) {
        const auto id="travel."+std::to_string(count);
        Check(trip.Begin(id,route,100200,true,false) && trip.OwnsControl(),"journey grant");
        Check(!trip.Advance("foreign",E::skip,commit),"wrong token");
        if (event==E::arrive) Check(!trip.Advance(id,E::ready,commit),"warmup");
        Check(trip.Advance(id,event,commit) && !trip.Advance(id,E::arrive,commit) &&
              !trip.Begin(id,route,100200,true,false),"commit once");
    }
    Check(count==3,"arrival scripts");
}
}

int main(int argc,char** argv) try {
    Check(argc==2,"pass actors.json");
    std::ifstream file(argv[1]);
    Check(file.good(),"input");
    const pal4::mods::TextContent input{"demo.costume","fixture-author","fixture-digest","fixture-lock",
        std::string(std::istreambuf_iterator<char>(file),{}),1};
    PlaybackTest(input);
    NativeTest(input);
    AtomicTest(input);
    Samples();
    Travel(input);
    std::cout<<"ActorPlayback: real sample, 3 scenes, 90 synthetic actions, 3 single arrivals\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
