#include "core/characters/monster_collision_callbacks.h"
#include "core/session/monster_scene_owner.h"
#include "core/characters/monster_scene_collision.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_scene_lifecycle.h"
#include "core/characters/monster_scene_gameplay.h"
#include "core/resources/dff_collision.h"
#include "core/characters/original_player_data.h"
#include "core/resources/package.h"
#include <algorithm>
#include <filesystem>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4;
using namespace pal4::portable;
namespace {
void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
class SceneServices final:public IMonsterPursuitSceneServices {
public:
    MonsterProximityActor ControlledActor() override{return {};}
    MonsterPursuitTarget Target(std::uint32_t) override{return {};}
    bool PlayerControlBusy() override{return false;}
    bool ProcessObjectInteraction(MonsterBehaviorManagerState&,std::uint32_t,std::uint32_t,float) override{return false;}
    void DispatchCombatPositions(std::uint32_t,float) override{}
    void InitializeCombat(std::uint32_t,std::int32_t) override{}
    void ClearHistoryRecord(std::uint32_t,std::uint32_t) override{}
    void ProcessActionWithScript(std::uint32_t,float) override{}
    void VisitArenaObjects(std::uint32_t) override{}
};
class Scripts final:public IMonsterInteractionRuntime {
public:
    unsigned initialized{},cleaned{},released{},pushed{},missing{},reactivated{},restored{};
    bool PlayerControlBusy() override{return false;}
    MonsterInteractionTarget Target(std::uint32_t) override{return {};}
    double PlanarDistance(float,float) override{return 0;}
    float PlayerDistanceBase() override{return 0;}
    std::array<float,3> TargetForward(std::uint32_t) override{return {};}
    std::array<float,3> ManagerForward(std::uint32_t) override{return {};}
    void NormalizeDirection(std::array<float,3>&) override{}
    double AngleForForwardDot(float) override{return 0;}
    std::string ReadScriptName(std::uint32_t,const std::array<std::uint32_t,4>&,const char*) override{return {};}
    void InitializeScripts() override{++initialized;}
    std::string ArenaScriptPath() override{return "M01.csb";}
    bool ScriptCached(const std::string&) override{return false;}
    std::uint32_t CreateInterpreter(const std::string&,const std::string&,const std::string&) override{return 1;}
    bool ExecuteInterpreter(std::uint32_t) override{return true;}
    void HandleInterpreterError(std::uint32_t) override{++pushed;}
    void ReleaseInterpreter(std::uint32_t) override{++released;}
    void ShowMissingScriptError() override{++missing;}
    void CleanupScripts() override{++cleaned;}
    std::int32_t PendingStateCount(std::uint32_t) override{return 0;}
    void ReactivateManager(std::uint32_t,std::uint32_t) override{++reactivated;}
    void RestoreRenderCallback(std::uint32_t) override{++restored;}
};
class Scratch final:public IMonsterCombatHandoffServices {
public:
    std::optional<std::int32_t> state{1};unsigned created{},destroyed{},world{};bool open{};std::uint32_t mode{};
    std::optional<std::int32_t> CurrentStateId() override{return state;}
    void CreateDocument(std::string_view root) override{Check(root=="CombatParam" && !open,"scratch create");open=true;++created;}
    std::string ResolveArenaPath(std::string_view) override{return "M01";}
    void ClearStateNames() override{}
    void AddStateName(std::string_view) override{}
    std::size_t StateNameCount() override{return 0;}
    void SetCombatWorld(std::string_view,std::string_view,std::uint32_t m,std::int32_t) override{Check(open,"scratch world");mode=m;++world;}
    void SetCombatMonster(std::uint32_t,std::uint32_t,std::uint32_t) override{}
    void EnterState(std::uint32_t) override{}
    std::int32_t DestroyDocument() noexcept override{open=false;++destroyed;return 0;}
};
std::string Member(ArenaSource& s,const char* name){auto bytes=s.ReadSceneMember(name);Check(bytes.has_value(),"missing scene member");return {bytes->begin(),bytes->end()};}
void Run(const std::filesystem::path& data,bool scripted){
    auto source=std::make_shared<ArenaSource>(data);auto mesh=source->ReadOriginalCollision("M01","1");
    const auto world=source->ReadOriginalWorld("M01","1");
    std::istringstream mi(Member(*source,"M01\\1\\mstInfo.mst")),pi(Member(*source,"M01\\1\\pathway.pwy"));
    auto monsters=ReadSceneMonsters(mi);auto paths=ReadScenePaths(pi);
    if(scripted){
        for(auto& item:monsters){
            auto root=item.cache.Root();
            bool found=false;
            for(auto& attribute:root.attributes)if(attribute.name=="AAB_MST_ESSBEH_script_func"){
                attribute.type=3;attribute.value=std::string("ControlledCollisionScript");found=true;
            }
            if(!found)root.attributes.push_back({"AAB_MST_ESSBEH_script_func",3,std::string("ControlledCollisionScript")});
            const auto bytes=BinaryXmlConfig::Serialize(root);Check(bytes.has_value() && item.cache.Parse(*bytes),"controlled script source");
        }
    }
    std::ifstream stream(data/"palactor.cpk",std::ios::binary);PackageReader package(stream);SceneServices scene_services;
    MonsterSceneRuntime scene(71,source,monsters,paths,[]{return 16384u;});ChapterGridIdentifiers identifiers;
    ChapterMonsterIdentities identities(scene.Monsters());
    ChapterMonsterSceneBindings bindings{package,mesh,scene_services,
        {},identifiers,world,&identities};
    bindings.scene_generation=2;
    ChapterMonsterSceneOwner owner(scene,bindings);
    for(std::size_t i=0;i<scene.ActorCount();++i){
        auto key=scene.Actor(i).Handle();
        Check(scene.ActorForHandle(key)==&scene.Actor(i),"instance to traversal mapping");
        ++key.generation;
        Check(!scene.ActorForHandle(key),"stale generation reused a traversal slot");
        Check(!scene.ActorForHandle({key.generation-1,0xffffffffu}),"invalid instance index");
        const auto& state=scene.Actor(i).State();constexpr auto member=0x564/4;
        Check(state.words[0x18/4]==1 && state.words[member+24]==0x444320 &&
            state.words[member+25]==0x444330 && state.words[member+26]==0x7e1840 &&
            state.words[member+27]==0x444390,"formal mode1 monster scene missed original property callbacks");
    }
    PlayerRoster players;ActorController controller;const auto records=ReadOriginalPlayerData(ReadOriginalDatabasePackage(data));
    players.Prepare(records.roles,records.upgrades,[&](std::string_view model){return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(model)+"\\",model,{},true);});
    players.EnterScene("M01","1");controller.Initialize(1280,720,[&]{return source->ReadOriginalActorResource("gamedata\\PALObject\\JDumy\\","JDumy");});controller.SelectActor(0,1);
    MonsterPlayerView view(players,controller);Scripts scripts;Scratch scratch;unsigned prepare=0,stop=0,clear=0,collect=0,combat=0,fallback=0;
    const auto manager=scene.Actor(0).ManagerToken();
    MonsterCollisionServices services{scene,view,controller,scripts,scratch,
        [&](auto m){return m==manager;},[&]{++prepare;},[&]{++stop;},[&]{++clear;},[]{return "M01";},
        [&](auto m,float){Check(m==manager && scratch.open,"collection owner");++collect;},
        [&](auto m,std::int32_t){Check(m==manager && scratch.open,"combat owner");++combat;},
        [&](auto,bool,auto){++fallback;},[]{return true;}};
    MonsterCollisionCallbacks callbacks(std::move(services));
    callbacks.Event(42,true,0);callbacks.Event(42,false,0);Check(fallback==2,"EVF fallback");
    callbacks.Event(manager+0x6d4,false,0);Check(prepare==0,"monster leave dispatch");
    callbacks.Event(manager+0x6d4,true,1);Check(prepare==1 && scratch.created==0,"previous contact gate");
    scratch.state=2;callbacks.Event(manager+0x6d4,true,0);Check(scratch.created==0,"game state gate");
    scratch.state=1;callbacks.Event(manager+0x6d4,true,0);
    Check(stop==1 && clear==1 && scratch.created==1 && scratch.world==1 && scratch.destroyed==1 && !scratch.open,"scratch lifecycle");
    Check(collect==combat && collect<=1,"combat dispatch pairing");
    Check(scripts.initialized==scripts.cleaned && scripts.pushed==scripts.released,"script lifecycle");
    if(scripted)Check(scripts.initialized==1 && scripts.pushed==1 && combat==1,"controlled script combat branch");
    std::cout<<"controlled M01 contact: world_mode="<<scratch.mode<<" combat="<<combat
             <<" script_initializations="<<scripts.initialized<<'\n';
    if(!scripted){
        ArenaSkillState skills;Scratch handoff;
        {
            auto ids=view.RegisteredIdentities();
            unsigned reads{};
            MonsterPlayerView live(players,controller,[&](std::uint32_t i){++reads;return ids.at(i);});
            MonsterSceneGameplay checked(scene,live,mesh,scripts,skills,handoff,[]{return "M01";});
            checked.Bind();
            reads=0;
            (void)checked.PlayerControlBusy();
            Check(reads==4,"bound gameplay must still read every live player identity");
            ids[0]=manager;
            for(unsigned attempt=0;attempt<2;++attempt){
                bool rejected=false;
                try{(void)checked.PlayerControlBusy();}catch(const std::logic_error&){rejected=true;}
                Check(rejected,"changed player identity cannot alias a monster manager");
            }
            ids[0]=0;
            (void)checked.PlayerControlBusy();
            ids=view.RegisteredIdentities();
            (void)checked.PlayerControlBusy();
            checked.Unbind();
            bool rejected=false;
            try{(void)checked.PlayerControlBusy();}catch(const std::logic_error&){rejected=true;}
            Check(rejected,"validated identities cannot outlive the gameplay binding");
        }
        MonsterSceneGameplay gameplay(scene,view,mesh,scripts,skills,handoff,[]{return "M01";});
        gameplay.Bind();auto& first=scene.Actor(0);
        first.State().words[0x6e4/4]=MonsterPlayerView::Token(0);
        for(std::size_t i=1;i<scene.ActorCount();++i)scene.Actor(i).State().words[0x1f0/4]=0;
        DistanceOptimization distance;MonsterSceneGraphics graphics(scene.Monsters(),distance);
        unsigned enters=0,leaves=0,actual_collect=0,actual_combat=0,cleared=0;
        std::unique_ptr<MonsterCollisionCallbacks> route;
        SceneCollision collision([&](auto cb,bool entering,auto previous){
            if(entering)++enters;else ++leaves;route->Event(cb,entering,previous);
        });
        std::vector<std::unique_ptr<MonsterSceneCollision>> registrations;
        for(std::size_t i=0;i<scene.ActorCount();++i){auto& a=scene.Actor(i);
            registrations.push_back(std::make_unique<MonsterSceneCollision>(*source,scene.Monsters(),a.Handle(),collision,graphics.Distance(a.Handle()),a.ManagerToken()));
            registrations.back()->Register();
        }
        Scratch physical_scratch;
        MonsterCollisionServices physical{scene,view,controller,scripts,physical_scratch,
            [&](auto id){for(std::size_t i=0;i<scene.ActorCount();++i)if(scene.Actor(i).ManagerToken()==id)return registrations[i]->Registered();return false;},
            []{},[&]{collision.InterruptEventTraversal();},[&]{++cleared;},[]{return "M01";},
            [&](auto id,float elapsed){gameplay.DispatchCombatPositions(id,elapsed);++actual_collect;},
            [&](auto,std::int32_t){++actual_combat;},
            [&](auto,bool,auto){throw std::logic_error("unexpected EVF collision");},[]{return true;}};
        route=std::make_unique<MonsterCollisionCallbacks>(std::move(physical));
        const auto handle=first.Handle();const auto& resource=scene.Monsters().Source(handle).resource;
        const auto bytes=source->ReadObjectMember("gamedata\\PALActor\\"+resource+"\\",resource+".dff");
        Check(bytes.has_value(),"missing M01 collision geometry");const auto geometry=ReadDffObjectCollision(*bytes);
        std::vector<Matrix> frames;scene.Monsters().Playback(handle).SampleFrames(frames);
        std::array<float,4> contact_upper{},contact_lower{};Point3 contact_delta{};
        for(std::size_t i=0;i<geometry.atomics.size() && !enters;++i){
            if(!graphics.Distance(handle).CollisionAllowed(i))continue;
            const auto triangles=TransformObjectCollision(geometry.atomics[i],frames,scene.Monsters().InstanceTransform(handle));
            for(const auto& triangle:triangles){
                const auto& a=triangle.points[0];const auto& b=triangle.points[1];const auto& c=triangle.points[2];
                const Point3 u{b[0]-a[0],b[1]-a[1],b[2]-a[2]},v{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
                Point3 n{u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
                const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(length<0.001f)continue;
                for(auto& x:n)x/=length;
                std::array<float,4> upper{},lower{};Point3 delta{};
                for(unsigned axis=0;axis<3;++axis){upper[axis]=(a[axis]+b[axis]+c[axis])/3+n[axis]*0.2f;lower[axis]=upper[axis];delta[axis]=-n[axis]*0.3f;}
                upper[3]=lower[3]=1.f;const auto query_upper=upper,query_lower=lower;const auto query_delta=delta;
                collision.Resolve(upper,lower,delta);
                if(enters){contact_upper=query_upper;contact_lower=query_lower;contact_delta=query_delta;break;}
            }
        }
        std::cout<<"geometry probe: enters="<<enters<<" collections="<<actual_collect<<" combat="<<actual_combat<<'\n';
        Check(enters==1 && cleared==1 && actual_collect==1 && actual_combat==1,"M01 real geometry did not dispatch gameplay collector");
        Check(first.Encounter().Records().size()==actual_collect*scene.Monsters().Source(handle).values.size(),"physical contact did not collect M01 positions");
        std::array<float,4> far{100000,100000,100000,1},far2=far;Point3 still{};collision.Resolve(far,far2,still);
        Check(leaves>0,"M01 collision leave missing");
        for(auto& registration:registrations)registration->Unregister();
        std::ostringstream report;collision.WriteReport(report);Check(report.str().find("\"shapes\":0")!=std::string::npos,"collision registration leaked");
        unsigned moved_contacts=0;
        SceneCollision moving_collision([&](auto cb,bool entering,auto){if(entering && cb==manager+0x6d4)++moved_contacts;});
        {
            MonsterSceneLifecycle lifecycle(scene,graphics,moving_collision);
            first.State().words[0x1f0/4]=1;
            for(std::size_t i=0;i<geometry.atomics.size() && !moved_contacts;++i){
                if(!graphics.Distance(handle).CollisionAllowed(i))continue;
                for(const auto& triangle:TransformObjectCollision(geometry.atomics[i],frames,scene.Monsters().InstanceTransform(handle))){
                    const auto& a=triangle.points[0];const auto& b=triangle.points[1];const auto& c=triangle.points[2];
                    const Point3 u{b[0]-a[0],b[1]-a[1],b[2]-a[2]},v{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
                    Point3 n{u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
                    const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(length<.001f)continue;
                    for(auto& x:n)x/=length;
                    std::array<float,4> upper{},lower{};Point3 delta{};
                    for(unsigned axis=0;axis<3;++axis){upper[axis]=(a[axis]+b[axis]+c[axis])/3+n[axis]*.2f;lower[axis]=upper[axis];delta[axis]=-n[axis]*.3f;}
                    upper[3]=lower[3]=1.f;const auto query_upper=upper,query_lower=lower;const auto query_delta=delta;
                    moving_collision.Resolve(upper,lower,delta);
                    if(moved_contacts){contact_upper=query_upper;contact_lower=query_lower;contact_delta=query_delta;break;}
                }
            }
            Check(moved_contacts>0,"original M01 lifecycle contact missing");const auto initial_contacts=moved_contacts;
            const auto position=scene.Monsters().MotionTransform(handle).position;
            auto moved=position;moved[0]+=10000.f;scene.Monsters().SetMotionPosition(handle,moved);
            scene.Advance(0.f,owner.WorldToken());
            moving_collision.Resolve(far,far2,still);
            auto query_upper=contact_upper,query_lower=contact_lower;auto query_delta=contact_delta;
            moving_collision.Resolve(query_upper,query_lower,query_delta);
            Check(moved_contacts==initial_contacts,"stale M01 collision remained at original position");
            auto moved_upper=contact_upper,moved_lower=contact_lower;moved_upper[0]+=10000.f;moved_lower[0]+=10000.f;
            query_delta=contact_delta;moving_collision.Resolve(moved_upper,moved_lower,query_delta);
            Check(moved_contacts>initial_contacts,"moved M01 collision missing at new position");
            auto& state=first.State();const auto character=0x564u/4;
            CollisionActorState before_leave;
            std::copy_n(state.words.begin()+character,before_leave.words.size(),before_leave.words.begin());
            auto expected_leave=before_leave;(void)CollisionActor::ClearBinding(expected_leave);
            constexpr auto camera=0x38u/4;
            for(auto field:{6u,7u,8u,9u,10u,12u,13u,14u}){
                state.words[camera+field]=0x100;
                bool blocked=false;try{(void)lifecycle.Enqueue(handle);}catch(const std::logic_error&){blocked=true;}
                Check(blocked && lifecycle.Pending()==0 && state.words[0x1f0/4]==1 && lifecycle.Registered(handle),"owned camera accepted without cleanup owner");
                state.words[camera+field]=0;
            }
            for(auto offset:{0x518u,0x51cu,0x22cu,0x39cu,0x4fcu,0x504u,0x50cu,0x514u,0x524u,0x52cu,0x540u}){
                const auto old=state.words[offset/4];state.words[offset/4]=0x100;
                bool blocked=false;try{(void)lifecycle.Enqueue(handle);}catch(const std::logic_error&){blocked=true;}
                Check(blocked && lifecycle.Pending()==0 && state.words[0x1f0/4]==1 && lifecycle.Registered(handle),"owned effect accepted without cleanup owner");
                state.words[offset/4]=old;
            }
            for(auto field:{0u,1u,2u,3u,4u,5u,11u})state.words[camera+field]=0x100+field;
            state.words[camera+15]=0x42c80000;
            state.words[0x520/4]=0xffffffffu;state.words[0x53c/4]=0xffffffffu;
            Check(lifecycle.Enqueue(handle) && first.State().words[0x1f0/4]==0,"fade producer did not deactivate actor");
            Check(!lifecycle.Enqueue(handle),"duplicate or inactive fade accepted");
            scene.Advance(1.f,owner.WorldToken());scene.Advance(1.f,owner.WorldToken());
            Check(lifecycle.Pending()==1 && lifecycle.Registered(handle) && graphics.Registered(handle),"fade exact boundary removed scene member");
            Check(std::equal(before_leave.words.begin(),before_leave.words.end(),state.words.begin()+character),"collision binding cleared before leave");
            Check(state.words[camera]==0x100 && state.words[camera+11]==0x10b,"camera bookkeeping cleared before leave");
            state.words[camera+14]=0x123;
            bool blocked=false;try{lifecycle.Advance(.01f);}catch(const std::logic_error&){blocked=true;}
            Check(blocked && lifecycle.Pending()==1 && lifecycle.Registered(handle) && state.words[camera]==0x100 &&
                std::equal(before_leave.words.begin(),before_leave.words.end(),state.words.begin()+character),"late owned camera was partially released");
            state.words[camera+14]=0;
            scene.Advance(.01f,owner.WorldToken());
            Check(lifecycle.Pending()==0 && !lifecycle.Registered(handle) && !graphics.Registered(handle),"fade completion did not unregister scene member");
            Check(std::equal(expected_leave.words.begin(),expected_leave.words.end(),state.words.begin()+character),"51CB70 character collision binding cleanup");
            first.Motion().Stop();
            Check(std::equal(expected_leave.words.begin(),expected_leave.words.end(),state.words.begin()+character),"motion republished stale collision binding after leave");
            for(auto field:{0u,1u,2u,3u,4u,5u,11u})Check(state.words[camera+field]==0,"camera bookkeeping retained after leave");
            Check(state.words[camera+15]==0x42c80000,"camera bounds changed during cleanup");
            bool rejected=false;try{(void)graphics.Draw(handle,Matrix{},{});}catch(const std::logic_error& e){rejected=std::string(e.what())=="monster graphics instance is not registered";}
            Check(rejected,"removed graphics draw was not rejected");
            Check(scene.Actor(0).Handle()==handle && scene.Monsters().Source(handle).resource==resource,"stable manager/source identity changed");
            const auto second=scene.Actor(1).Handle();scene.Actor(1).State().words[0x1f0/4]=1;
            Check(lifecycle.Enqueue(second),"second controlled fade not enqueued");
            lifecycle.UnregisterMovement(second);
            Check(!lifecycle.Registered(second)&&graphics.Registered(second)&&lifecycle.Pending()==1,"movement removal prematurely retired drawable fade");
            lifecycle.Advance(2.01f);
            Check(!graphics.Registered(second)&&lifecycle.Pending()==0,"early movement removal prevented fade completion");
            const auto third=scene.Actor(2).Handle();lifecycle.UnregisterMovement(third);
            Check(graphics.Registered(third),"ordinary movement removal retired graphics");
        }
        Check(!graphics.Registered(scene.Actor(2).Handle()),"lifecycle shutdown retained graphics after prior movement removal");
        std::ostringstream closed;moving_collision.WriteReport(closed);Check(closed.str().find("\"shapes\":0")!=std::string::npos,"lifecycle shutdown leaked collision shapes");
        gameplay.Unbind();skills.Close();
        std::cout<<"controlled sphere contacted original M01 geometry: enters="<<enters<<" leaves="<<leaves<<" real_collections="<<actual_collect<<'\n';
    }
    owner.Close();scene.Close();
}
}
int main(int argc,char** argv){try{if(argc!=2)throw std::invalid_argument("expected original gamedata");Run(argv[1],false);Run(argv[1],true);std::cout<<"M01 actors, controlled collision callbacks and scratch lifecycle passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
