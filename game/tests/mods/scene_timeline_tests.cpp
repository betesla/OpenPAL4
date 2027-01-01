#include "core/mods/scene_springs.h"
#include "core/mods/scene_timeline.h"
#include "core/mods/scene_assets.h"
#include "core/mods/scene_director.h"
#include "core/mods/scene_patch.h"
#include "core/mods/scene_surface.h"
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include "core/mods/scene_repertoire.h"
#include "core/mods/scene_interaction.h"
#include "app/mods/scene_wallet.h"
#include <iostream>
#include <limits>

namespace {
using namespace pal4::mods;
void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class Fn> void rejects(Fn fn) {
    try { fn(); } catch (const std::exception&) { return; }
    throw std::runtime_error("unexpected scene acceptance");
}
const std::string source=R"({
    "schema":1,"duration":4,"autoStart":true,"map":"M01/1",
    "controls":{"play":"show","pause":"freeze","seek":"slide","resume":"go","stop":"halt"},
    "camera":[[0,0,120,-300,0,80,0],[4,100,120,-300,100,80,0]],
    "actors":[
        {"id":"first","model":"106","path":[[0,0,0,0,0],[2,100,0,0,180]],
         "clips":[{"at":0,"clip":"C01","speed":2,"loop":true},{"at":2,"clip":"C02","offset":1,"speed":-1}]},
        {"id":"second","party":"demo.stage:friend","path":[[0,30,0,0,0]],
         "clips":[{"at":0,"clip":"C01","speed":-1,"loop":true}]},
        {"id":"prop","object":"M001","path":[[0,0,0,-40,90]]}
    ]})";

void springs(){
    using namespace pal4::mods::secondary;
    auto j=Json::parse(R"({
      "models":{"unit":["clip"]},
      "poseProfiles":{"clips":["clip"],"models":{"unit":{"rig":0,"radius":[1,1,1,1,1,1,1,1]}},
        "rigs":[{"ids":[7,12,15],"parents":[-1,0,1],"trunk":[0,1],
         "links":[[-1,-1],[-1,-1],[-1,-1],[-1,-1],[-1,-1],[-1,-1],[-1,-1],[-1,-1]],
         "chains":[[1,2,0]]}]}})");
    Profiles profiles(j);
    Instance first(profiles,profiles.models.at("unit")),second(profiles,profiles.models.at("unit"));
    const std::array<Joint,3> base{{{7,-1,{0,5,0},{0,0,0,1}},{12,0,{0,1,0},{0,0,0,1}},{15,1,{0,5,0},{0,0,0,1}}}};
    int token=1;
    auto step=[&](Instance& actor,float at,float move){
        auto pose=base;pose[0].t[0]=move;
        actor.sample(&token,"clip",at,[&]{
            auto* layer=pal4::portable::LocalPoseScope::match(&token);
            require(layer && !pal4::portable::LocalPoseScope::match(&j),"scoped local skeleton");
            layer->evaluate(pose);
            require(!pal4::portable::LocalPoseScope::match(&token),"one submission per lease");
        });
        require(!pal4::portable::LocalPoseScope::current,"pose lease leaked");
        require(pose[0].t[0]==move && pose[1].t==base[1].t && pose[2].t==base[2].t &&
                pose[0].q==base[0].q && pose[2].q==base[2].q,"non-chain pose changed");
        return pose[1].q;
    };
    require(step(first,0,0)==base[1].q,"spawn must reset");
    const auto bent=step(first,.03f,2);
    require(first.drift>.01f && bent!=base[1].q && std::abs(bent[2]*bent[2]+bent[3]*bent[3]-1)<.0001f,
            "real inertial response");
    require(step(second,.03f,2)==base[1].q,"shared mesh leaked state");
    require(step(first,.03f,2)==bent && first.motion.frames==2,"paused pose advanced");
    first.strength=0;require(step(first,.04f,3)==base[1].q && first.drift==0,"strength zero");
    first.strength=140;require(step(first,.06f,4)!=base[1].q,"resume spring");
    require(step(first,.40f,2)==base[1].q && step(first,.02f,4)==base[1].q,"seek must reset");
    first.strength=141;rejects([&]{step(first,.05f,2);});
    first.strength=100;
    first.rig.ids[0]=42;rejects([&]{step(first,.06f,1);});
    require(!pal4::portable::LocalPoseScope::current,"exception leaked lease");
    for(const auto* path:{"/poseProfiles/rigs/0/chains/0/0","/poseProfiles/rigs/0/trunk/1",
                           "/poseProfiles/rigs/0/parents/1","/poseProfiles/models/unit/radius/0"}){
        auto bad=j;bad[Json::json_pointer(path)]=300;rejects([&]{(void)Profiles(bad);});
    }
}

