#include "core/effects/effect_particle.h"
#include "core/scene/game_world_weather_effects.h"
#include "core/base/frame_profile.h"
#include "core/effects/particle_draw.h"
#include "core/effects/effect_particle_message.h"
#include "core/effects/effect_billboard.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_transform.h"
#include "core/resources/package.h"
#include "core/effects/particle_simulation_state.h"
#include "core/effects/particle_frame_algorithms.h"
#include <algorithm>
#include <array>
#include <cfenv>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <source_location>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace pal4;using namespace pal4::portable;
namespace {
struct SimulationParityRuntime {
    std::map<std::uint32_t,std::uint32_t> words;
    std::map<std::uint32_t,std::uint8_t> bytes;
    std::uint32_t ReadWord(std::uint32_t a){return words.at(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v){words[a]=v;}
    std::uint8_t ReadByte(std::uint32_t a){return bytes.at(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v){bytes[a]=v;}
    std::uint32_t ObjectTransform(std::uint32_t f){return f;}
    ParticleVisualPoint TransformVector(std::uint32_t,ParticleVisualPoint p){return p;}
    ParticleVisualPoint TransformPosition(std::uint32_t,ParticleVisualPoint p){return p;}
    ParticleVisualPoint Normalize(ParticleVisualPoint p){return p;}
};
void Check(bool v,std::source_location where=std::source_location::current()){if(!v)throw std::runtime_error("original particle adapter contract failed at "+std::to_string(where.line()));}
template<class F> void Reject(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}Check(caught);}
struct Random final:ParticleRandom {bool isolated{};bool IsolatedDraws()const noexcept override{return isolated;}std::mt19937 engine;unsigned seeds{},calls{},time_reads{};unsigned Time() override{++time_reads;return 1234;}void Seed(unsigned n) override{engine.seed(n);++seeds;}int Next15() override{++calls;return static_cast<int>(engine() & 32767);}};
BinaryXmlNode Fixture(){BinaryXmlNode n;n.name="RtkPrtStdAtomicObject";n.attributes={{"Attr_Prt_Texture",3,std::string("test.png")},{"Attr_Prt_MaxPrt",1,std::int32_t(8)},{"Attr_Prt_PrtEmit",1,std::int32_t(2)},{"Attr_Prt_PrtEmit_Bias",1,std::int32_t(0)},{"Attr_Prt_EmitGap",2,1.f},{"Attr_Prt_PrtLife",2,.5f},{"Attr_Prt_PrtLife_Bias",2,0.f},{"Attr_Prt_InitVel",2,2.f},{"Attr_Prt_InitDir_y",2,1.f},{"Attr_Prt_ColorGradual",1,std::int32_t(0)},{"Attr_Prt_Atomic_Position_x",2,10.f},{"Attr_Prt_Atomic_Position_y",2,20.f}};return n;}
// Run both actual adapter paths. Compare all 23 words per slot and the
// underlying curves in addition to the visible PTank streams and CRT order.
void CheckPreroll(const BinaryXmlNode& config,EffectTextures& textures,bool requireEightSecondTank=false){
    Random a,b;
    b.isolated=true;
    ParticleCounts ca,cb;
    EffectParticle reference(config,textures,a,ca),batched(config,textures,b,cb);
    const auto compare=[&]{
        std::ostringstream left,right;
        reference.WriteReport(left);batched.WriteReport(right);
        Check(left.str()==right.str());
        Check(a.seeds==b.seeds && a.calls==b.calls && a.time_reads==b.time_reads && a.engine==b.engine);
        const auto x=reference.Snapshot(),y=batched.Snapshot();
        Check(x.size()==y.size());
        const auto same=[](const auto& p,const auto& q){
            using Bytes=std::array<std::byte,sizeof(p)>;
            Check(std::bit_cast<Bytes>(p)==std::bit_cast<Bytes>(q));
        };
        for(std::size_t i=0;i<x.size();++i){
            same(x[i].position,y[i].position);same(x[i].size,y[i].size);
            same(x[i].color,y[i].color);same(x[i].uv,y[i].uv);same(x[i].rotation,y[i].rotation);
        }
    };
    std::uint64_t steps{},packs{};
    for(auto* p:{&reference,&batched}){
        RenderCamera camera{};
        camera.right={1,0,0};camera.up={0,1,0};camera.at={0,0,1};camera.eye={0,0,-8};
        p->SetSceneCamera(camera);
        p->Show(true);p->SetEmission(true);
        p->SetRotation({.13f,-.2f,.45f});p->SetPosition({-3,8,17});
        profile::FrameScope frame;
        p->PreRender();
        Check(profile::active);
        if(p==&reference){
            steps=profile::current.particle_updates;
            packs=profile::current.particle_tank_packs;
            if(requireEightSecondTank)Check(steps==500 && packs==500);
        }else{
            // Weather assets also contain collections and zero-length pre-rolls.
            Check(profile::current.particle_updates==steps);
            Check(profile::current.particle_tank_packs<=packs);
            if(requireEightSecondTank)Check(profile::current.particle_tank_packs==2);
        }
    }
    compare();
    for(auto* p:{&reference,&batched}){
        p->Advance(.052,true);p->Advance(.102,false);
        p->PreRender();
    }
    compare();
    for(auto* p:{&reference,&batched}){
        p->Reset();p->SetEmission(true);p->Show(true);p->PreRender();p->Advance(.031);
    }
    compare();
}
void CheckPrerollBoundaries(EffectTextures& textures){
    for(const auto lifetime:{0.001f,0.016f,0.042f,0.6f,2.f}){
        auto n=Fixture();
        for(auto& a:n.attributes){
            if(a.name=="Attr_Prt_MaxPrt")a.value=std::int32_t(150);
            if(a.name=="Attr_Prt_PrtEmit")a.value=std::int32_t(7);
            if(a.name=="Attr_Prt_EmitGap")a.value=0.f;
            if(a.name=="Attr_Prt_PrtLife")a.value=lifetime;
            if(a.name=="Attr_Prt_PrtLife_Bias")a.value=lifetime>.02f?lifetime*.85f:0.f;
            if(a.name=="Attr_Prt_ColorGradual")a.value=std::int32_t(1);
        }
        n.attributes.insert(n.attributes.end(),{
            {"Attr_PreRender_Time",2,8.f},
            {"Attr_Prt_Force_x",2,0.37f},{"Attr_Prt_Gravitate",2,lifetime>1.f?0.7f:0.f},
            {"Attr_Prt_Gravitate_Pos_x",2,5.f},{"Attr_Prt_Gravitate_Pos_z",2,-2.f},
            {"Attr_Prt_EndCol_Red",1,std::int32_t(255)},{"Attr_Prt_StartCol_Alpha",1,std::int32_t(224)},
            {"Attr_Prt_StartSize_x",2,2.f},{"Attr_Prt_EndSize_x",2,6.f},
            {"Attr_Prt_StartSize_y",2,8.f},{"Attr_Prt_EndSize_y",2,4.f},
            {"Attr_Prt_2DRotateGradual",1,std::int32_t(1)},
            {"Attr_Prt_Start2DRotate",2,2.f},{"Attr_Prt_End2DRotate",2,6.f}});
        CheckPreroll(n,textures,true);
    }
}
BinaryXmlNode MessageTask(std::string text){BinaryXmlNode n;n.name="MessageTask";n.attributes={{"Attr_Class_Name",3,std::string("MessageTask")},{"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Wait_Time",2,0.f},{"Attr_Task_Expect_Time",2,0.f},{"Attr_Task_Message_What",3,std::move(text)}};return n;}
EffectPlan MessagePlan(){EffectPlan plan;plan.object_ids={"lz2"};plan.task_ids={0,0};plan.task_parameters={MessageTask("ATK"),MessageTask("ENDACT")};auto particle=Fixture();particle.attributes.insert(particle.attributes.begin(),{"Attr_Class_Name",3,std::string("RtkPrtStdAtomicObject")});plan.templates.emplace("lz2",std::move(particle));plan.camera_start=1.f;plan.distance_clip=false;return plan;}
std::vector<std::uint8_t> Png(){const std::string hex="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";std::vector<std::uint8_t> b;for(std::size_t i=0;i<hex.size();i+=2)b.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i,2),nullptr,16)));return b;}
std::size_t HeapBytes(const EffectParticle& particle){std::ostringstream report;particle.WriteReport(report,false);const auto text=report.str();const auto key=text.find("\"heap_bytes\":");Check(key!=std::string::npos);return std::stoull(text.substr(key+13));}
void CheckOriginalStrip(EffectDocuments& documents,EffectTextures& textures,Random& random,ParticleCounts& counts){
    const auto plan=ReadEffectPlan(*documents.Load("Y_003"));
    EffectParticle particle(plan.templates.at("lz"),textures,random,counts);
    Check(particle.IsCollection() && particle.Capacity()==30u);
    Check(particle.CollectionTemplate().Mesh().vertices.size()==6u);
    particle.Show(true);
    for(unsigned frame=0;frame<8 && particle.CollectionVisuals().empty();++frame)
        particle.Advance(1.0/60.0);
    const auto visuals=particle.CollectionVisuals();
    const auto visible=std::find_if(visuals.begin(),visuals.end(),
        [](const auto* visual){return visual->CollectionColor()[3]!=0u;});
    Check(visible!=visuals.end());
    std::size_t cursor{};
    const auto& mesh=particle.CollectionTemplate().Mesh();
    Check(PrepareParticleInstances(mesh,particle,IdentityEffectMatrix(),{},[&](auto&& sprites,const auto& state){
        for(const auto& q:sprites){
            while(cursor<visuals.size() && !visuals[cursor]->CollectionColor()[3])++cursor;
            Check(cursor<visuals.size());
            const auto* visual=visuals[cursor++];
            Check(q.color==visual->CollectionColor() && state.cull==visual->RenderState().cull);
            const auto& m=visual->Transform();
            constexpr unsigned source[]{1,4,0,2};
            for(unsigned k=0;k<4;++k){
                const auto& v=mesh.vertices[source[k]];
                Check(q.uv[(k&1)?2:0]==v.uv0[0] && q.uv[(k&2)?1:3]==v.uv0[1]);
                for(unsigned i=0;i<3;++i){
                    const float world=q.center[i]+((k&1)?q.halfRight[i]:-q.halfRight[i])+((k&2)?q.halfUp[i]:-q.halfUp[i]);
                    Check(std::abs(world-(m[12+i]+v.position[0]*m[i]+v.position[1]*m[4+i]))<.001f);
                }
            }
        }
    }));
    Check(cursor>0 && std::none_of(visuals.begin()+cursor,visuals.end(),[](const auto* v){return v->CollectionColor()[3]!=0;}));
    const auto before=(*visible)->Transform();
    auto parent=IdentityEffectMatrix();
    parent[12]=100.0f;parent[13]=-20.0f;parent[14]=15.0f;
    particle.SetParentTransform(parent);
    const auto moved=(*visible)->Transform();
    for(unsigned i=0;i<3;++i){
        Check(std::isfinite(moved[12+i]));
        Check(std::abs(moved[12+i]-before[12+i]-parent[12+i])<0.001f);
    }
    particle.Reset();
    Check(!particle.Visible());
}
}
int main(int argc,char** argv){try{
    if(argc==3 && std::string_view(argv[2])=="--weather-preroll"){
        std::ifstream input(argv[1],std::ios::binary);
        PackageReader package(input);
        auto read=[&](std::string_view path){return package.ReadIfPresent(path);};
        EffectDocuments documents(read);
        EffectTextures textures(read);
        unsigned tested=0;
        for(auto name:GameWorldWeatherEffects::kEffectNames){
            const auto plan=ReadEffectPlan(*documents.Load(name));
            for(auto& [key,node]:plan.templates){
                if(node.name!="RtkPrtStdAtomicObject")continue;
                try{CheckPreroll(node,textures);}
                catch(const std::exception& e){throw std::runtime_error(std::string(name)+"/"+key+": "+e.what());}
                ++tested;
            }
        }
        Check(tested>0);
        std::cout<<"Original weather pre-roll: "<<tested<<" emitters matched\n";
        return 0;
    }
    if(argc==3 && std::string_view(argv[2])=="--kuizhao-bottom"){
        std::ifstream input(argv[1],std::ios::binary);
        PackageReader package(input);
        auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
            if(!package.Find(member))return {};
            return package.Read(member);
        };
        EffectDocuments documents(read);EffectTextures textures(read);
        Random random;ParticleCounts counts;
        for(const auto* name:{"B01","B02"}){
            const auto plan=ReadEffectPlan(*documents.Load(name));
            Check(plan.object_ids==std::vector<std::string>{"lz2"});
            const auto& node=plan.templates.at("lz2");
            const auto* before=node.FindAttribute("Attr_Render_BeforeClump");
            const auto* rotate=node.FindAttribute("Attr_Prt_2DRotateGradual");
            const auto* texture=node.FindAttribute("Attr_Prt_Texture");
            Check(before && before->ToInt(0)==1u && rotate && rotate->ToInt(0)==1u && texture &&
                  std::get<std::string>(texture->value)=="HY\\explosion.1.png");
            {
                EffectParticle particle(node,textures,random,counts);
                Check(particle.SourceBlend()==5u && particle.DestinationBlend()==2u);
                particle.Show(true);
                bool visible=false,rotated=false;
                for(unsigned frame=0;frame<120u;++frame){
                    particle.Advance(1.0/60.0);
                    for(const auto& item:particle.Snapshot()){
                        Check(std::isfinite(item.rotation));
                        if(item.color[3]){visible=true;rotated|=item.rotation!=0.f;}
                    }
                }
                Check(visible && rotated);
            }
            Check(counts.instances==0u);
        }
        std::cout<<"Original B01/B02 bottom particles: additive blending and rotating live sprites verified\n";
        return 0;
    }
    if(argc==3 && std::string_view(argv[2])=="--tl01-negative-bias"){
        std::ifstream input(argv[1],std::ios::binary);
        PackageReader package(input);
        auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
            if(!package.Find(member))return {};
            return package.Read(member);
        };
        EffectDocuments documents(read);
        EffectTextures textures(read);
        const auto plan=ReadEffectPlan(*documents.Load("H_TL01"));
        const auto emitter=std::ranges::find_if(plan.templates,[](const auto& entry){
            const auto* bias=entry.second.FindAttribute("Attr_Prt_PrtEmit_Bias");
            return bias && bias->ToInt(0)==static_cast<std::uint32_t>(-1);
        });
        Check(emitter!=plan.templates.end());
        const auto* burst=emitter->second.FindAttribute("Attr_Prt_PrtEmit");
        Check(burst && burst->ToInt(0)==20u);
        Random random;
        ParticleCounts counts;
        // Skill 5513 targets the whole active party. Check the per-emitter
        // limit independently while all three share the effect counters.
        for(unsigned hz:{30u,60u,120u}){
            Check(counts.instances==0u);
            EffectParticle a(emitter->second,textures,random,counts);
            EffectParticle b(emitter->second,textures,random,counts);
            EffectParticle c(emitter->second,textures,random,counts);
            const std::array party{&a,&b,&c};
            Check(counts.instances==party.size());
            std::array<std::size_t,3> peak{};
            for(auto* particle:party){
                Check(particle->Capacity()==50u);
                particle->Show(true);
            }
            for(unsigned frame=0;frame<3*hz;++frame){
                for(std::size_t i=0;i<party.size();++i){
                    party[i]->Advance(1./hz);
                    peak[i]=std::max(peak[i],party[i]->Snapshot().size());
                }
            }
            for(auto n:peak)Check(n>0u && n<=50u);
            std::cout<<"H_TL01 "<<hz<<" Hz peaks: "<<peak[0]<<", "<<peak[1]<<", "<<peak[2]<<'\n';
        }
        Check(counts.instances==0u);
        std::cout<<"Retail H_TL01 particle played with signed bias -1 and capacity 50\n";
        return 0;
    }
    { // Compare both original curve variants by binary32 representation.
        Check(std::fegetround()==FE_TONEAREST);
        const auto check_curve=[](float start,float slope,float age){
            for(bool store:{false,true}){
                const auto original=particle_frame_detail::ParticleCurveValue(start,slope,age,store);
                const auto candidate=particle_frame_detail::ParticleCurveValueBinary32(start,slope,age,store);
                Check(std::bit_cast<std::uint32_t>(original)==std::bit_cast<std::uint32_t>(candidate));
            }
        };
        constexpr auto infinity=std::numeric_limits<float>::infinity();
        const float edges[]{0.f,-0.f,1.f,-1.f,0x1p-40f,-0x1p40f,
            std::nextafter(0x1p-40f,0.f),std::nextafter(0x1p40f,infinity),
            std::nextafter(1.f,0.f),std::nextafter(1.f,infinity),
            0x1p-149f,0x1p-126f,infinity,-infinity,std::bit_cast<float>(0x7fc12345u)};
        for(float start:edges)for(float slope:edges)for(float age:edges)check_curve(start,slope,age);
        Check(particle_frame_detail::ParticleCurveBinary32Input(-0.f));
        Check(particle_frame_detail::ParticleCurveBinary32Input(0x1p-40f));
        Check(particle_frame_detail::ParticleCurveBinary32Input(-0x1p40f));
        Check(!particle_frame_detail::ParticleCurveBinary32Input(std::nextafter(0x1p40f,infinity)));
        std::mt19937 bits(0x50414c34u);
        const auto sample=[&] {
            const auto word=static_cast<std::uint32_t>(bits());
            const auto exponent=87u+(word>>23u)%80u;
            return std::bit_cast<float>((word&0x807fffffu)|(exponent<<23u));
        };
        for(unsigned i=0;i<50000;++i){
            const float start=sample(),slope=sample(),age=sample();
            check_curve(start,slope,age);
            const float cancel=-(slope*age);
            check_curve(cancel,slope,age);
            check_curve(std::nextafter(cancel,0.f),slope,age);
        }
    }
    { // The portable fixed-parameter view and original state path start from
      // identical bytes and external records, including expiration over frames.
        ParticleVisualState original,portable; SimulationParityRuntime a,b;
        original.WriteWord(44u,0x1000u);original.WriteWord(160u,0x2000u);original.WriteWord(164u,0x2004u);original.WriteWord(208u,1u);
        original.WriteWord(228u,std::bit_cast<std::uint32_t>(3.f));original.WriteWord(232u,std::bit_cast<std::uint32_t>(4.f));
        original.WriteWord(240u,std::bit_cast<std::uint32_t>(.5f));
        a.words[0x2000u]=0x3000u;a.bytes[0x3000u]=1;
        for(auto offset:{4u,8u,16u,44u,48u,52u,68u,72u,76u})a.words[0x3000u+offset]=std::bit_cast<std::uint32_t>(offset==8u?1.f:float(offset)*.01f);
        portable=original;b=a;
        for(double dt:{.1,.2,.3,.4}){
            ParticleSimulationStateView view(portable);
            const auto x=particle_frame_detail::SimulateParticles(original,dt,a);
            const auto y=particle_frame_detail::SimulateParticles(view,dt,b);
            Check(x==y && original.bytes==portable.bytes && a.words==b.words && a.bytes==b.bytes);
        }
    }
    if(argc==3 || argc==4){std::vector<double> deltas(180,1./60);if(argc==4){deltas.clear();std::ifstream replay(argv[3]);double dt;while(replay>>dt){Check(std::isfinite(dt)&&dt>=0&&deltas.size()<4096);deltas.push_back(dt);}Check(!deltas.empty());}std::ifstream input(argv[1],std::ios::binary);PackageReader package(input);auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(member))return {};return package.Read(member);};EffectDocuments documents(read);EffectTextures textures(read);const auto plan=ReadEffectPlan(*documents.Load("H_077"));ParticleCounts counts;Random random;std::ofstream out(argv[2]);out<<"{\"templates\":[";bool first=true;
        for(const auto& name:{"P_01","lz"}){{EffectParticle particle(plan.templates.at(name),textures,random,counts);particle.Show(true);unsigned maximum=0;bool variation=false;out<<(first?"":",")<<"{\"name\":\""<<name<<"\",\"frames\":[";first=false;
            for(std::size_t i=0;i<deltas.size();++i){particle.Advance(deltas[i]);const auto snapshot=particle.Snapshot();maximum=std::max(maximum,static_cast<unsigned>(std::count_if(snapshot.begin(),snapshot.end(),[](const auto& p){return p.color[3]>0;})));for(const auto& p:snapshot)variation|=p.color[3]>0 && p.color[3]<255;if(i)out<<',';particle.WriteReport(out);}
            Check(maximum>0 && variation && particle.Capacity()==100 && particle.SourceBlend()==5 && particle.DestinationBlend()==6);particle.SetEmission(false);for(unsigned i=0;i<150;++i)particle.Advance(1./60);for(const auto& p:particle.Snapshot())Check(p.color[3]==0);
            out<<"],\"drained\":";particle.WriteReport(out);out<<'}';}Check(counts.instances==0);}
        out<<"],\"created\":"<<counts.created<<",\"random_calls\":"<<random.calls<<",\"original_sdk_random_equivalence\":false,\"chapter_gameplay_validated\":false}";Check(bool(out));
        CheckOriginalStrip(documents,textures,random,counts);
        Check(counts.instances==0);
        std::cout<<"original H_077 streams and Y_003 attached strip particle collection passed\n";return 0;
    }
    EffectTextures textures([](std::string_view path)->std::optional<std::vector<std::uint8_t>>{if(path.ends_with(".dds"))return {};return Png();});ParticleCounts counts;Random random;
    CheckPrerollBoundaries(textures);
    { // Real emitter, curve updates across frames, PTank packing and expiry.
        auto config=Fixture();
        for(auto& attribute:config.attributes){
            if(attribute.name=="Attr_Prt_ColorGradual")attribute.value=std::int32_t(1);
            if(attribute.name=="Attr_Prt_PrtLife")attribute.value=1.f;
        }
        config.attributes.insert(config.attributes.end(),{
            {"Attr_Prt_EndCol_Red",1,std::int32_t(255)},
            {"Attr_Prt_StartCol_Alpha",1,std::int32_t(255)},
            {"Attr_Prt_EndCol_Alpha",1,std::int32_t(255)},
            {"Attr_Prt_StartSize_x",2,2.f}, {"Attr_Prt_EndSize_x",2,6.f},
            {"Attr_Prt_StartSize_y",2,8.f}, {"Attr_Prt_EndSize_y",2,4.f},
            {"Attr_Prt_2DRotateGradual",1,std::int32_t(1)},
            {"Attr_Prt_Start2DRotate",2,2.f}, {"Attr_Prt_End2DRotate",2,6.f}});
        ParticleCounts curve_counts;
        Random curve_random;
        EffectParticle particle(config,textures,curve_random,curve_counts);
        for(unsigned pass=0;pass<2;++pass){
            particle.Show(true);
            particle.SetEmission(true);
            particle.Advance(.25);
            particle.SetEmission(false);
            const auto calls=curve_random.calls;
            // Verify the cached interleaving is observational and reused, then
            // compare every output component to the original six-corner formula.
            const auto owned=particle.Snapshot();
            const auto first=particle.SnapshotView();
            Check(first.size()==owned.size() && !first.empty());
            const auto* buffer=first.data();
            const auto second=particle.SnapshotView();
            Check(second.data()==buffer && second.size()==owned.size());
            for(std::size_t i=0;i<owned.size();++i)
                Check(second[i].position==owned[i].position && second[i].color==owned[i].color &&
                      second[i].size==owned[i].size && second[i].uv==owned[i].uv &&
                      second[i].rotation==owned[i].rotation);
            auto mesh=CreateParticleScene(particle);
            const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            UpdateParticleScene(mesh,particle,identity);
            Check(mesh.draws[0].count==owned.size()*6);
            const auto instances=BuildParticleInstances(particle,identity);
            Check(instances.size()==owned.size());
            constexpr unsigned corners[]{0,1,2,2,1,3};
            for(std::size_t i=0;i<owned.size();++i){
                const auto& p=owned[i];const float c=std::cos(p.rotation),s=-std::sin(p.rotation);
                for(unsigned j=0;j<6;++j){
                    const auto k=corners[j];const float x=((k&1)?0.5f:-0.5f)*p.size[0];
                    const float y=((k&2)?0.5f:-0.5f)*p.size[1];
                    const float rx=c*x-s*y,ry=s*x+c*y;
                    const auto& v=mesh.vertices[i*6+j];
                    const auto& sprite=instances[i];
                    Check(sprite.color==p.color && sprite.uv==p.uv);
                    for(unsigned axis=0;axis<3;++axis){
                        const float world=sprite.center[axis]+((k&1)?1.f:-1.f)*sprite.halfRight[axis]+
                            ((k&2)?1.f:-1.f)*sprite.halfUp[axis];
                        Check(std::abs(world-v.position[axis])<1e-4f);
                    }
                    Check(v.position[0]==p.position[0]+rx && v.position[1]==p.position[1]+ry &&
                          v.position[2]==p.position[2]);
                    Check(v.uv0[0]==p.uv[(k&1)?2:0] && v.uv0[1]==p.uv[(k&2)?1:3] &&
                          v.uv1[0]==0.f && v.uv1[1]==0.f);
                    for(unsigned a=0;a<4;++a)Check(v.color[a]==float(p.color[a])/255.f);
                }
            }
            Check(curve_random.calls==calls);
            const std::array<std::uint8_t,3> red{64,128,191};
            for(unsigned frame=0;frame<red.size();++frame){
                const auto vertices=particle.Snapshot();
                Check(vertices.size()==2);
                for(const auto& vertex:vertices){
                    Check(vertex.color[0]==red[frame] && vertex.color[3]>0);
                    Check((vertex.size==std::array<float,2>{3.f+frame,7.f-frame}));
                    Check(vertex.rotation==3.f+frame);
                }
                particle.Advance(.25);
            }
            const auto expired=particle.Snapshot();
            Check(expired.size()==2 && curve_random.calls==calls);
            for(const auto& vertex:expired)Check(vertex.color[3]==0);
            particle.Reset();
        }
    }
    { // Reading a snapshot is observational even when slots expire between reads.
        Random a_random,b_random; ParticleCounts a_counts,b_counts;
        EffectParticle a(Fixture(),textures,a_random,a_counts),b(Fixture(),textures,b_random,b_counts);
        a.Show(true);b.Show(true);
        for(double dt:{.1,.2,.3,.1}){a.Advance(dt);b.Advance(dt);(void)a.Snapshot();}
        const auto expected=a.Snapshot(),actual=b.Snapshot(),again=b.Snapshot();
        Check(expected.size()==actual.size() && actual.size()==again.size());
        for(std::size_t i=0;i<actual.size();++i){Check(expected[i].position==actual[i].position && expected[i].color==actual[i].color && expected[i].size==actual[i].size && expected[i].uv==actual[i].uv && expected[i].rotation==actual[i].rotation);Check(actual[i].position==again[i].position && actual[i].color==again[i].color && actual[i].size==again[i].size && actual[i].uv==again[i].uv && actual[i].rotation==again[i].rotation);}
        Check(a_random.calls==b_random.calls && a_random.seeds==b_random.seeds && a_random.time_reads==b_random.time_reads);
        // Retire/restart the same owners, exercising record-page invalidation
        // and rebuilding without assuming that slot tokens are reused.
        a.Reset();b.Reset();a.Show(true);b.Show(true);
        for(double dt:{.1,.1,.3,.1}){a.Advance(dt);b.Advance(dt);(void)a.Snapshot();}
        const auto restarted_a=a.Snapshot(),restarted_b=b.Snapshot();
        Check(restarted_a.size()==restarted_b.size());
        for(std::size_t i=0;i<restarted_a.size();++i)Check(restarted_a[i].position==restarted_b[i].position && restarted_a[i].color==restarted_b[i].color && restarted_a[i].size==restarted_b[i].size && restarted_a[i].uv==restarted_b[i].uv && restarted_a[i].rotation==restarted_b[i].rotation);
        Check(a_random.calls==b_random.calls && a_random.seeds==b_random.seeds && a_random.time_reads==b_random.time_reads);
    }
    {Random position_random;ParticleCounts position_counts;EffectParticle particle(Fixture(),textures,position_random,position_counts);particle.Show(true);
        Check(particle.TaskFacet(0x50000,"PositionTask")==0x50018);
        particle.SetPosition({1,2,3});Check(particle.Position()==std::array<float,3>{1,2,3});
        const auto before=particle.Transform();particle.SetPosition({0,2,0},true);
        Check(particle.Position()==std::array<float,3>{1,4,3} && particle.Transform()!=before);
        Reject([&]{particle.SetPosition({0,std::numeric_limits<float>::infinity(),0});});
    }
    {EffectParticle particle(Fixture(),textures,random,counts);Check(!particle.Visible());particle.Advance(.5);Check(particle.Snapshot().empty());particle.Show(true);Check(counts.instances==1 && random.seeds==1 && particle.SourceBlend()==5 && particle.DestinationBlend()==2);Check(particle.RotationTaskFacet(0x50000,"RotateTask")==0x50020);Check(particle.Rotation()==std::array<float,3>{10,20,0});const auto before_rotation=particle.Transform();particle.SetRotation({0,0,45});Check(particle.Transform()!=before_rotation);particle.SetRotation({0,0,-45},true);particle.Advance(.1);const auto initial=particle.Snapshot();Check(initial.size()==2 && initial[0].color[3]>0 && std::abs(initial[0].position[0]-10)<1e-5);
        const auto stream_bytes=HeapBytes(particle);Check(stream_bytes>0);particle.Advance(0);Check(HeapBytes(particle)==stream_bytes);const auto reused=particle.Snapshot();Check(reused.size()==initial.size() && reused[0].position==initial[0].position && reused[0].color==initial[0].color);
        const auto saved=particle.Snapshot();const auto calls=random.calls,seeds=random.seeds,time_reads=random.time_reads;
        std::ostringstream detailed,compact,after;particle.WriteReport(compact,false);particle.WriteReport(detailed);particle.WriteReport(after,false);
        Check(compact.str()==after.str() && random.seeds==seeds && random.time_reads==time_reads);
        Check(compact.str().find("\"particles\":[]")!=std::string::npos && compact.str().find("\"particles_omitted\":true")!=std::string::npos);
        Check(detailed.str().find("\"particles_omitted\"")==std::string::npos && detailed.str().size()>compact.str().size());
        Check(compact.str().find("\"emission_clock\"")==std::string::npos && compact.str().find("\"records\"")==std::string::npos);
        Check(detailed.str().find("\"record_stride\":92")!=std::string::npos && detailed.str().find("\"slot\":0,\"alive\":true")!=std::string::npos && detailed.str().find("\"velocity\":[")!=std::string::npos);
        const auto reported=particle.Snapshot();Check(random.calls==calls && saved.size()==reported.size());
        for(std::size_t i=0;i<saved.size();++i)Check(saved[i].position==reported[i].position && saved[i].color==reported[i].color && saved[i].size==reported[i].size && saved[i].uv==reported[i].uv && saved[i].rotation==reported[i].rotation);
        particle.Show(false);particle.Advance(2);Check(particle.Snapshot()[0].position==initial[0].position);particle.Show(true);particle.SetEmission(false);particle.Advance(.2);Check(particle.Snapshot()[0].position[1]>initial[0].position[1]);particle.Advance(.3);for(const auto& p:particle.Snapshot())Check(p.color[3]==0);
        particle.SetEmission(true);particle.Advance(1);particle.Advance(0);Reject([&]{particle.Advance(-1);});
        auto scene=CreateParticleScene(particle);const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};UpdateParticleScene(scene,particle,identity);Check(scene.vertices.size()==48 && scene.textures.size()==1);particle.Reset();Check(!particle.Visible());particle.SetEmissionTime(1,false);std::ostringstream decreasing;particle.WriteReport(decreasing);Check(decreasing.str().find("\"emission_rate\":8")!=std::string::npos);Reject([&]{particle.SetEmissionTime(0,false);});particle.Reset();particle.Show(true);particle.SetTimedMode(true);particle.Advance(.1);for(const auto& p:particle.Snapshot())Check(p.color[3]==0);
    }Check(counts.instances==0);
    {
        EffectParticle particle(Fixture(),textures,random,counts);
        Check(particle.RotationTaskFacet(1u,"MessageTask")==57u);
        EffectParticleMessageTarget messages(particle);
        struct Event {std::uint32_t owner;std::int32_t id;std::string text;};
        std::vector<Event> delivered;
        std::vector<std::uint32_t> id_owners;
        messages.BindMessages([&](std::uint32_t owner,std::string_view key,std::int32_t fallback){
            Check((owner==1u||owner==2u)&&key=="ID"&&fallback==-1);
            id_owners.push_back(owner);return std::int32_t(0x1234);
        },[&](std::uint32_t owner,std::int32_t id,std::string_view text){
            delivered.push_back({owner,id,std::string(text)});
        });
        Check(messages.TaskFacet(1,"MessageTask")==57u&&
              messages.TaskFacet(2,"MessageTask")==58u&&
              messages.TaskFacet(1,"PlayEffectTask")==0u);
        auto task=[](std::string text){
            BinaryXmlNode node;node.name="MessageTask";node.attributes={{"Attr_Class_Name",3,std::string("MessageTask")},
                {"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Wait_Time",2,0.f},
                {"Attr_Task_Expect_Time",2,0.f},{"Attr_Task_Message_What",3,std::move(text)}};return node;
        };
        EffectTaskBinding atk;atk.configuration=task("ATK");atk.target=&particle;atk.nested=&messages;
        EffectTaskBinding end;end.configuration=task("ENDACT");end.target=&particle;end.nested=&messages;
        EffectTasks tasks({std::move(atk),std::move(end)});
        for(unsigned i=0;i<8&&!tasks.Finished();++i)tasks.Advance(0.f);
        Check(tasks.Finished()&&id_owners==std::vector<std::uint32_t>{1u,2u}&&delivered.size()==2u&&
              delivered[0].owner==1u&&delivered[0].id==0x1234&&delivered[0].text=="ATK"&&
              delivered[1].owner==1u&&delivered[1].id==0x1234&&delivered[1].text=="ENDACT");
        std::ostringstream report;tasks.WriteReport(report);
        Check(report.str().find("\"deleted\":2")!=std::string::npos);
    }
    Check(counts.instances==0);
    {
        EffectObjectCounts objects;
        EffectPlayback playback([](std::string_view name){Check(name=="H_XS001");return MessagePlan();},textures,random,counts,objects);
        EffectPlayback::Handle expected{};std::vector<std::string> delivered;
        playback.BindMessageListener(&playback,[&](EffectPlayback::Handle handle,std::string_view text){
            Check(handle.id==expected.id&&handle.system==expected.system);delivered.emplace_back(text);
        });
        Check(playback.SupportIssue("H_XS001").empty());
        expected=playback.Create("H_XS001",1,false);Check(playback.Contains(expected));
        Check(playback.BeginWaiting(expected));
        for(unsigned i=0;i<16&&delivered.size()<2;++i)playback.Advance(0.f);
        Check(delivered==std::vector<std::string>{"ATK","ENDACT"});
        playback.Clear();Check(counts.instances==0&&objects.cylinders==0);
        playback.UnbindMessageListener(&playback);
    }
    Check(counts.instances==0);
    auto capacity_boundary=Fixture();for(auto& a:capacity_boundary.attributes){if(a.name=="Attr_Prt_MaxPrt")a.value=std::int32_t(1);if(a.name=="Attr_Prt_PrtEmit")a.value=std::int32_t(4);}
    {EffectParticle particle(capacity_boundary,textures,random,counts);particle.Show(true);particle.Advance(.1);Check(particle.Capacity()==1 && particle.Snapshot().size()==1);std::ostringstream report;particle.WriteReport(report,false);Check(report.str().find("\"slots\":1")!=std::string::npos);}
    Check(counts.instances==0);
    auto bad=Fixture();for(auto& a:bad.attributes)if(a.name=="Attr_Prt_MaxPrt")a.value=std::int32_t(5000);Reject([&]{EffectParticle particle(bad,textures,random,counts);});Check(counts.instances==0);
    auto collection=Fixture();collection.attributes.push_back({"Attr_Prt_Is_Billboard",1,std::int32_t(1)});collection.attributes.push_back({"Attr_Prt_Is_Point",1,std::int32_t(1)});collection.attributes.push_back({"Attr_Prt_Axis_FacePoint",1,std::int32_t(1)});
    {EffectParticle particle(collection,textures,random,counts);Check(particle.IsCollection() && particle.CollectionVisuals().empty());particle.Show(true);particle.Advance(.1);const auto visuals=particle.CollectionVisuals();Check(visuals.size()==2u && visuals[0]->CollectionColor()[3]>0u && visuals[0]->Mesh().vertices.size()==6u);particle.SetEmission(false);particle.Advance(.6);for(const auto* visual:particle.CollectionVisuals())Check(visual->CollectionColor()[3]==0u);particle.Reset();}
    Check(counts.instances==0);
    std::cout<<"original particle configuration, transform, emission/simulation, dead slots, scene conversion and rollback passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
