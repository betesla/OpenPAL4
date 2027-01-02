#include "core/effects/effect_sequence.h"
#include "core/effects/effect_dialog.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_tasks.h"
#include "core/effects/native_effect_sound.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_thunder.h"
#include "core/scene/world.h"
#include "core/session/debug_frame_control.h"
#include "core/resources/package.h"
#include "core/tasks/closed_track_spline.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <source_location>
#include <sstream>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v,std::source_location at=std::source_location::current()){if(!v)throw std::runtime_error("effect sequence contract at "+std::to_string(at.line()));}
template<class F> void Reject(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected);}
struct Random final:ParticleRandom {std::mt19937 engine;unsigned Time() override{return 1234;}void Seed(unsigned n) override{engine.seed(n);}int Next15() override{return static_cast<int>(engine() & 32767);}};
struct CameraRandom final:ParticleRandom {int value{};unsigned calls{},seeds{},calls_at_seed{};unsigned Time()override{return 1u;}void Seed(unsigned)override{++seeds;calls_at_seed=calls;}int Next15()override{++calls;return value;}};
BinaryXmlNode Task(std::string name,int mode,float wait,float duration){BinaryXmlNode n;n.name=name;n.attributes={{"Attr_Class_Name",3,name},{"Attr_Task_Wait_Mode",1,std::int32_t(mode)},{"Attr_Task_Wait_Time",2,wait},{"Attr_Task_Expect_Time",2,duration}};return n;}
EffectPlan Fixture(){EffectPlan p;p.object_ids={"particle","cylinder"};BinaryXmlNode particle;particle.name="RtkPrtStdAtomicObject";particle.attributes={{"Attr_Class_Name",3,particle.name},{"Attr_Prt_Texture",3,std::string("test.png")},{"Attr_Prt_MaxPrt",1,std::int32_t(8)},{"Attr_Prt_PrtEmit",1,std::int32_t(2)},{"Attr_Prt_PrtEmit_Bias",1,std::int32_t(0)},{"Attr_Prt_PrtLife",2,.5f},{"Attr_Prt_PrtLife_Bias",2,0.f},{"Attr_Prt_ColorGradual",1,std::int32_t(0)}};p.templates.emplace("particle",particle);
    BinaryXmlNode cylinder;cylinder.name="CylinderObject";cylinder.attributes={{"Attr_Class_Name",3,cylinder.name},{"Attr_Cylinder_Texture",3,std::string("test.png")},{"Attr_Cylinder_BorderNumb",1,std::int32_t(8)},{"Attr_Cylinder_Asterialize",1,std::int32_t(0)},{"Attr_Cylinder_Angel",2,360.f}};p.templates.emplace("cylinder",cylinder);
    auto decrease=Task("DecressTask",2,0,.4f);decrease.attributes.insert(decrease.attributes.end(),{{"Attr_Task_Decress_Decress",1,std::int32_t(1)},{"Attr_Task_Decress_Time",2,1.f}});
    p.task_ids={0,0,0,1,1};p.task_parameters={Task("ShowobjTask",2,.1f,0),decrease,Task("HideobjTask",1,0,0),Task("ShowobjTask",2,0,0),Task("HideobjTask",1,0,0)};
    BinaryXmlNode unused;unused.name="UnsupportedObject";p.templates.emplace("unused",unused);return p;
}
std::vector<std::uint8_t> Png(){const std::string hex="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";std::vector<std::uint8_t> bytes;for(std::size_t i=0;i<hex.size();i+=2)bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i,2),nullptr,16)));return bytes;}
struct NullCameraHostFactory final:IEffectCameraObjectHostFactory {
    unsigned calls{};
    std::unique_ptr<IEffectCameraObjectHost> Create(std::size_t,
        std::string_view,const BinaryXmlNode&) override {++calls;return {};}
};