void playback() {
    SceneCatalog catalog;
    catalog.add("scene/main","demo.stage",source);
    auto doc=Json::parse(source);
    doc["map"]="Q01/1";
    catalog.add("scene/other","demo.other",doc.dump());
    auto command=catalog.action("demo.other","show",0);
    require(command && command->key=="scene/other","scene owner isolation");
    require(!catalog.action("demo.stage","show",-1) && !catalog.action("demo.other","unknown",1),"invalid receipt");
    BindSceneActions([&](auto owner,auto method,auto result){command=catalog.action(owner,method,result);});
    SceneAction("demo.stage","slide",1250);
    BindSceneActions({});
    require(command && command->operation=="seek" && command->value==1250 && command->key=="scene/main","action routing");
    SceneTimeline clock(catalog.all().at("scene/main"),{2,3,4});
    require(clock.spec().hidePlayers,"avoid duplicate party visuals");
    require(clock.advance(1),"advance");
    const auto one=clock.frame();
    require(one.eye==ScenePoint{27,123,-296} && one.target==ScenePoint{27,83,4},"camera path");
    require(one.actors.size()==3 && one.actors[0].position==ScenePoint{52,3,4} && one.actors[0].yaw==90,"path and heading");
    require(one.actors[0].sample(1.5f)==.5f && one.actors[1].sample(1.5f)==.5f,"independent clip clocks");
    require(one.actors[2].clip.empty(),"static prop");
    clock.pause(true);
    require(clock.advance(5) && clock.seconds()==1,"pause");
    clock.seek(2);
    require(clock.frame().actors[0].clip=="C02" && clock.frame().actors[0].sample(2)==1,"seek boundary");
    clock.seek(1);
    require(clock.frame().actors[0].clip=="C01","backward seek");
    clock.pause(false);
    require(clock.advance(7) && clock.seconds()==4 && !clock.advance(.01),"display endpoint once and exit");
    require(clock.frame().actors[0].sample(2)==0 && clock.frame().actors[0].position[0]==102,"last pose hold");
    rejects([&]{clock.advance(-1);});
    rejects([&]{clock.seek(std::numeric_limits<double>::quiet_NaN());});
    rejects([&]{one.actors[0].sample(0);});
    auto loop=clock.spec();
    loop.absolute=loop.loop=true;
    SceneTimeline repeat(loop,{1,1,1});
    require(repeat.advance(13) && repeat.seconds()==1 && repeat.frame().eye[0]==25,"loop/absolute");
}

void rejection() {
    SceneCatalog catalog;
    catalog.add("scene/demo","demo.stage",source);
    rejects([&]{catalog.add("scene/demo","demo.other",source);});
    rejects([&]{catalog.add("scene/other","demo.other",source);});
    const auto sourceDoc=Json::parse(source);
    const auto invalid=[&](Json doc) {
        rejects([&]{SceneCatalog{}.add("scene/demo","demo.stage",doc.dump());});
    };
    auto j=sourceDoc; j["actors"][0]["model"]="../escape"; invalid(j);
    j=sourceDoc; j["actors"][1]["id"]="first"; invalid(j);
    j=sourceDoc; j["actors"][0]["path"][1][0]=0; invalid(j);
    j=sourceDoc; j["actors"][0]["clips"][1]["at"]=5; invalid(j);
    j=sourceDoc; j["controls"]["stop"]="show"; invalid(j);
    j=sourceDoc; j["loop"]=true; j.erase("controls"); invalid(j);
    j=sourceDoc; j["camera"][1]={4,0,40,300,0,80,0}; invalid(j);
    j=sourceDoc; j["autoStart"]=false;
    rejects([&]{catalog.add("scene/b","demo.stage",j.dump());});
    rejects([&]{catalog.add("scene/../bad","demo.other",j.dump());});
    rejects([&]{SceneCatalog{}.add("scene/demo","demo.stage","{\"schema\":1,"+source.substr(1));});
    require(catalog.all().size()==1,"preserve valid catalog");
}

