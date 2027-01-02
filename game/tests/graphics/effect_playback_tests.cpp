#include "core/effects/effect_playback.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_rump_shadow.h"
#include "core/effects/effect_clump.h"
#include "core/characters/original_actor.h"
#include "core/characters/actor.h"
#include "core/effects/native_effect_sound.h"
#include "core/characters/controller_flash.h"
#include "core/resources/package.h"
#include <map>
#include "core/scene/gob_effect_instance.h"
#include "core/scene/scene_data.h"
#include "core/scene/scene_objects.h"
#include "core/scripting/script_stack.h"
#include "core/scene/scene_collision.h"
#include "ui/game/minimap.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <source_location>
#include <sstream>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v,std::source_location at=std::source_location::current()){if(!v)throw std::runtime_error("effect playback contract at "+std::to_string(at.line()));}
template<class F> void Reject(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected);}
struct Random final:ParticleRandom {std::mt19937 engine;unsigned Time() override{return 1234;}void Seed(unsigned n) override{engine.seed(n);}int Next15() override{return static_cast<int>(engine()&32767);}};
struct TestSound final:INativeEffectSound {
    std::uint32_t Play(std::string_view,bool,bool,const std::array<float,3>&,float,float) override{return 0;}
    bool Exists(std::uint32_t) override{return false;}
    bool Playing(std::uint32_t) override{return false;}
    bool Stop(std::uint32_t) override{return false;}
    bool SetPosition(std::uint32_t,const std::array<float,3>&) override{return false;}
};
EffectPlan Fixture(){EffectPlan plan;plan.camera_start=1;plan.object_ids={"cylinder"};BinaryXmlNode cylinder;cylinder.name="CylinderObject";cylinder.attributes={{"Attr_Class_Name",3,cylinder.name},{"Attr_Cylinder_Texture",3,std::string("test.png")},{"Attr_Cylinder_BorderNumb",1,std::int32_t(8)},{"Attr_Cylinder_Asterialize",1,std::int32_t(0)}};plan.templates.emplace("cylinder",cylinder);plan.task_ids={0,0};for(const auto* name:{"ShowobjTask","HideobjTask"}){BinaryXmlNode task;task.name=name;task.attributes={{"Attr_Class_Name",3,task.name},{"Attr_Task_Wait_Mode",1,std::int32_t(1)},{"Attr_Task_Wait_Time",2,0.f},{"Attr_Task_Expect_Time",2,.1f}};plan.task_parameters.push_back(task);}return plan;}
std::vector<std::uint8_t> Png(){const std::string hex="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";std::vector<std::uint8_t> bytes;for(std::size_t i=0;i<hex.size();i+=2)bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i,2),nullptr,16)));return bytes;}
// Model the immutable, resolved boundary of mounts.v1. Real stream descriptor,
// winner, and hash checks live in the separate streams contract.
struct FixtureMount final:ResourceMount {
    using Bytes=std::vector<std::uint8_t>;
    std::map<std::string,Bytes> members;
    bool damaged{};
    bool lookup(const char* path,std::uint64_t& n) const override {
        const auto it=members.find(path);
        if(it==members.end())return false;
        n=it->second.size();
        return true;
    }
    void read(const char* path,std::uint64_t pos,std::span<std::uint8_t> dst) const override {
        if(damaged)throw std::runtime_error("block integrity");
        const auto& data=members.at(path);
        Check(pos<=data.size() && dst.size()<=data.size()-pos);
        std::copy_n(data.data()+static_cast<std::size_t>(pos),dst.size(),dst.data());
    }
};
void CheckMountGeneration(){
    // Valid empty CPK: no physical record for any member in this test.
    std::string header(128,'\0');
    header.replace(0,4,"RST\x1a");
    std::istringstream input(header);
    PackageReader package(input);
    const auto read=[&](std::string_view member){return package.ReadIfPresent(member);};
    EffectDocuments docs(read);
    EffectTextures textures(read);
    Check(!package.Visible("script\\TEST.eft") && !read("script\\TEST.eft"));
    auto first=std::make_shared<FixtureMount>();
    BinaryXmlNode node;
    node.name="before";
    first->members["script/TEST.eft"]=BinaryXmlConfig::Serialize(node).value();
    first->members["tex/test.png"]=Png();
    first->members["legacy-bytes/7363726970742fe6b0b42e656674"]=first->members.at("script/TEST.eft");
    first->members["M01/1/path.cam"]={1,2,3};
    first->members["clump/test.hef"]={4};
    first->members["empty"]={};
    gameResources.publish(first);
    Check(!package.Find("script\\TEST.eft") && package.Visible("script\\TEST.eft"));
    Check(read("empty").has_value() && read("empty")->empty());
    Check(!read("missing"));
    Reject([&]{(void)package.ReadIfPresent("M01\\1\\path.cam",2);});
    Check(textures.ReadClumpMember("clump\\test.hef")->at(0)==4);
    Check(docs.Load("\xe6\xb0\xb4")->xml.Root().name=="before");
    Reject([&]{(void)docs.Load("../\xe6\xb0\xb4");});
    Reject([&]{(void)docs.Load("\xe6\xb0\xb5");});
    auto a=docs.Load("TEST");
    auto ta=textures.Load("gamedata/effect/tex/test.png");
    Check(a==docs.Load("TEST") && ta==textures.Load("gamedata/effect/tex/test.png"));
    Check(a->xml.Root().name=="before" && ta->image.width==1);
    auto second=std::make_shared<FixtureMount>();
    second->members=first->members;
    node.name="after";
    second->members["script/TEST.eft"]=BinaryXmlConfig::Serialize(node).value();
    second->members["M01/1/path.cam"]={5,6,7};
    PackageMemberStream stream(package,"M01\\1\\path.cam");
    {
        const ResourceRegistry::ReadScope scope(gameResources);
        gameResources.publish(second);
        Check(docs.Load("TEST")==a && read("M01\\1\\path.cam")->front()==1);
    }
    gameResources.withdraw(first.get()); // an old owner cannot unpublish its successor
    std::array<std::uint8_t,3> raw{};
    Check(stream.Read(raw)==3 && raw[0]==1);
    Check(package.ReadRaw("M01\\1\\path.cam",1,raw)==2 && raw[0]==6);
    Check(docs.Size()==0 && textures.Size()==0);
    const auto b=docs.Load("TEST");
    auto tb=textures.Load("gamedata/effect/tex/test.png");
    Check(b!=a && b->xml.Root().name=="after" && a->xml.Root().name=="before");
    Check(ta!=tb && docs.Size()==1 && textures.Size()==1);
    Random random;
    ParticleCounts particles;
    EffectObjectCounts cylinders;
    unsigned loads=0;
    EffectPlayback pool([&](std::string_view effect){
        ++loads;
        (void)docs.Load(effect);
        return Fixture();
    },textures,random,particles,cylinders);
    auto retire=[&]{
        auto h=pool.Create("TEST",0,false);
        Check(pool.BeginWaiting(h));
        pool.Advance(0);
        Check(!pool.Contains(h) && pool.CachedCount()==1);
    };
    retire();retire();Check(loads==1);
    gameResources.publish(first);
    Check(pool.CachedCount()==0);
    retire();Check(loads==2);
    auto live=pool.Create("TEST",1,false);
    gameResources.publish(second);
    auto next=pool.Create("TEST",1,false);
    Check(pool.Contains(live) && pool.Contains(next) && loads==3);
    pool.Release(live);
    pool.Release(next);
    auto broken=std::make_shared<FixtureMount>();
    broken->members=first->members;
    broken->damaged=true;
    gameResources.publish(broken);
    Reject([&]{(void)docs.Load("TEST");});
    Reject([&]{(void)textures.Load("gamedata/effect/tex/test.png");});
    Check(docs.Size()==0 && textures.Size()==0);
    gameResources.withdraw(broken.get());
    Reject([&]{(void)docs.Load("\xe6\xb0\xb4");});
    Check(!package.Visible("script\\TEST.eft") && !read("M01\\1\\path.cam"));
    Reject([&]{(void)docs.Load("TEST");});
    Reject([&]{(void)textures.Load("gamedata/effect/tex/test.png");});
}