// Check the embedded Dialogs too: XS028's rotating clumps are not in the
// outer TaskParamList. No level of the stock resource requests a spline.
EffectPlan CheckedXs028Plan(const EffectDocument& document) {
    unsigned tasks = 0, revolutions = 0;
    const auto visit = [&](auto&& self, const BinaryXmlNode& node) -> void {
        for (const auto& child : node.children) {
            if (node.name == "TaskParamList") {
                const auto* attr = child.FindAttribute("Attr_Class_Name");
                const auto* type = attr ? std::get_if<std::string>(&attr->value) : nullptr;
                Check(type && *type == child.name && *type != "TrackTask");
                ++tasks;
                if (*type == "RevoluteTask") ++revolutions;
            }
            self(self, child);
        }
    };
    visit(visit, document.xml.Root());
    Check(tasks == 247 && revolutions == 12);
    return ReadEffectPlan(document);
}
}
int main(int argc,char** argv){try{
    if(argc==3 && std::string_view(argv[1])=="xs028"){
        std::ifstream stream(argv[2],std::ios::binary);PackageReader package(stream);
        const auto read=[&](std::string_view member){return package.ReadIfPresent(member);};
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        struct Sound final:INativeEffectSound {
            unsigned count{};
            unsigned Play(std::string_view,bool,bool,const Point3&,float,float)override{return ++count;}
            bool Exists(unsigned id)override{return id && id<=count;}
            bool Playing(unsigned)override{return false;}
            bool Stop(unsigned id)override{return Exists(id);}
            bool SetPosition(unsigned id,const Point3&)override{return Exists(id);}
        } sound;
        {
            EffectPlayback playback([&](std::string_view name){
                return CheckedXs028Plan(*documents.Load(name));
            },textures,random,pc,cc,&sound);
            playback.BindArenaMessages();
            const auto issue=playback.SupportIssue("H_XS028");
            if(!issue.empty())throw std::runtime_error("H_XS028 preflight: "+issue);
        }
        for(float delta:{.017f,1.f/30,.01f}){
            std::vector<std::string> messages;
            EffectDialog dialog(CheckedXs028Plan(*documents.Load("H_XS028")),textures,random,pc,cc,&sound);
            dialog.BindMessageSender([&](unsigned,int,std::string_view text){messages.emplace_back(text);});
            Check(dialog.Prepare() && dialog.BeginWaiting());
            const auto& seq=dialog.Sequence();
            auto index=[&](std::string_view name){
                for(std::size_t i=0;i<seq.ObjectCount();++i)if(seq.ObjectName(i)==name)return i;
                throw std::runtime_error("missing XS028 object: "+std::string(name));
            };
            const auto lz=index("lzh2");
            Check(seq.Particle(lz)!=nullptr);
            const auto second=seq.ObjectTransform(lz);
            std::optional<EffectMatrix> first;
            bool clumpMoved=false,particleMoved=false;
            const auto inspect=[&](auto&& self,const EffectSequence& current)->void{
                for(std::size_t i=0;i<current.ObjectCount();++i){
                    if(const auto* nested=current.Nested(i);nested && nested->Child())
                        self(self,nested->Child()->Sequence());
                    if(current.ObjectName(i)!="mx4")continue;
                    Check(current.Clump(i)!=nullptr);
                    const auto& matrix=current.ObjectTransform(i);
                    ValidateEffectMatrix(matrix);
                    if(!first)first=matrix;
                    clumpMoved|=matrix!=*first;
                }
            };
            for(unsigned i=0;i<1000 && !seq.TasksFinished();++i){
                dialog.AdvanceTasks(delta);dialog.AdvanceObjects(delta);
                inspect(inspect,seq);
                ValidateEffectMatrix(seq.ObjectTransform(lz));
                particleMoved|=seq.ObjectTransform(lz)!=second;
            }
            Check(seq.TasksFinished() && clumpMoved && particleMoved);
            Check(messages==std::vector<std::string>{"ATK","ATK","ATK","ENDACT"});
            dialog.Reset();Check(!dialog.QueuedObjects());
        }
        Check(!pc.instances && !cc.cylinders);
        std::cout<<"H_XS028: clump and particle motion, 3 attacks and action end passed\n";
        return 0;
    }
    {
        const std::array<TrackPoint,5> points{{
            {0,0,0}, {15,-2,1}, {17,11,3}, {-1,3,-4}, {-8,1,6}}};
        const ClosedTrackSpline spline(points);
        // Measured against the original SDK, closed type 2 and smooth path 10.
        const auto check_sample = [&](float t, const TrackPoint& expected) {
            const auto actual = spline.Sample(t);
            for (std::size_t axis = 0; axis < actual.size(); ++axis)
                Check(std::abs(actual[axis] - expected[axis]) < 1e-5f);
        };
        check_sample(1.f/24.f, {3.08565021f,-1.12012148f,-.84931910f});
        check_sample(7.f/24.f, {18.7302876f,4.39185095f,3.22379708f});
        check_sample(1.f, points[0]);
        // Synthetic impulse responses of the reference sampler at t=0.
        // At 12 knots the +5 and -5 taps are no longer the same point.
        std::array<TrackPoint,12> impulses{};
        impulses[5][0]=1.f;
        impulses[6][1]=1.f;
        impulses[7][2]=1.f;
        const ClosedTrackSpline long_loop(impulses);
        const auto start=long_loop.Sample(0.f);
        Check(std::abs(start[0]+.00159489631f)<1e-7f);
        Check(std::abs(start[1]+.00079744816f)<1e-7f);
        Check(std::abs(start[2]-.00159489631f)<1e-7f);
        Check(start==long_loop.Sample(1.f));
    }
    if(argc==4 && std::string_view(argv[1])=="h076"){
        std::ifstream stream(argv[2],std::ios::binary);PackageReader package(stream);
        const auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(member);};
        EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;
        std::ofstream report(argv[3]);
        {EffectDialog dialog(ReadEffectPlan(*documents.Load("H_076")),textures,random,pc,cc);
            Check(dialog.Prepare() && dialog.BeginWaiting() && dialog.QueuedObjects()==3);
            Check(dialog.Sequence().ObjectCount()==4 && dialog.Sequence().IsDummy(3) && pc.instances==3 && cc.cylinders==0);
            for(unsigned i=0;i<60;++i){dialog.AdvanceTasks(1.f/60);dialog.AdvanceObjects(1.f/60);}
            for(unsigned i=0;i<3;++i){const auto* particle=dialog.Sequence().Particle(i);Check(particle && particle->Visible() && !particle->Snapshot().empty());}
            dialog.Sequence().WriteReport(report);
            Check(!dialog.RenderAllowed(3,{0,0,0}));dialog.Reset();Check(dialog.QueuedObjects()==0);
        }
        Check(bool(report) && pc.instances==0 && cc.cylinders==0);std::cout<<"original H_076: three smoke emitters, retail dummy skipped, cleanup passed\n";return 0;
    }
    if(argc==3 || argc==4){std::vector<float> deltas(180,1.f/60);if(argc==4){deltas.clear();std::ifstream times(argv[3]);float dt;while(times>>dt){Check(std::isfinite(dt)&&dt>=0&&deltas.size()<4096);deltas.push_back(dt);}Check(!deltas.empty());}
        std::ifstream stream(argv[1],std::ios::binary);PackageReader package(stream);auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(member))return {};return package.Read(member);};EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;std::ofstream out(argv[2]);
        {EffectSequence sequence(*documents.Load("H_077"),textures,random,pc,cc);Check(sequence.ObjectCount()==3 && sequence.ObjectName(0)=="P_01" && sequence.ObjectName(1)=="lz" && sequence.ObjectName(2)=="yzt3");out<<"{\"frames\":[";
            bool saw_particle=false,saw_delayed=false,saw_cylinder=false;
            for(std::size_t i=0;i<deltas.size();++i){sequence.Advance(deltas[i]);saw_particle|=!sequence.Particle(1)->Snapshot().empty();saw_delayed|=sequence.Particle(0)->Visible() && !sequence.Particle(0)->Snapshot().empty();saw_cylinder|=sequence.Cylinder(2)->Visible();if(i)out<<',';sequence.WriteReport(out);}
            Check(sequence.TasksFinished() && saw_particle && saw_delayed && saw_cylinder && !sequence.Particle(0)->Visible() && !sequence.Particle(1)->Visible() && !sequence.Cylinder(2)->Visible());out<<"],\"final\":";sequence.WriteReport(out);
            sequence.Restart();Check(!sequence.TasksFinished() && pc.created==2 && cc.created==1);sequence.Advance(.1f);sequence.Stop();Check(sequence.TasksFinished() && !sequence.Particle(1)->Visible());out<<",\"cached_restart\":true}";}
        Check(pc.instances==0 && cc.cylinders==0 && bool(out));
        Random dialog_random;ParticleCounts dialog_pc;EffectObjectCounts dialog_cc;std::ofstream lifecycle(std::string(argv[2])+".dialog.json");
        auto gob_plan=ReadEffectPlan(*documents.Load("H_077"));gob_plan.distance_clip=false; // Jeffect001原GobEffect参数覆盖EFT默认值。
        {EffectDialog dialog(gob_plan,textures,dialog_random,dialog_pc,dialog_cc);
            Check(dialog.Prepare() && !dialog.Waiting() && dialog.QueuedObjects()==3 && dialog.BeginWaiting());
            lifecycle<<"{\"frames\":[";
            for(std::size_t i=0;i<deltas.size();++i){dialog.AdvanceTasks(deltas[i]);dialog.AdvanceObjects(deltas[i]);if(i)lifecycle<<',';dialog.Sequence().WriteReport(lifecycle);}
            Check(!dialog.HasTasks() && !dialog.Waiting() && dialog.QueuedObjects()==0);
            Check(dialog_pc.created==2 && dialog_cc.created==1);lifecycle<<"],\"natural_reset\":true";
            Check(dialog.Prepare() && dialog.BeginWaiting());dialog.AdvanceTasks(.1f);dialog.AdvanceObjects(.1);
            auto parent=IdentityEffectMatrix();parent[12]=100;dialog.SetTransform({1,2,3},{0,90,0},{1,1,1});dialog.SetParentTransform(parent);
            Check(dialog.WorldTransform()[12]==101);const auto duration=dialog.Stop(false);
            Check(duration==2 && !dialog.HasTasks() && dialog.QueuedObjects()==3 && dialog.Sequence().Particle(1)->Visible());
            lifecycle<<",\"stop_duration\":"<<duration<<",\"stopped\":";dialog.Sequence().WriteReport(lifecycle);
            for(unsigned i=0;i<150;++i)dialog.AdvanceObjects(1./60);
            for(const auto& p:dialog.Sequence().Particle(1)->Snapshot())Check(p.color[3]==0);
            dialog.Reset();Check(dialog.QueuedObjects()==0);Check(dialog_pc.created==2 && dialog_cc.created==1);
            lifecycle<<",\"cached_resume\":true,\"timed_drain\":true,\"sdk_equivalence\":false}";
        }
        Check(dialog_pc.instances==0 && dialog_cc.cylinders==0 && bool(lifecycle));
        std::cout<<"original H_077 three objects/ten tasks plus Dialog prepare/wait/natural reset/cached resume/stop/drain/release passed\n";return 0;
    }
    EffectTextures textures([](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(name.ends_with(".dds"))return {};return Png();});Random random;ParticleCounts pc;EffectObjectCounts cc;
    {
        Random rng;ParticleCounts counts;EffectObjectCounts objects;
        EffectSequence sequence(Fixture(),textures,rng,counts,objects);
        const auto report=[&]{std::ostringstream out;sequence.WriteReport(out);return out.str();};
        for(unsigned run=0;run<3;++run){
            if(run)sequence.Restart();
            sequence.Advance(.05f);
            if(run==1)sequence.Stop();
            const auto before=report();
            sequence.DestroyTasks();
            Check(!sequence.HasTasks() && before==report());
            sequence.DestroyTasks();
            Check(report()==before);
        }
    }
    {
        BinaryXmlNode thunder;
        thunder.name="ThunderObject";
        thunder.attributes={{"Attr_Thunder_Texture",3,std::string("test.png")},
            {"Attr_Thunder_Fps",2,40.f},{"Attr_Thunder_Local_Model",1,std::int32_t(1)},
            {"Attr_Thunder_Target_y",2,100.f},{"Attr_Thunder_Section_Min_Height",2,.1f},
            {"Attr_Thunder_Section_Max_Height",2,.2f}};
        CameraRandom order;
        EffectObjectCounts objects;
        EffectThunder bolt(thunder,textures,order,objects);
        RenderCamera view;
        view.eye={0,0,-20};
        bolt.SetSceneCamera(view);
        bolt.Show(true);
        bolt.Advance(.017);
        Check(order.calls==0 && bolt.Mesh().draws.empty());
        bolt.Advance(.017);
        Check(order.calls>0 && !bolt.Mesh().draws.empty());
        const auto calls=order.calls;
        bolt.Advance(.017);
        Check(order.calls==calls && !bolt.Mesh().draws.empty());
    }
    {EffectSequence sequence(Fixture(),textures,random,pc,cc);Check(sequence.ObjectCount()==2 && !sequence.Particle(0)->Visible());sequence.Advance(.05f);Check(!sequence.Particle(0)->Visible() && sequence.Particle(0)->Snapshot().empty() && sequence.Cylinder(1)->Visible());sequence.Advance(.05f);Check(sequence.Particle(0)->Visible());
        for(unsigned i=0;i<30 && !sequence.TasksFinished();++i){sequence.Advance(.05f);}
        Check(sequence.TasksFinished() && !sequence.Particle(0)->Visible() && !sequence.Cylinder(1)->Visible());sequence.Restart();Check(pc.created==1 && cc.created==1);sequence.Advance(.1f);sequence.Stop();Check(!sequence.Particle(0)->Visible());}
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.object_ids={"cylinder"};plan.task_ids={0};
        auto position=Task("PositionTask",2,0,1);
        position.attributes.insert(position.attributes.end(),{{"Attr_Task_Position_Result",1,std::int32_t(1)},
            {"Attr_Task_Position_x",2,10.f},{"Attr_Task_Position_y",2,20.f},{"Attr_Task_Position_z",2,30.f}});
        plan.task_parameters={position};
        EffectPlayback preflight([&](std::string_view){return plan;},textures,random,pc,cc);
        Check(preflight.SupportIssue("CYLINDER_POSITION").empty());
        EffectRangeRandom ranges(1u);EffectSequence sequence(plan,textures,random,pc,cc,false,nullptr,&ranges);
        const auto before=sequence.Cylinder(0)->Position();
        Check(sequence.Cylinder(0)->TaskFacet(0x100u,"PositionTask")==0x120u);
        sequence.BeginTasks(true);for(unsigned i=0;i<30;++i)sequence.AdvanceTasks(1.f/60.f);
        const auto moved=sequence.Cylinder(0)->Position();const auto& matrix=sequence.Cylinder(0)->Transform();
        Check(moved!=before && moved[0]==matrix[12] && moved[1]==matrix[13] && moved[2]==matrix[14]);
        sequence.DestroyTasks();
    }
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.object_ids={"cylinder"};plan.task_ids={0};
        auto wobble=Task("WobbleTask",2,0,.25f);
        wobble.attributes.insert(wobble.attributes.end(),{{"Attr_Task_Wobble_Range",2,3.f},
            {"Attr_Task_Wobble_Fps",2,2.f}});plan.task_parameters={wobble};
        EffectPlayback preflight([&](std::string_view){return plan;},textures,random,pc,cc);
        Check(preflight.SupportIssue("CYLINDER_WOBBLE").empty());
        EffectSequence sequence(plan,textures,random,pc,cc,false);
        sequence.BeginTasks(true);for(unsigned i=0;i<10u&&!sequence.TasksFinished();++i)sequence.AdvanceTasks(.1f);
        Check(sequence.TasksFinished());sequence.DestroyTasks();
        EffectCylinder cylinder(plan.templates.at("cylinder"),textures,cc);const auto before=cylinder.Position();
        EffectTaskBinding binding{};binding.configuration=wobble;binding.position=&cylinder;
        unsigned ticks{};
        {EffectTasks tasks({binding},{},true,{},[&]{++ticks;return 250u;});
            for(unsigned i=0;i<10u&&!tasks.Finished();++i)tasks.Advance(.1f);
            const auto moved=cylinder.Position();const auto& matrix=cylinder.Transform();
            float expected=before[1];for(unsigned i=0;i<ticks;++i)expected+=static_cast<float>(std::sin(.5)*3.0);
            Check(tasks.Finished() && ticks>0u);
            Check(moved[0]==before[0] && moved[2]==before[2]);
            Check(moved[1]==expected);
            Check(moved[0]==matrix[12] && moved[1]==matrix[13] && moved[2]==matrix[14]);}
        plan.object_ids={"particle"};
        Check(preflight.SupportIssue("PARTICLE_WOBBLE").empty());
        auto fixed=std::make_shared<const std::function<std::uint32_t()>>([]{return 250u;});
        EffectSequence emitter(plan,textures,random,pc,cc,true,nullptr,nullptr,nullptr,{},fixed);
        const auto y=emitter.Particle(0)->Position()[1];
        for(unsigned i=0;i<10u&&!emitter.TasksFinished();++i)emitter.AdvanceTasks(.1f);
        Check(emitter.TasksFinished() && emitter.Particle(0)->Position()[1]>y);
    }
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.camera_start=1.f;plan.object_ids={"cylinder"};plan.task_ids={0};
        auto wobble=Task("WobbleTask",2,0,.25f);wobble.attributes.insert(wobble.attributes.end(),
            {{"Attr_Task_Wobble_Range",2,3.f},{"Attr_Task_Wobble_Fps",2,2.f}});plan.task_parameters={wobble};
        DebugFrameControl clock([]{return 17u;});
        EffectPlayback playback([&](std::string_view){return plan;},textures,random,pc,cc,nullptr,nullptr,nullptr,clock.Reader());
        const auto handle=playback.CreateWaiting("CYLINDER_DEBUG_CLOCK",1,false);
        Check(playback.Contains(handle));const auto* cylinder=playback.Dialog(handle)->Sequence().Cylinder(0);
        const auto before=cylinder->Position();
        // The Dialog already exists: changing the input reaches its actual task
        // through the prebound reader, without rebuilding any object or task.
        for(unsigned i=0;i<3&&playback.Contains(handle);++i){
            const auto command="@"+std::to_string(i+1)+" EFFECT_TICK 250";
            Check(clock.SetEffectTick(command,i+1,true).find("\"ok\":true")!=std::string::npos);
            Check(clock.BeginFrame());playback.Advance(.05f);
        }
        Check(playback.Contains(handle));const auto after=cylinder->Position();
        Check(after!=before&&after[1]+playback.Dialog(handle)->WorldTransform()[13]==cylinder->Transform()[13]);
        Check(clock.Status().find("\"reader_calls\":0")==std::string::npos);
        playback.Clear();
    }
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.camera_start=1.f;plan.object_ids={"cylinder"};plan.task_ids={0};
        auto message=Task("MessageTask",2,.7f,0.f);message.attributes.push_back({"Attr_Task_Message_What",3,std::string("ATK")});plan.task_parameters={message};
        EffectPlayback playback([&](std::string_view){return plan;},textures,random,pc,cc);
        EffectPlayback::Handle handle{};std::vector<std::string> delivered;
        playback.BindMessageListener(&playback,[&](auto actual,std::string_view text){Check(actual.id==handle.id && actual.system==handle.system);delivered.emplace_back(text);});
        Check(playback.SupportIssue("CYLINDER_MESSAGE").empty());handle=playback.CreateWaiting("CYLINDER_MESSAGE",1,false);Check(playback.Contains(handle));
        playback.Advance(.5f);Check(delivered.empty());for(unsigned i=0;i<30 && delivered.empty();++i)playback.Advance(.02f);
        Check(delivered==std::vector<std::string>{"ATK"});playback.Clear();playback.UnbindMessageListener(&playback);
    }
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.camera_start=1.f;plan.object_ids={"strip"};plan.task_ids={0};
        BinaryXmlNode strip;strip.name="StripObject";strip.attributes={{"Attr_Class_Name",3,strip.name},{"Attr_Strip_Texture",3,std::string("test.png")},{"Attr_Strip_Wdith",2,8.f},{"Attr_Strip_Height",2,4.f},{"Attr_Strip_Straight_Creator",1,std::int32_t(1)}};
        plan.templates.emplace("strip",strip);auto message=Task("MessageTask",2,.7f,0.f);message.attributes.push_back({"Attr_Task_Message_What",3,std::string("ATK")});plan.task_parameters={message};
        EffectPlayback playback([&](std::string_view){return plan;},textures,random,pc,cc);EffectPlayback::Handle handle{};std::vector<std::string> delivered;
        Check(playback.SupportIssue("STRIP_MESSAGE")=="effect message owner is not bound");
        playback.BindMessageListener(&playback,[&](auto actual,std::string_view text){Check(actual.id==handle.id && actual.system==handle.system);delivered.emplace_back(text);});
        Check(playback.SupportIssue("STRIP_MESSAGE").empty());handle=playback.CreateWaiting("STRIP_MESSAGE",1,false);Check(playback.Contains(handle));
        playback.Advance(.5f);Check(delivered.empty());for(unsigned i=0;i<30 && delivered.empty();++i)playback.Advance(.02f);
        Check(delivered==std::vector<std::string>{"ATK"});playback.Clear();playback.UnbindMessageListener(&playback);
    }
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto plan=Fixture();plan.camera_start=1.f;plan.object_ids={"particle"};plan.task_ids={0};plan.task_parameters={Task("ShowobjTask",2,0,1)};
        auto& node=plan.templates.at("particle");node.attributes.push_back({"Attr_Prt_Is_Billboard",1,std::int32_t(1)});node.attributes.push_back({"Attr_Prt_Is_Point",1,std::int32_t(0)});node.attributes.push_back({"Attr_PreRender_Time",2,1.f});
        EffectPlayback playback([&](std::string_view){return plan;},textures,random,pc,cc);
        RenderCamera camera;camera.eye={0,0,-20};camera.right={1,0,0};camera.up={0,1,0};camera.at={0,0,1};playback.SetSceneCamera(camera);
        auto handle=playback.CreateWaiting("PRERENDER",1,false);Check(playback.Contains(handle));
        const auto* dialog=playback.Dialog(handle);Check(dialog && dialog->Sequence().Particle(0)->IsCollection() && !dialog->Sequence().Particle(0)->CollectionVisuals().empty());
        playback.Clear();Check(pc.instances==0);
        handle=playback.CreateWaiting("PRERENDER",1,false);Check(playback.Contains(handle));playback.Clear();Check(pc.instances==0);
    }
    {EffectSequence deferred(Fixture(),textures,random,pc,cc,false);Check(!deferred.HasTasks());
        deferred.ReleaseObject(1);Reject([&]{deferred.BeginTasks(false);});Reject([&]{deferred.ResetObject(1);});
        deferred.AdvanceObjects(.1);deferred.EnsureObject(1);deferred.BeginTasks(false);
        Reject([&]{deferred.ReleaseObject(0);});deferred.DestroyTasks();deferred.ReleaseObject(0);deferred.AdvanceObjects(.1);}
    Check(pc.instances==0 && cc.cylinders==0);
    {
        auto p=Fixture();p.camera_start=1;p.object_ids.push_back("editor");
        BinaryXmlNode dummy;dummy.name="ClumpObject";dummy.attributes={{"Attr_Class_Name",3,dummy.name},{"Attr_Dumy",1,std::int32_t(1)}};
        p.templates.emplace("editor",dummy);p.task_ids.push_back(2);
        // Retail skips even an otherwise unsupported task on an editor dummy.
        p.task_parameters.push_back(Task("EditorOnlyUnsupportedTask",2,0,-1));
        EffectDialog dialog(p,textures,random,pc,cc);
        Check(!dialog.Sequence().HasObject(2));
        Check(dialog.Prepare() && dialog.QueuedObjects()==2 && dialog.BeginWaiting());
        Check(dialog.Sequence().IsDummy(2) && dialog.Sequence().HasObject(2));
        dialog.AdvanceTasks(.2f);dialog.AdvanceObjects(.2f);
        Check(dialog.Sequence().Particle(0)->Visible());
        dialog.Reset();Check(dialog.QueuedObjects()==0 && !dialog.HasTasks());
        p.templates["editor"].attributes.back().value=std::int32_t(0);
        Reject([&]{EffectSequence unsupported(p,textures,random,pc,cc);});
    }
    Check(pc.instances==0 && cc.cylinders==0);
    auto dialog_plan=Fixture();dialog_plan.camera_start=1;
    {const auto particles_created=pc.created,cylinders_created=cc.created;
        EffectDialog dialog(dialog_plan,textures,random,pc,cc);Check(!dialog.HasTasks() && dialog.QueuedObjects()==0);
        Reject([&]{dialog.SetParentTransform(IdentityEffectMatrix());});
        Check(dialog.Prepare() && dialog.HasTasks() && !dialog.Waiting() && dialog.QueuedObjects()==2);
        dialog.AdvanceTasks(1);Check(!dialog.Sequence().Cylinder(1)->Visible());
        dialog.SetTransform({2,3,4},{0,0,0},{2,3,4});auto parent=IdentityEffectMatrix();parent[12]=10;parent[13]=20;parent[14]=30;
        dialog.SetParentTransform(parent);Check(dialog.WorldTransform()[12]==12 && dialog.WorldTransform()[13]==23);
        Check(dialog.Sequence().Cylinder(1)->Transform()[12]==12);
        Check(dialog.BeginWaiting() && dialog.Waiting() && !dialog.BeginWaiting());
        dialog.AdvanceTasks(.1f);dialog.AdvanceObjects(.1);Check(dialog.Sequence().Particle(0)->Visible());
        for(unsigned i=0;i<30 && dialog.HasTasks();++i){dialog.AdvanceTasks(.05f);dialog.AdvanceObjects(.05);}
        Check(!dialog.HasTasks() && !dialog.Waiting() && dialog.QueuedObjects()==0);
        Check(!dialog.Sequence().Particle(0)->Visible() && !dialog.Sequence().Cylinder(1)->Visible());
        Check(dialog.Prepare() && dialog.BeginWaiting());Check(pc.created==particles_created+1 && cc.created==cylinders_created+1);
        dialog.AdvanceTasks(.1f);dialog.AdvanceObjects(.1);const auto live=dialog.Sequence().Particle(0)->Snapshot().size();Check(live>0);
        const auto duration=dialog.Stop(false);Check(duration>=.5 && !dialog.HasTasks() && dialog.QueuedObjects()==2 && dialog.Sequence().Particle(0)->Visible());
        Check(dialog.Sequence().Particle(0)->Snapshot().size()==live);dialog.AdvanceObjects(.01);Check(dialog.Sequence().Particle(0)->Snapshot().size()<=live);
        dialog.AdvanceObjects(2);for(const auto& p:dialog.Sequence().Particle(0)->Snapshot())Check(p.color[3]==0);dialog.Reset();Check(dialog.QueuedObjects()==0);
        Check(dialog.Prepare() && dialog.BeginWaiting());dialog.SetTransform({2,3,4},{0,0,0},{1,1,1});dialog.SetParentTransform(parent);
        (void)dialog.Stop(true);Check(dialog.WorldTransform()[12]==2);dialog.Reset();
        Reject([&]{dialog.AdvanceTasks(-1);});Reject([&]{dialog.AdvanceObjects(-1);});
        auto invalid=IdentityEffectMatrix();invalid[3]=1;Reject([&]{dialog.SetParentTransform(invalid);});
    }
    Check(pc.instances==0 && cc.cylinders==0);
    auto clipped=dialog_plan;clipped.distance_clip=true;{EffectDialog valid(clipped,textures,random,pc,cc);Check(valid.Prepare());const auto& m=valid.Sequence().Particle(0)->Transform();const Point3 center{m[12],m[13],m[14]};Check(valid.RenderAllowed(0,center,0));Check(valid.RenderAllowed(0,{center[0]+1200,center[1],center[2]}));Check(!valid.RenderAllowed(0,{center[0]+1201,center[1],center[2]}));Reject([&]{valid.RenderAllowed(0,center,-1);});}
    {
        auto probability=Fixture();probability.object_ids={"cylinder"};probability.task_ids={0};probability.task_parameters={Task("ShowobjTask",2,0,1)};
        CameraRandom order;
        auto particle=dialog_plan;
        particle.camera_start=.5f;
        {
            EffectDialog first(particle,textures,order,pc,cc);
            Check(order.seeds==0 && order.calls==0);
            Check(first.Prepare() && order.seeds==1 && order.calls_at_seed==1);
            Check(first.RuntimeByte(88)==1u);
        }
        CameraRandom sampled;probability.camera_start=.5f;
        {EffectDialog low(probability,textures,sampled,pc,cc);Check(low.Prepare() && sampled.calls==1u && low.RuntimeByte(88)==1u);low.Reset();}
        sampled.value=32767;
        {EffectDialog high(probability,textures,sampled,pc,cc);Check(high.Prepare() && sampled.calls==2u && high.RuntimeByte(88)==0u);high.Reset();}
        probability.camera_start=1.f;
        {EffectDialog certain(probability,textures,sampled,pc,cc);Check(certain.Prepare() && sampled.calls==2u && certain.RuntimeByte(88)==1u);certain.Reset();}
    }
    auto bad_tasks=dialog_plan;bad_tasks.task_ids[0]=99;{EffectDialog invalid(bad_tasks,textures,random,pc,cc);Reject([&]{(void)invalid.Prepare();});}
    Check(pc.instances==0 && cc.cylinders==0);
    auto missing=Fixture();missing.task_ids[0]=99;Reject([&]{EffectSequence invalid(missing,textures,random,pc,cc);});Check(pc.instances==0 && cc.cylinders==0);
    auto referenced=Fixture();referenced.object_ids.push_back("unused");Reject([&]{EffectSequence invalid(referenced,textures,random,pc,cc);});Check(pc.instances==0 && cc.cylinders==0);
    {
        EffectPlan camera;camera.object_ids={"camera"};BinaryXmlNode node;node.name="CameraObject";
        node.attributes={{"Attr_Class_Name",3,std::string("CameraObject")}};camera.templates.emplace("camera",node);
        Reject([&]{EffectSequence unbound(camera,textures,random,pc,cc,false);});
        NullCameraHostFactory factory;Reject([&]{EffectSequence missing_host(camera,textures,random,pc,cc,false,nullptr,nullptr,&factory);});
        Check(factory.calls==1);
    }
    std::cout<<"cross-object task ordering, referenced-only creation, Decress, restart and rollback passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