void scoped_assets() {
    auto scene=Json::parse(source);
    scene.erase("controls");
    scene["actors"][0]["model"]="asset:guest";
    scene["actors"][0]["clips"][0]["clip"]="turn";
    scene["actors"][0]["clips"][1]["clip"]="wave";
    Json other=scene["actors"][0];
    other["id"]="second";
    other["clips"][0]["speed"]=0.5;
    scene["actors"][1]=other;
    const auto folder=scene_assets::folder("demo.stage","asset:guest");
    require(folder=="scene-assets/demo.stage/guest/","package-local path");
    require(scene_assets::texture("Guest_1")=="textures/guest_1.png","RW case");
    rejects([] {scene_assets::texture("../guest");});
    rejects([] {scene_assets::folder("demo.stage","asset:../other");});
    rejects([] {scene_assets::animation("sub/name");});
    require(!scene_assets::owned("vfs/"+folder+"model.dff","demo.other"),"owner mismatch");
    require(!scene_assets::owned("vfs/"+folder+"clips/a.amf","demo.stage"),"events not allowed");
    SceneCatalog catalog;
    catalog.add("scene/local","demo.stage",scene.dump());
    SceneTimeline timeline(catalog.all().at("scene/local"));
    timeline.seek(.5);
    const auto poses=timeline.frame().actors;
    require(poses[0].clip=="turn" && poses[0].time==1 && poses[1].time==.25,"instance-local clocks");
    for (const auto* id:{"asset:","asset:Demo","asset:a/b","asset:con","asset:demo.test:guest"}) {
        auto doc=scene;
        doc["actors"][0]["model"]=id;
        rejects([&]{SceneCatalog{}.add("scene/local","demo.stage",doc.dump());});
    }
    auto doc=scene;
    doc["actors"][0]["clips"][0]["clip"]="C01";
    rejects([&]{SceneCatalog{}.add("scene/local","demo.stage",doc.dump());});

    Package pkg;
    pkg.verified_signer="test";
    pkg.manifest=Json::parse(R"({"id":"demo.stage","version":"1.0.0","digest":"abc","resources":{}})");
    Json lock=Json::parse(R"({"resources":{},"packages":{"demo.stage":{"version":"1.0.0","digest":"abc"}}})");
    const auto add=[&](const std::string& key,const std::string& file,const std::string& data) {
        lock["resources"][key]="demo.stage";
        pkg.manifest["resources"][key]="content/"+file;
        pkg.files.emplace("content/"+file,data);
    };
    add("scene/local","scene.json",scene.dump());
    add("vfs/"+folder+"model.dff","body","body");
    add("vfs/"+folder+"textures/guest_1.png","skin","texture");
    add("vfs/"+folder+"clips/turn.anm","turn","turn");
    const auto validate=[&]{ValidateScenes(lock,Library{{"demo.stage",pkg}});};
    rejects(validate); // missing wave
    add("stream/"+folder+"clips/wave.anm","wave","descriptor");
    validate();
    lock["resources"]["vfs/"+folder+"textures/guest_1.png"]="demo.other";
    rejects(validate);
    lock["resources"]["vfs/"+folder+"textures/guest_1.png"]="demo.stage";
    add("vfs/"+folder+"clips/wave.anm","duplicate","wave");
    rejects(validate); // cannot shadow a stream with a second inline file
}