void DrainNatural(EffectPlayback& playback,EffectPlayback::Handle h){for(unsigned i=0;i<180 && playback.Dialog(h)->HasTasks();++i)playback.Advance(1.f/60);Check(playback.Contains(h) && !playback.Dialog(h)->HasTasks());playback.Advance(0);Check(!playback.Contains(h));}
}
int main(int argc,char** argv){try{
    if(argc==4 && std::string_view(argv[1])=="--m19-aura"){
        std::ifstream scene_file(argv[2],std::ios::binary),effect_file(argv[3],std::ios::binary);
        Check(scene_file && effect_file);
        PackageReader scenes(scene_file),effects(effect_file);
        const auto bytes=scenes.Read("M19\\2\\GameObjs.gob");
        std::istringstream input(std::string(bytes.begin(),bytes.end()));
        const auto gobs=ReadSceneGobs(input);
        const EffectMemberReader read=[&](auto member){return effects.ReadIfPresent(member);};
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;TestSound sound;
        EffectPlayback playback([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc,&sound);
        playback.BindArenaMessages();
        RenderCamera camera;camera.eye={895,400,800};playback.SetSceneCamera(camera);
        for(const std::string_view name:{"Jeffect004","Jeffect005"}){
            const auto it=std::find_if(gobs.begin(),gobs.end(),[&](const auto& g){return g.name==name;});
            Check(it!=gobs.end() && it->type==8);
            const auto config=ReadGobEffectParameters(it->config);
            Check(config && config->name==(name=="Jeffect004"?"H_113":"H_131"));
            auto parent=IdentityEffectMatrix();
            std::copy(it->position.begin(),it->position.end(),parent.begin()+12);
            GobEffectInstance aura(*config,parent,playback);
            aura.SetVisible(true);
            const auto h=aura.Handle();
            const auto* dialog=playback.Dialog(h);
            Check(dialog && dialog->Waiting());
            // PlayEffectTask starts embedded Dialogs on the task clock. Compare
            // before and after each frame write, never across a simulation tick.
            std::set<std::string> nested,emitters,visuals;
            const auto snapshot=[&]{
                std::map<std::string,EffectMatrix> frames;
                const auto visit=[&](auto&& self,const EffectDialog& d,const std::string& path)->void{
                    frames.emplace(path,d.WorldTransform());
                    const auto& seq=d.Sequence();
                    for(std::size_t i=0;i<seq.ObjectCount();++i){
                        const auto key=path+"/"+std::to_string(i)+":"+std::string(seq.ObjectName(i));
                        if(const auto* n=seq.Nested(i)){
                            const auto* child=n->Child();
                            if(!child || !child->Waiting())continue;
                            nested.insert(key);
                            frames.emplace(key,n->Transform());
                            self(self,*child,key+"/dialog");
                        }else if(const auto* p=seq.Particle(i)){
                            emitters.insert(key);
                            frames.emplace(key,p->Transform());
                        }else if(const auto* b=seq.Billboard(i)){
                            visuals.insert(key);
                            frames.emplace(key,b->Transform());
                        }else if(const auto* c=seq.Cylinder(i)){
                            visuals.insert(key);
                            frames.emplace(key,c->Transform());
                        }else if(const auto* clump=seq.Clump(i)){
                            visuals.insert(key);
                            frames.emplace(key,clump->Transform());
                        }
                    }
                };
                visit(visit,*dialog,config->name);
                return frames;
            };
            const Point3 target=name=="Jeffect004"?Point3{895.151f,311.7038f,1026.6f}:Point3{872.1688f,311.7038f,1001.8964f};
            const int steps=name=="Jeffect004"?105:3;
            for(int step=1;step<=steps;++step){
                playback.Advance(1.f/30);
                Check(playback.Dialog(h)==dialog);
                const auto before=snapshot();
                const auto previous=parent;
                for(unsigned a=0;a<3;++a)
                    parent[12+a]=it->position[a]+(target[a]-it->position[a])*(float(step)/steps);
                aura.SetParentTransform(parent);
                Check(playback.Dialog(h)==dialog);
                const auto after=snapshot();
                Check(before.size()==after.size());
                for(const auto& [path,m]:before){
                    const auto& next=after.at(path);
                    for(unsigned a=0;a<3;++a){
                        const auto actual=next[12+a]-m[12+a],expected=parent[12+a]-previous[12+a];
                        if(!(std::abs(actual-expected)<.001f))
                            throw std::runtime_error(path+" step "+std::to_string(step)+" axis "+std::to_string(a)+
                                " expected "+std::to_string(expected)+" got "+std::to_string(actual));
                    }
                }
            }
            std::cout<<name<<" "<<config->name<<" steps="<<steps<<" nested="<<nested.size()
                     <<" emitters="<<emitters.size()<<" other visuals="<<visuals.size()<<'\n';
            for(const auto& path:emitters)std::cout<<"  "<<path<<'\n';
            Check(emitters.size()==(name=="Jeffect004"?6u:4u));
            Check(nested.size()==(name=="Jeffect004"?3u:0u));
            playback.Clear();
        }
        return 0;
    }
    if(argc==3 && std::string_view(argv[2])=="--h213-empty-morphs"){
        std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);
        auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
            if(!package.Find(name))return {};
            return package.Read(name);
        };
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        auto source=textures.ReadClumpMember("clump\\HY\\hudie\\hudie.dff");Check(source && source->size()>18964);
        const auto no_texture=[](std::string_view)->Texture{throw std::logic_error("expected DFF rejection before texture lookup");};
        const auto expect_nonfinite=[&](ActorDffGeometryPolicy policy){
            bool rejected=false;
            try{(void)ReadOriginalActor(*source,no_texture,{},{},false,nullptr,{},policy);}
            catch(const std::runtime_error& error){rejected=std::string_view(error.what()).find("non-finite RenderWare value at byte 18940")!=std::string_view::npos;}
            Check(rejected);
        };
        expect_nonfinite(ActorDffGeometryPolicy::strict);
        (*source)[18964]=0; // Alter just one coordinate of the otherwise empty morph.
        expect_nonfinite(ActorDffGeometryPolicy::effect_clump);

        EffectPlayback playback([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc);
        const auto handle=playback.CreateUnpausedAt("H_213",{0,0,0},1);
        Check(playback.Contains(handle) && playback.BeginWaiting(handle));
        const auto& sequence=playback.Dialog(handle)->Sequence();
        const EffectClump* clump=nullptr;
        for(std::size_t i=0;i<sequence.ObjectCount();++i)if(sequence.Clump(i))clump=sequence.Clump(i);
        Check(clump!=nullptr && clump->Duration()>0);
        const auto& model=clump->Model();
        Check(model.atomic_spheres.size()==8 && model.atomic_spheres[0].absent && model.atomic_spheres[1].absent);
        Check(ActorBindSphere(model).has_value() && ActorBindBox(model).has_value());
        std::set<unsigned> drawn;
        for(const auto& draw:model.render_bindings->draws)drawn.insert(draw.atomic);
        Check(drawn==std::set<unsigned>{2,3,4,5,6,7});
        bool animated=false;const auto bind=clump->Frames();
        for(unsigned frame=0;frame<60 && playback.Contains(handle);++frame){
            playback.Advance(1.f/60);
            if(playback.Contains(handle) && clump->Visible() && clump->Frames()!=bind)animated=true;
        }
        Check(animated);
        playback.Clear();Check(pc.instances==0 && cc.cylinders==0);
        std::cout<<"Original H_213 retains and animates six finite Atomics; two empty morphs excluded and malformed input rejected\n";
        return 0;
    }
    if(argc==3 && std::string_view(argv[2])=="--boss-clump-message"){
        std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);
        auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
            if(!package.Find(name))return {};
            return package.Read(name);
        };
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        const auto original=ReadEffectPlan(*documents.Load("H_B09_X02.2"));
        EffectPlan plan;
        plan.camera_start=1.f;
        plan.object_ids={"mx2"};
        plan.templates.emplace("mx2",original.templates.at("mx2"));
        for(std::size_t i=0;i<original.task_ids.size();++i){
            const auto& task=original.task_parameters[i];
            if(original.object_ids.at(original.task_ids[i])!="mx2" || task.name!="MessageTask")continue;
            plan.task_ids.push_back(0);
            plan.task_parameters.push_back(task);
        }
        const std::array expected_times{2.3f,2.5f,2.9f};
        Check(plan.task_ids.size()==expected_times.size());
        for(std::size_t i=0;i<expected_times.size();++i){
            const auto& task=plan.task_parameters[i];
            const auto* time=task.FindAttribute("Attr_Task_Wait_Time");
            const auto* mode=task.FindAttribute("Attr_Task_Wait_Mode");
            Check(time && time->ToFloat(0.f)==expected_times[i] && mode && mode->ToInt(0)==2u);
        }
        EffectPlayback playback([&](std::string_view){return plan;},textures,random,pc,cc);
        EffectPlayback::Handle handle{};std::vector<std::string> delivered;
        std::vector<unsigned> delivered_frames;
        unsigned frame=0;
        playback.BindMessageListener(&playback,[&](auto actual,std::string_view text){
            Check(actual.id==handle.id && actual.system==handle.system);
            delivered.emplace_back(text);
            delivered_frames.push_back(frame);
        });
        Check(playback.SupportIssue("H_B09_X02.2").empty());
        handle=playback.CreateUnpausedAt("H_B09_X02.2",{0,0,0},1);
        Check(playback.Contains(handle) && playback.BeginWaiting(handle));
        for(frame=1;frame<=600 && playback.Contains(handle);++frame)playback.Advance(1.f/60);
        Check(delivered==std::vector<std::string>{"ATK","ATK","ATK"} && !playback.Contains(handle));
        for(std::size_t i=0;i<expected_times.size();++i){
            const auto expected_frame=static_cast<unsigned>(expected_times[i]*60.f+.5f);
            Check(delivered_frames[i]+1>=expected_frame && delivered_frames[i]<=expected_frame+2);
        }
        playback.Clear();playback.UnbindMessageListener(&playback);Check(pc.instances==0 && cc.cylinders==0);
        std::cout<<"H_B09_X02.2 original mx2 ClumpObject delivered ATK via Dialog and retired\n";return 0;
    }
    if(argc==3 && std::string_view(argv[2])=="--rump-shadow"){
        std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);
        auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
            if(!package.Find(name))return {};
            return package.Read(name);
        };
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;TestSound sound;
        EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc,&sound);
        playback.BindArenaMessages();
        RenderCamera camera;camera.eye={0,20,-200};playback.SetSceneCamera(camera);
        const auto h=playback.CreateUnpausedAt("H_XS009",{0,0,0},1);Check(playback.Contains(h));
        // Match CombatActorEffectOwner: create, configure placement, enable tasks.
        Check(playback.BeginWaiting(h));
        bool billboard_drawable=false;std::set<std::size_t> strip_pools;
        for(unsigned frame=0;frame<1200 && playback.Contains(h);++frame){
            playback.Advance(1.f/60);
            if(!playback.Contains(h))break;
            const auto& outer=playback.Dialog(h)->Sequence();
            for(std::size_t i=0;i<outer.ObjectCount();++i){
                const auto* nested=outer.Nested(i);
                if(!nested || !nested->Child())continue;
                const auto& dialog=*nested->Child();const auto& sequence=dialog.Sequence();
                for(std::size_t j=0;j<sequence.ObjectCount();++j){
                    const auto* shadow=sequence.Shadow(j);
                    if(!shadow || !shadow->ChildCount())continue;
                    const bool billboard=sequence.Billboard(j)!=nullptr;
                    Check(shadow->ChildCount()==(billboard?5u:8u));
                    bool queued=false;
                    for(std::size_t child=0;child<shadow->ChildCount();++child){
                        if(!dialog.ShadowQueued(j,child))continue;
                        queued=true;
                        const auto visual=shadow->Child(child);
                        if(billboard && visual.visible && !visual.mesh.draws.empty() && !visual.appearance.empty())
                            billboard_drawable=true;
                    }
                    if(!billboard && queued)strip_pools.insert(j);
                }
            }
        }
        if(!billboard_drawable || strip_pools.size()!=2 || playback.Contains(h)){
            std::cerr<<"H_XS009: drawable billboard="<<billboard_drawable
                     <<", queued strip pools="<<strip_pools.size()
                     <<", still active="<<playback.Contains(h)<<'\n';
            Check(false);
        }
        playback.Clear();Check(pc.instances==0 && cc.cylinders==0);
        std::cout<<"H_XS009 original nested billboard and both strip shadow pools played and retired\n";return 0;
    }
    if(argc==2){
        std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);
        auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc);
        // This retail package has INVINCIBLE but no FLASH. The original file
        // loader returns null and the creator returns an invalid handle.
        Check(!package.Find("script\\FLASH.eft") && package.Find("script\\INVINCIBLE.eft").has_value());
        {ControllerFlash flash(playback);flash.Update(0,2,IdentityEffectMatrix());Check(!flash.Active() && flash.Handle().id==0xffffffffu && flash.Handle().system==0);}
        auto valid=playback.Create("H_077",1,false);Check(playback.Contains(valid));playback.Clear();
        std::cout<<"retail missing FLASH returns invalid handle; existing H_077 still creates successfully\n";return 0;
    }
    {
        EffectTextures textures([](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(name.ends_with(".dds"))return {};return Png();});
        Random random;ParticleCounts pc;EffectObjectCounts cc;
        EffectPlayback playback([](std::string_view name){Check(name=="FLASH");return Fixture();},textures,random,pc,cc);
        {
            ControllerFlash flash(playback);auto parent=IdentityEffectMatrix();parent[12]=10;parent[13]=20;
            flash.Update(0,2,parent);const auto first=flash.Handle();Check(flash.Active() && playback.ActiveCount()==1);
            flash.Update(0,2,parent);Check(flash.Active() && !playback.Contains(first) && playback.ActiveCount()==1);
            parent[12]=40;flash.RefreshParent([&](unsigned player){Check(player==0);return parent;});
            const auto* dialog=playback.Dialog(flash.Handle());Check(dialog && dialog->WorldTransform()[12]==40 && dialog->WorldTransform()[13]==21 && dialog->WorldTransform()[14]==1);
            for(unsigned i=0;i<120;++i)playback.Advance(1.f/60);
            flash.Stop();Check(!flash.Active());flash.Update(0,2,parent);Check(flash.Active());
            flash.Update(0,1,parent);Check(!flash.Active());flash.Update(1,2,parent);Check(flash.Active());
        }
        Check(playback.ActiveCount()==0);playback.Clear();Check(pc.instances==0 && cc.cylinders==0);
        std::cout<<"FLASH fixture reset/recreate, parent following, stop, mode change and scene cleanup passed\n";
    }
    if(argc==4){std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc);auto parent=IdentityEffectMatrix();parent[12]=20;parent[13]=10;GobEffectInstance gob({"H_077",1,0,0},parent,playback);
        std::ifstream steps(argv[3]);std::ofstream out(argv[2]);out<<"{\"frames\":[";std::string action;float dt{};unsigned frames=0;
        while(steps>>action>>dt){Check(frames<4096 && std::isfinite(dt) && dt>=0);if(action=="show")gob.SetVisible(true);else if(action=="hide")gob.SetVisible(false);else Check(action=="none");playback.Advance(dt);if(frames++)out<<',';playback.WriteReport(out);}
        Check(frames>0 && steps.eof());out<<"]}";Check(bool(out));std::cout<<"original H_077 actual-delta and GOB-command replay passed\n";return 0;
    }
    if(argc==3){std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;std::ofstream out(argv[2]);
        {EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,pc,cc);
            auto h=playback.Create("H_077",1,false);Check(playback.Contains(h) && playback.Dialog(h)->Prepared());auto parent=IdentityEffectMatrix();parent[12]=100;parent[13]=10;playback.Attach(h,parent);Check(playback.BeginWaiting(h));
            out<<"{\"natural_frames\":[";for(unsigned i=0;i<180;++i){playback.Advance(1.f/60);if(i)out<<',';playback.WriteReport(out);}Check(playback.ActiveCount()==0 && playback.CachedCount()==1 && playback.PendingCount()==0);
            Check(pc.created==2 && cc.created==1);out<<"],\"natural\":";playback.WriteReport(out);
            h=playback.Create("H_077",1,false);playback.Attach(h,parent);Check(playback.BeginWaiting(h));playback.Advance(.2f);const auto old=h;const auto matrix=playback.Dialog(h)->WorldTransform();playback.Stop(h);
            Check(h.system==0 && h.id==0xffffffffu && !playback.Contains(old) && playback.PendingCount()==1);playback.Visit([&](unsigned,const EffectDialog& d){Check(d.WorldTransform()==matrix);});
            out<<",\"stopped\":";playback.WriteReport(out);out<<",\"pending_frames\":[";
            for(unsigned i=0;i<150;++i){playback.Advance(1.f/60);if(i)out<<',';playback.WriteReport(out);}Check(playback.PendingCount()==0 && playback.CachedCount()==1 && pc.created==2 && cc.created==1);
            out<<"],\"drained\":";playback.WriteReport(out);
            h=playback.Create("H_077",2,false);Check(playback.BeginWaiting(h));for(unsigned i=0;i<360 && playback.Contains(h);++i)playback.Advance(1.f/60);Check(!playback.Contains(h) && playback.CachedCount()==1);
            out<<",\"two_repeats\":";playback.WriteReport(out);playback.Clear();Check(pc.instances==0 && cc.cylinders==0);out<<",\"released_all\":true,\"original_sdk_equivalence\":false}";
        }
        Check(bool(out) && pc.instances==0 && cc.cylinders==0);std::cout<<"original H_077 handle creation/natural retirement/world-preserving stop/pending drain/cache/repeats/release passed\n";return 0;
    }
    EffectTextures textures([](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(name.ends_with(".dds"))return {};return Png();});Random random;ParticleCounts pc;EffectObjectCounts cc;
    CheckMountGeneration();
    {EffectPlayback playback([](std::string_view name){Check(name=="TEST");return Fixture();},textures,random,pc,cc);
        {
            auto actor=std::make_shared<Point3>(Point3{1,2,3});std::weak_ptr<Point3> lease=actor;
            auto effect=playback.Create("test",1,false);
            playback.SetLiveTarget(effect,"T1",[actor]{return *actor;});
            Check(playback.Dialog(effect)->ReadLiveTarget("T1")==Point3({1,2,3}));
            *actor={4,5,6};Check(playback.Dialog(effect)->ReadLiveTarget("T1")==Point3({4,5,6}));
            Check(!playback.Dialog(effect)->ReadLiveTarget("t1"));actor.reset();Check(!lease.expired());
            playback.Release(effect);Check(lease.expired());
            effect=playback.Create("test",1,false);Check(!playback.Dialog(effect)->ReadLiveTarget("T1"));
            playback.Release(effect);Reject([&]{playback.SetLiveTarget(effect,"T1",[]{return Point3{};});});
        }
        {
            auto actor=std::make_shared<Point3>(Point3{3,4,5});std::weak_ptr<Point3> lease=actor;
            auto effect=playback.Create("test",1,false);
            int reads=0;
            playback.SetPositionFollower(effect,[actor,&reads]{++reads;return *actor;});
            // Create only prepares the dialog. Followers run when the task clock starts.
            playback.Advance(.01f);Check(playback.Dialog(effect)->Prepared() && reads==0);
            Check(playback.BeginWaiting(effect));
            playback.Advance(.01f);auto m=playback.Dialog(effect)->WorldTransform();Check(m[12]==3 && m[13]==4 && m[14]==5);
            *actor={7,8,9};playback.Advance(.01f);m=playback.Dialog(effect)->WorldTransform();Check(m[12]==7 && m[13]==8 && m[14]==9);
            actor.reset();Check(!lease.expired());playback.Stop(effect);Check(lease.expired());
            playback.Advance(1.f);playback.Advance(0);
            Check(playback.PendingCount()==0 && playback.CachedCount()==1 && reads==2);
            auto reused=playback.Create("test",1,false);Check(playback.Contains(reused));playback.Release(reused);
        }
        {
            int a{},b{},c{};std::vector<int> calls;
            auto finish=[&]{auto effect=playback.Create("test",0,false);Check(playback.BeginWaiting(effect));playback.Advance(0);Check(!playback.Contains(effect));};
            playback.BindFinishListener(&a,[&](auto effect,auto){Check(playback.Contains(effect));calls.push_back(1);});
            playback.BindFinishListener(&b,[&](auto effect,auto){Check(playback.Contains(effect));calls.push_back(2);});
            Reject([&]{playback.BindFinishListener(&a,[](auto,auto){});});
            finish();Check((calls==std::vector<int>{1,2}));calls.clear();
            playback.UnbindFinishListener(&a);playback.UnbindFinishListener(&b);
            playback.BindFinishListener(&a,[&](auto,auto){calls.push_back(1);playback.UnbindFinishListener(&a);playback.UnbindFinishListener(&b);playback.BindFinishListener(&b,[&](auto,auto){calls.push_back(3);});playback.BindFinishListener(&c,[&](auto,auto){calls.push_back(4);});});
            playback.BindFinishListener(&b,[&](auto,auto){calls.push_back(2);});
            finish();Check((calls==std::vector<int>{1}));calls.clear();
            finish();Check((calls==std::vector<int>{3,4}));
            playback.UnbindFinishListener(&b);playback.UnbindFinishListener(&c);
        }
        auto h=playback.Create("test",1,false);const auto stale=h;Check(playback.Contains(h) && playback.Dialog(h)->Prepared() && cc.created==1);playback.Advance(2);Check(playback.Dialog(h)->Prepared() && !playback.Dialog(h)->Sequence().Cylinder(0)->Visible());
        // AMF hook effects start offscreen at FLT_MAX. Clearing only that
        // local translation before reparenting must keep rotation and scale.
        const auto sentinel=std::numeric_limits<float>::max();
        playback.SetTransform(h,{sentinel,sentinel,sentinel},{90,0,0},{1.2f,.8f,2.f});
        const auto before_hook=playback.Dialog(h)->WorldTransform();
        playback.SetPosition(h,{0,0,0});
        auto hook_parent=IdentityEffectMatrix();hook_parent[12]=100;hook_parent[13]=20;hook_parent[14]=-30;
        playback.Attach(h,hook_parent);
        const auto after_hook=playback.Dialog(h)->WorldTransform();
        for(unsigned i=0;i<12;++i)Check(after_hook[i]==before_hook[i]);
        Check(after_hook[12]==100 && after_hook[13]==20 && after_hook[14]==-30);
        // Restore an identity parent for the following transform checks.
        playback.Attach(h,IdentityEffectMatrix());
        playback.SetTransform(h,{16,209,-70},{0,0,0},{1.2f,1.2f,1.2f});
        const auto menu_transform=playback.Dialog(h)->WorldTransform();Check(menu_transform[12]==16 && menu_transform[13]==209 && menu_transform[14]==-70 && menu_transform[0]==1.2f);
        playback.SetTransform(h,{16,209,-70},{13,37,-9},{1.2f,.8f,2.f});
        auto translated_parent=IdentityEffectMatrix();translated_parent[12]=100;translated_parent[13]=20;
        playback.Attach(h,translated_parent);
        const auto oriented=playback.Dialog(h)->WorldTransform();
        playback.SetPosition(h,{-30,42,11});
        const auto moved=playback.Dialog(h)->WorldTransform();
        for(unsigned i=0;i<12;++i)Check(moved[i]==oriented[i]);
        Check(moved[12]==70 && moved[13]==62 && moved[14]==11);
        auto invalid_position=Point3{0,0,std::numeric_limits<float>::infinity()};
        Reject([&]{playback.SetPosition(h,invalid_position);});
        Check(playback.Dialog(h)->WorldTransform()==moved);
        playback.Attach(h,IdentityEffectMatrix());
        playback.SetTransform(h,{0,1,1},{0,0,0},{1,1,1});
        auto parent=IdentityEffectMatrix();parent[12]=10;parent[13]=20;playback.Attach(h,parent);Check(playback.BeginWaiting(h));playback.Advance(.05f);Check(playback.Dialog(h)->Sequence().Cylinder(0)->Visible());const auto matrix=playback.Dialog(h)->WorldTransform();playback.Stop(h);
        Check(h.system==0 && h.id==0xffffffffu && playback.PendingCount()==1 && playback.ActiveCount()==0);playback.Visit([&](unsigned,const EffectDialog& d){Check(d.WorldTransform()==matrix && d.Sequence().Cylinder(0)->Visible());});
        playback.Advance(.8f);Check(playback.PendingCount()==1 && playback.CachedCount()==0);playback.Advance(0);Check(playback.PendingCount()==0 && playback.CachedCount()==1);
        h=playback.Create("test",1,false);Check(h.id!=stale.id && !playback.Contains(stale) && cc.created==1);Reject([&]{playback.Attach(stale,parent);});Reject([&]{playback.SetTransform(stale,{0,0,0},{0,0,0},{1,1,1});});Check(playback.BeginWaiting(h));DrainNatural(playback,h);Check(playback.CachedCount()==1);
        h=playback.Create("test",2,false);Check(playback.BeginWaiting(h));for(unsigned i=0;i<180 && playback.Contains(h);++i)playback.Advance(1.f/60);Check(!playback.Contains(h));
        h=playback.Create("test",-1,false);Check(playback.BeginWaiting(h));for(unsigned i=0;i<180;++i)playback.Advance(1.f/60);Check(playback.Contains(h));playback.Release(h);Check(h.system==0 && playback.ActiveCount()==0);
        auto first=playback.Create("test",1,false);auto second=playback.Create("test",1,false);Check(playback.ActiveCount()==2 && cc.created==2);playback.Release(first);Check(playback.Contains(second));playback.Release(second);
        EffectPlayback foreign([](auto){return Fixture();},textures,random,pc,cc);auto other=foreign.Create("TEST",1,false);auto copy=other;playback.Release(copy);Check(copy.id==other.id && foreign.Contains(other));foreign.Clear();Check(!foreign.Contains(other));
        auto clipped=playback.Create("test",1,true);Check(playback.Contains(clipped));playback.Release(clipped);Check(playback.ActiveCount()==0);Reject([&]{playback.Create("../test",1,false);});Reject([&]{playback.Advance(-1);});
        auto zero=playback.Create("test",0,false);Check(playback.BeginWaiting(zero));playback.Advance(0);Check(!playback.Contains(zero));
        playback.Clear();Check(pc.instances==0 && cc.cylinders==0);
        {GobEffectInstance gob({"test",1,0,0},parent,playback);gob.SetVisible(false);Check(playback.ActiveCount()==0);
            gob.SetVisible(true);const auto first_handle=gob.Handle();Check(gob.Visible() && playback.Contains(first_handle));
            gob.SetVisible(true);Check(playback.ActiveCount()==1 && !playback.Contains(first_handle) && gob.Handle().id!=first_handle.id);
            playback.Advance(.05f);gob.SetVisible(false);Check(!gob.Visible() && gob.Handle().system==0 && playback.PendingCount()==1);
            gob.SetVisible(false);Check(playback.PendingCount()==1);gob.SetVisible(true);Check(playback.ActiveCount()==1 && playback.PendingCount()==1);
            playback.Clear();Check(!playback.Contains(gob.Handle()));}
        Check(pc.instances==0 && cc.cylinders==0);
        {ArenaResources arena;arena.description.world="Q01";arena.description.scene="Q01";SceneGob gob;gob.name="effect";gob.type=8;gob.position={5,6,7};gob.flags[0]=1;
            BinaryXmlNode root;root.name="PAL4-GameObject-Parameters";BinaryXmlNode config;config.name="PAL4_GameObject-effect";config.attributes={{"PAL4_GameObject-effect-name",3,std::string("test")},{"PAL4_GameObject-effect-times",1,std::int32_t(1)},{"PAL4_GameObject-effect-distance-clip",1,std::int32_t(0)}};root.children.push_back(config);const auto bytes=BinaryXmlConfig::Serialize(root);Check(bytes && gob.config.Parse(*bytes));arena.catalog.gobs.push_back(std::move(gob));
            SceneMinimap map("Q01","Q01",[](auto)->std::optional<std::vector<std::uint8_t>>{return {};});SceneCollision collision;SceneObjects objects(arena,map,[](auto,auto)->std::optional<std::vector<std::uint8_t>>{return {};},&playback);
            objects.BindMovement(collision,[](auto,auto){return true;});
            objects.ActivateInitialEffects();Check(playback.ActiveCount()==1);
            unsigned token{};playback.Visit([&](unsigned t,const EffectDialog&){token=t;});
            objects.ActivateInitialEffects();playback.Visit([&](unsigned t,const EffectDialog&){Check(t==token);});
            // M19/2: MN001 and Jeffect004 move in parallel. The script drives
            // the GOB, not an NPC hook. Keep the same Dialog and local offset.
            const auto check_frame=[&](Point3 p){
                Check(objects.States()[0].position==p && playback.ActiveCount()==1 && playback.PendingCount()==0);
                unsigned visited{};
                playback.Visit([&](unsigned t,const EffectDialog& d){
                    const auto& m=d.WorldTransform();
                    Check(t==token && d.Waiting() && m[12]==p[0] && m[13]==p[1]+1 && m[14]==p[2]+1);
                    ++visited;
                });
                Check(visited==1);
            };
            Check(!objects.StartScriptObjectMovement({1,1},"effect",3.5f,{895,312,1027},false));
            objects.Advance(1.75f);check_frame({450,159,517});
            objects.Advance(1.75f);check_frame({895,312,1027});
            Check(objects.SetScriptObjectPosition("effect",{5,6,7}));
            check_frame({5,6,7});
            std::ostringstream initial;objects.WriteReport(initial);Check(initial.str().find("\"initial_effect_pending\":false")!=std::string::npos);
            Check(objects.SetVisible("effect",true) && playback.ActiveCount()==1 && objects.States()[0].world_attached && !objects.Drawable(0));
            Check(objects.States()[0].movement_registered && objects.States()[0].movement_shapes==0);
            playback.Visit([&](unsigned,const EffectDialog& d){Check(d.Waiting() && d.WorldTransform()[12]==5 && d.WorldTransform()[13]==7);});
            playback.Advance(.05f);Check(objects.SetVisible("effect",false) && playback.PendingCount()==2 && !objects.States()[0].world_attached && !objects.States()[0].movement_registered);playback.Clear();
            Check(objects.SetScriptObjectPosition("effect",{11,12,13}) && playback.ActiveCount()==0);
            Check(objects.SetVisible("effect",true));
            playback.Visit([&](unsigned t,const EffectDialog&){token=t;});
            check_frame({11,12,13});
            Check(!objects.StartScriptObjectScale({1,2},"effect",2.f,1.f,false));
            objects.Advance(1.f);
            Check(playback.ActiveCount()==1);
            playback.Visit([&](unsigned t,const EffectDialog& d){
                const auto& m=d.WorldTransform();
                Check(t==token && m[0]==2 && m[5]==2 && m[10]==2 && m[12]==11 && m[13]==14 && m[14]==15);
            });
            playback.Clear();
            Check(objects.SetScriptObjectPosition("effect",{21,22,23}) && playback.ActiveCount()==0);
        }
        Check(pc.instances==0 && cc.cylinders==0);
    }
    Check(pc.instances==0 && cc.cylinders==0);std::cout<<"original effect active/pending timing, cache, repeat, world transform, stale/foreign handles and cleanup passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