void directors(){
    const auto declaration=Json::parse(R"({"schema":1,"map":"example/1","duration":5,
        "camera":[[0,0,1,40,0,0,0]],"actors":[],"controls":{"choice":"tap"},
        "interaction":{"director":"produce","wallet":false,"models":{"player":["rest","wave"]},
                       "preload":{"player":["wave"]},"tracks":{}}})");
    SceneCatalog catalog;
    catalog.add("scene/show","demo.show",declaration.dump());
    const auto& s=catalog.all().at("scene/show");
    auto cmd=Json::parse(R"({"op":"scene.spawn","duration":5,"camera":[[0,0,1,40,0,0,0]],
        "actors":[{"id":"lead","model":"player","path":[[0,0,0,0,0]],"clips":[{"clip":"rest","at":0}]}]})");
    auto show=directed::spawn(s,cmd);
    require(directed::actor(show,"lead")==0,"explicit role");
    directed::checkClip(show.actors[0],"wave");
    rejects([&]{directed::actor(show,"missing");});
    rejects([&]{directed::checkClip(show.actors[0],"other");});
    SceneTimeline timeline(show,{2,0,0});
    directed::Tracks edits;
    timeline.seek(1);
    const auto update=Json::parse(R"({"op":"scene.patch","actors":[{"role":"lead","path":[[0,0,0,0,0],[1,10,0,0,0]],
        "clips":[{"at":0,"clip":"wave"}]}],"camera":[[0,2,5,30,0,0,0],[1,12,5,30,0,0,0]]})");
    edits.patch(timeline,{2,0,0},update);
    timeline.seek(1.5);
    const auto changed=edits.sample(timeline);
    require(changed.eye[0]==9 && changed.actors[0].position[0]==7 &&
        changed.actors[0].clip=="wave" && changed.actors[0].time==.5,"relative overlay sampling");
    for(const auto* bad:{R"({"actors":[{"role":"lead","model":"foreign"}]})",
        R"({"actors":[{"role":"unknown","hidden":true}]})",
        R"({"actors":[{"role":"lead"},{"role":"lead"}]})",
        R"({"actors":[{"role":"lead","clips":[{"at":0,"clip":"unbound"}]}]})",
        R"({"actors":[{"role":"lead","path":[[0,0,0,0,0],[0,1,0,0,0]]}]})",
        R"({"camera":[[0,10,0,0,0,0,0],[1,-10,0,0,0,0,0]]})"})
        rejects([&]{edits.patch(timeline,{2,0,0},Json::parse(bad));});
    require(edits.sample(timeline).actors[0].position[0]==7,"invalid patch damaged prior tracks");
    edits.patch(timeline,{2,0,0},Json::parse(R"({"actors":[{"role":"lead","hidden":true}]})"));
    require(edits.hidden.contains(0),"hide role");
    edits.patch(timeline,{2,0,0},{{"reset",true}});
    require(edits.hidden.empty() && edits.sample(timeline).actors[0].clip=="rest" &&
            timeline.seconds()==1.5,"restore without restart");
    const std::array<float,16> unit={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto center=surface::project(unit,{0,0,0});
    require(center && center->x==.5f && !surface::project(unit,{0,0,2}),"project clipped point");
    surface::Frame board;
    board.hits={{*center,30,3},{{.5f,.5f,-.25f},30,1}};
    require(board.pick(.5f,.5f,2)==1 && board.pick(.54f,.5f,2)==-1,"near hit / widescreen rejection");
    cmd["actors"][0]["clips"][0]["clip"]="undeclared";
    rejects([&]{directed::spawn(s,cmd);});
    cmd["actors"][0]["model"]="../outside";
    rejects([&]{directed::spawn(s,cmd);});
    directed::Panel panel;
    panel.present(Json::parse(R"([{"slot":0,"id":101,"text":"Go"}])"));
    rejects([&]{panel.present(Json::parse(R"([{"slot":0,"id":1,"text":"1"},{"slot":0,"id":2,"text":"2"}])"));});
    require(panel.bindings.at(0)==101,"atomic menu replacement");
    if(const char* root=std::getenv("PAL4_DIRECTOR_REPLAY")){
        for(const auto* variant:{"trio","festival"}){
            auto dir=std::filesystem::path(root)/variant;
            std::ifstream declarationFile(dir/"scene.json"),receiptFile(dir/"receipts.json");
            auto doc=Json::parse(declarationFile),events=Json::parse(receiptFile);
            SceneCatalog signedCatalog;
            signedCatalog.add("scene/replay","demo.replay",doc.dump());
            const auto& origin=signedCatalog.all().at("scene/replay");
            SceneSpec active;
            int spawns=0;
            directed::Tracks patches;
            std::optional<SceneTimeline> replay;
            for(const auto& e:events)for(const auto& op:e.at("result").at("commands")){
                if(op.at("op")=="scene.spawn"){
                    active=directed::spawn(origin,op);++spawns;
                    replay.emplace(active);patches={};
                    SceneTimeline clock(active);
                    require(clock.frame().actors.size()==active.actors.size(),"dynamic stage");
                    clock.seek(active.duration);(void)clock.frame();
                }else if(op.at("op")=="scene.patch"){
                    require(bool(replay),"patch outside a scene");
                    replay->seek(e.at("snapshot").at("ms").get<double>()/1000.);
                    patches.patch(*replay,{},op);
                    (void)patches.sample(*replay);
                }else if(op.at("op")=="scene.close")replay.reset();
                else if(op.at("op")=="ui.present")panel.present(op.at("buttons"));
                else if(op.at("op")=="fx.emit" || op.at("op")=="camera.look"){
                    for(auto key:{"from","to","eye","target"})if(op.contains(key) && op.at(key).is_object())
                        (void)directed::actor(active,op.at(key).at("role"));
                }
                else if(op.contains("role")){
                    auto i=directed::actor(active,op.at("role"));
                    if(op.contains("clip"))directed::checkClip(active.actors[i],op.at("clip").get<std::string>());
                    if(op.contains("carrier"))(void)directed::actor(active,op.at("carrier"));
                }
            }
            require(spawns>=3,"missing director replay");
            std::cout<<variant<<" replayed spawns="<<spawns<<" events="<<events.size()<<'\n';
        }
    }
}
void repertoire(){
    auto doc=Json::parse(R"({"schema":1,"duration":3600,"absolute":true,"map":"demo/1",
        "controls":{"choice":"act","stop":"quit"},"camera":[[0,0,50,160,0,0,0]],
        "actors":[{"id":"a","model":"asset:a","path":[[0,0,0,0,0]],
                   "clips":[{"at":0,"clip":"sit"},{"at":1,"clip":"greet"},{"at":2,"clip":"bow"}]},
                  {"id":"b","model":"asset:b","path":[[0,0,0,0,0]],"clips":[{"at":0,"clip":"pour"}]}],
        "interaction":{"npc":"5","near":50,"intro":"Hello","stage":[0,0,0],"seats":[[0,0,120,180],[40,0,120,180]],
                       "guests":[],"host":"a","server":"b","roster":[],"gap":30,"tip":1,
                       "songs":[{"name":"track","clip":"play","audio":"sound","duration":80,
                                 "camera":[[0,0,50,160,0,0,0]]}]}})");
    for(int n=0;n<15;++n){
        auto id="m"+std::to_string(n);
        doc["interaction"]["roster"].push_back(Json{{"id",id},{"name",id},{"family",std::to_string(n/2)},{"price",10}});
    }
    SceneCatalog catalog;
    catalog.add("scene/set","demo.venue",doc.dump());
    const auto& s=catalog.all().at("scene/set");
    venue::Repertoire q;
    q.seat=1;q.song=0;q.rng.seed(123);
    q.draw(s.interaction);
    const auto first=q.line[0];
    for(int n=1;n<=5;++n){
        q.picks=(1u<<n)-1;
        q.draw(s.interaction);
        std::set<Json> families;
        for(int i=0;i<6;++i)families.insert(q.member(s.interaction,i).at("family"));
        require(families.size()==6 && q.line[0]==first && q.price(s.interaction)==10*n,"redraw");
        require(q.instantiate(s,false).actors.size()==8,"preview");
        const auto show=q.instantiate(s,true);
        require(show.audio=="sound" && show.actors.size()==std::size_t(n+2),"cast");
    }
    doc["interaction"]["songs"][0]["audio"]="../bad";
    rejects([&]{SceneCatalog{}.add("scene/set","demo.venue",doc.dump());});
}
void venue_interactions(){
    auto doc=Json::parse(source);
    doc["autoStart"]=false;
    doc["interaction"]=Json::parse(R"({"npc":"first","seats":["second"],"prop":"prop","gap":30,"tip":10,"cast":[]})");
    doc["controls"]=Json::object();
    for(const auto* op:{"npc","seat","cast","prop","reserve","confirm","cancel","tip","stop"})
        doc["controls"][op]=op;
    for(int i=0;i<6;i++){
        auto actor=doc["actors"][0];
        actor["id"]="guest"+std::to_string(i);
        doc["actors"].push_back(actor);
        doc["interaction"]["cast"].push_back(Json{{"id",actor["id"]},{"price",i+1}});
    }
    SceneCatalog catalog;
    catalog.add("scene/venue","demo.stage",doc.dump());
    const auto& spec=catalog.all().at("scene/venue");
    venue::Selection selection;
    rejects([&]{selection.choose(spec,"seat",1);});
    selection.choose(spec,"npc",1);
    rejects([&]{selection.choose(spec,"seat",2);});
    selection.choose(spec,"seat",1);
    selection.choose(spec,"prop",1);
    rejects([&]{selection.choose(spec,"cast",63);});
    rejects([&]{selection.choose(spec,"cast",64);});
    for(int n:{1,3,5}){
        selection.choose(spec,"cast",(1<<n)-1);
        const auto active=selection.instantiate(spec,true);
        require(active.actors.size()==std::size_t(n+3) && selection.quote(spec)==n*(n+1)/2,"selection or charge");
        require(active.actors[3].path[0][1]==-15*(n-1),"centred cast");
    }
    require(spec.actors.size()==9 && spec.actors[3].path[0][1]==0,"template mutated");
    auto bad=doc;
    bad["interaction"]["prop"]="first";
    rejects([&]{SceneCatalog{}.add("scene/v","demo.stage",bad.dump());});
    bad=doc;bad["audio"]="../escape";
    rejects([&]{SceneCatalog{}.add("scene/v","demo.stage",bad.dump());});
    venue::Wallet wallet;
    int balance=20;
    wallet.charge=[&](const auto&,const auto&,int n,bool commit){
        if(n>balance)return false;
        if(commit)balance-=n;
        return true;
    };
    require(wallet.reserve("id","r",15) && wallet.reserve("id","r",15),"repeat reserve");
    require(!wallet.reserve("other","r",15) && balance==20,"cross owner");
    wallet.release();
    require(!wallet.confirm() && balance==20,"rollback");
    require(wallet.reserve("id","r",15) && wallet.confirm() && !wallet.confirm() && balance==5,"one debit");
    require(!wallet.reserve("id","tip",10),"insufficient funds");
}

void mount() {
    auto doc=Json::parse(source);
    doc.erase("controls");
    Package pkg;
    pkg.files.emplace("content/scene.json",doc.dump());
    pkg.verified_signer="test-signer";
    pkg.manifest=Json::parse(R"({"id":"demo.stage","version":"1.0.0","digest":"abc","resources":{"scene/demo":"content/scene.json"}})");
    Library lib{{"demo.stage",pkg}};
    auto lock=Json::parse(R"({"resources":{"scene/demo":"demo.stage"},"packages":{"demo.stage":{"version":"1.0.0","digest":"abc"}},"providers":{}})");
    ValidateScenes(lock,lib);
    lib.at("demo.stage").verified_signer.clear();
    rejects([&]{ValidateScenes(lock,lib);});
    lib.at("demo.stage")=pkg;
    lock["packages"]["demo.stage"]["digest"]="changed";
    rejects([&]{ValidateScenes(lock,lib);});
    lock["packages"]["demo.stage"]["digest"]="abc";
    lib.at("demo.stage").files.at("content/scene.json")=source;
    rejects([&]{ValidateScenes(lock,lib);});
    lock["providers"]["ui.actions"]=Json::array({"demo.stage"});
    lib.at("demo.stage").manifest["entry"]="src/main.ts";
    lib.at("demo.stage").manifest["provides"]["ui.actions"]=Json::parse(
        R"({"version":"1.0.0","methods":["show","freeze","slide","go","halt"]})");
    ValidateScenes(lock,lib);
}
}
int main() try {
    springs();
    playback(); rejection(); scoped_assets(); venue_interactions(); repertoire(); directors(); mount();
    std::cout<<"scene timeline contracts passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
