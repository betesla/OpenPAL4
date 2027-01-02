#include "core/effects/effect_tasks.h"
#include "core/effects/effect_cylinder.h"
#include "core/resources/package.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("effect task scheduling contract failed");}
template<class F> void Reject(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}Check(failed);}
struct Target final:EffectVisualTarget {
    bool visible{};std::array<float,3> scale{1,1,1};std::array<std::uint8_t,4> color{251,238,0,254};unsigned shows{},hides{};
    void Show(bool v) override{visible=v;if(v)++shows;else ++hides;}
    std::array<float,3> Scale() const override{return scale;}
    void SetScale(std::array<float,3> v,bool additive) override{for(unsigned i=0;i<3;++i)scale[i]=v[i]+(additive?scale[i]:0);}
    std::array<std::uint8_t,4> Color() const override{return color;}
    void SetColor(std::array<std::uint8_t,4> v) override{color=v;}
    void SetColorMode(std::uint8_t) override{}
};
struct Revolution final:EffectRevolutionTarget {
    bool inherit_current{},locked_look_at{true};unsigned camera_queries{},camera_reads{},updates{};
    std::array<float,3> camera_target{7,8,9},last_origin{};
    std::array<float,6> last_motion{};
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override{
        Check(owner==0x60100u&&(task=="RevoluteTask"||task=="StartCameraTask"));
        return task=="RevoluteTask"?0x7010u:0x7020u;
    }
    bool CameraInheritsCurrent(std::uint32_t facet)override{Check(facet==0x7020u);++camera_queries;return inherit_current;}
    bool CameraHasLockedLookAt(std::uint32_t facet)override{Check(facet==0x7020u);++camera_queries;return locked_look_at;}
    void ReadCameraTarget(std::uint32_t facet,std::array<float,3>& value)override{Check(facet==0x7020u);++camera_reads;value=camera_target;}
    void ApplyRevolution(std::uint32_t facet,const std::array<float,3>& origin,const std::array<float,6>& motion)override{
        Check(facet==0x7010u);++updates;last_origin=origin;last_motion=motion;
    }
};
struct WobblePosition final:EffectPositionTarget {
    std::array<float,3> position{};unsigned updates{};bool relative{};
    std::array<float,3> Position()const override{return position;}
    void SetPosition(std::array<float,3> v,bool add)override{position=v;relative=add;++updates;}
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view name)const override{Check(owner==0x40100u && name=="PositionTask");return 0x40110u;}
};
struct FacingPosition final:EffectPositionTarget {
    std::array<float,3> position{},face{},rotation{};unsigned face_calls{},rotation_calls{},activations{},control_writes{};std::uint8_t control{7};
    std::array<float,3> Position()const override{return position;}
    void SetPosition(std::array<float,3> v,bool relative)override{for(unsigned i=0;i<3u;++i)position[i]=v[i]+(relative?position[i]:0.f);}
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view name)const override{Check(owner==0x40100u);if(name=="PositionTask")return owner+20u;if(name=="MoveToTargetTask")return owner+56u;if(name=="LocalModelTask")return owner+60u;return 0u;}
    void SetFaceTarget(const std::array<float,3>& v)override{face=v;++face_calls;}
    void SetFaceRotation(const std::array<float,3>& v)override{rotation=v;++rotation_calls;}
    void ActivateFace()override{++activations;}
    std::uint8_t ControlEnabled()const override{return control;}
    void SetControlEnabled(std::uint8_t value)override{control=value;++control_writes;}
};
BinaryXmlNode Config(std::string name,int mode,float wait,float duration){BinaryXmlNode n;n.name=name;n.attributes={{"Attr_Class_Name",3,name},{"Attr_Task_Wait_Mode",1,std::int32_t(mode)},{"Attr_Task_Wait_Time",2,wait},{"Attr_Task_Expect_Time",2,duration}};return n;}
BinaryXmlNode RevoluteConfig(){
    auto n=Config("RevoluteTask",2,0,.5f);
    n.attributes.insert(n.attributes.end(),{{"Attr_Task_Revolute_OriginPos_x",2,1.f},
        {"Attr_Task_Revolute_OriginPos_y",2,2.f},{"Attr_Task_Revolute_OriginPos_z",2,3.f},
        {"Attr_Task_Revolute_Angle_z",2,90.f},{"Attr_Task_Revolute_Camera_Target",1,std::int32_t(1)},
        {"Attr_Task_Revolute_Correct_Result",1,std::int32_t(1)}});
    return n;
}
void SlowMotionUsesCameraFacetAndRestoresOnlyOnSecondTask(){
    struct Camera final:EffectCameraTaskTarget {
        std::array<float,3> Position()const override{return {};}
        std::array<float,3> Rotation()const override{return {};}
        void SetPosition(std::array<float,3>,bool)override{}
        void SetRotation(std::array<float,3>,bool)override{}
        std::uint32_t TaskFacet(std::uint32_t owner,std::string_view)const override{return owner+40;}
        void StartCamera()override{} void StopCamera()override{} void SetLockedLookAt(bool)override{}
        bool HasSourceFrameParent()const override{return false;} void DetachSourceFrame()override{}
    } camera;
    struct Message final:EffectNestedTarget {
        std::uint8_t Capabilities()const noexcept override{return static_cast<std::uint8_t>(EffectNestedCapability::Message);}
        std::uint32_t TaskFacet(std::uint32_t,std::string_view name)const override{Check(name=="MessageTask");return 0x444u;}
        void PlayEffect(std::uint32_t,std::uint8_t)override{} float RemainingEffectTime(std::uint32_t)override{return 0;}
        void StopEffect(std::uint32_t)override{}
        std::int32_t ReadConfiguredId(std::uint32_t,std::string_view key,std::int32_t fallback)override{Check(key=="ID"&&fallback==-1);return 17;}
    } message;
    std::vector<float> values;
    auto make=[&](float wait,float value){EffectTaskBinding b;b.configuration=Config("SlowMotionTask",2,wait,0);
        b.configuration.attributes.push_back({"Attr_Task_SlowMotion_ScaleTime",2,value});
        b.camera=&camera;b.nested=&message;b.slow_motion=[&](std::int32_t id,float scale){Check(id==17);values.push_back(scale);};return b;};
    EffectTasks tasks({make(.1f,.3f),make(.4f,1.f)});
    for(unsigned i=0;i<30 && !tasks.Finished();++i)tasks.Advance(.05f);
    Check(tasks.Finished() && values==std::vector<float>{.3f,1.f});
    values.clear();{EffectTasks interrupted({make(0.f,.3f)});interrupted.Advance(.05f);interrupted.Stop();}
    Check(values==std::vector<float>{.3f});
}
void RevoluteTaskUsesSharedConstructionCameraAndCorrection(){
    Revolution target;EffectTaskBinding binding;binding.configuration=RevoluteConfig();binding.revolution=&target;
    EffectTasks tasks({binding});
    for(unsigned i=0;i<10&&!tasks.Finished();++i)tasks.Advance(.1f);
    Check(tasks.Finished()&&target.camera_queries==2&&target.camera_reads==1&&target.updates>=2);
    Check(target.last_origin==target.camera_target&&
          std::all_of(target.last_motion.begin(),target.last_motion.end(),[](float v){return std::isfinite(v);}));
    std::ostringstream report;tasks.WriteReport(report);
    Check(report.str().find("\"name\":\"RevoluteTask\"")!=std::string::npos&&
          report.str().find("\"deleted\":1")!=std::string::npos);

    Revolution inherited;inherited.inherit_current=true;EffectTaskBinding inherited_binding;
    inherited_binding.configuration=RevoluteConfig();inherited_binding.revolution=&inherited;
    EffectTasks inherited_camera({inherited_binding});inherited_camera.Advance(.1f);inherited_camera.Advance(.1f);
    Check(inherited.camera_queries==1&&inherited.camera_reads==0&&inherited.updates==1);

    EffectTaskBinding missing;missing.configuration=RevoluteConfig();
    Reject([&]{EffectTasks unavailable({missing});});
}
void WobbleUsesPositionFacetAndClock(){
    WobblePosition target;auto config=Config("WobbleTask",2,0,.25f);
    config.attributes.push_back({"Attr_Task_Wobble_Range",2,3.f});
    config.attributes.push_back({"Attr_Task_Wobble_Fps",2,2.f});
    EffectTaskBinding binding;binding.configuration=config;binding.position=&target;
    unsigned calls{};EffectTasks tasks({binding},{},true,{},[&]{++calls;return 250u;});
    for(unsigned i=0;i<10u && !tasks.Finished();++i)tasks.Advance(.1f);
    Check(tasks.Finished() && target.updates>0u && target.relative && calls==target.updates);
    Check(std::fabs(target.position[1]-std::sin(.5f)*3.f)<.00001f && target.position[0]==0.f && target.position[2]==0.f);
    EffectTaskBinding missing;missing.configuration=config;Reject([&]{EffectTasks unavailable({missing});});
}
void PositionUsesActualFaceAndControlFacets(){
    FacingPosition target;auto config=Config("PositionTask",2,0,.2f);
    config.attributes.insert(config.attributes.end(),{{"Attr_Task_Position_Result",1,std::int32_t(1)},
        {"Attr_Task_Position_Face_Target",1,std::int32_t(1)},{"Attr_Task_Position_x",2,10.f},
        {"Attr_Task_Position_Pos_Bias_x",2,1.f},{"Attr_Task_Position_Pos_Bias_y",2,2.f},{"Attr_Task_Position_Pos_Bias_z",2,3.f},
        {"Attr_Task_Position_Rot_Fixed_x",2,20.f},{"Attr_Task_Position_Rot_Bias_x",2,4.f},
        {"Attr_Task_Position_Rot_Bias_y",2,5.f},{"Attr_Task_Position_Rot_Bias_z",2,6.f}});
    std::vector<std::array<float,2>> ranges;EffectTaskBinding binding;binding.configuration=config;binding.position=&target;
    EffectTasks tasks({binding},{},true,[&](float low,float high){ranges.push_back({low,high});return static_cast<double>(low);});
    Check(ranges==std::vector<std::array<float,2>>{{-1,1},{-2,2},{-3,3},{-4,4},{-5,5},{-6,6}});
    for(unsigned i=0;i<10u && !tasks.Finished();++i)tasks.Advance(.1f);
    Check(tasks.Finished() && target.face_calls==1u && target.rotation_calls==1u && target.activations==1u);
    Check(target.face==std::array<float,3>{9,-2,-3} && target.rotation==std::array<float,3>{16,-5,-6});
    Check(target.position==target.face && target.control==7u && target.control_writes==2u);
}
std::vector<EffectTaskBinding> CylinderBindings(const EffectPlan& p,EffectCylinder& cylinder){
    Check(p.task_ids.size()==p.task_parameters.size());std::vector<EffectTaskBinding> b;
    for(std::size_t i=0;i<p.task_ids.size();++i)if(p.task_ids[i]==2)b.push_back({p.task_parameters[i],&cylinder});
    Check(b.size()==4);return b;
}
}
int main(int argc,char** argv){try{
    if(argc==3){
        std::ifstream stream(argv[1],std::ios::binary);PackageReader package(stream);auto reader=[&](std::string_view member){return package.Read(member);};
        EffectDocuments documents(reader);EffectTextures textures(reader);EffectObjectCounts counts;
        const auto document=documents.Load("H_077");const auto plan=ReadEffectPlan(*document);
        EffectCylinder cylinder(plan.templates.at("yzt3"),textures,counts);EffectTasks tasks(CylinderBindings(plan,cylinder));
        std::ofstream out(argv[2]);out<<"{\"projection\":\"H_077/yzt3 only\",\"frames\":[";
        bool first=true;unsigned frames=0;float max_x=0;bool partial_alpha=false;
        while(!tasks.Finished() && frames<180){tasks.Advance(1.f/60);cylinder.Advance(1./60);++frames;max_x=std::max(max_x,cylinder.Scale()[0]);const auto alpha=cylinder.Color()[3];partial_alpha|=alpha>0 && alpha<254;
            if(!first)out<<',';
            first=false;out<<"{\"frame\":"<<frames<<",\"object\":";cylinder.WriteReport(out);out<<",\"scheduler\":";tasks.WriteReport(out);out<<'}';}
        out<<"],\"final\":";tasks.WriteReport(out);out<<",\"chapter_gameplay_validated\":false}";
        Check(bool(out) && tasks.Finished() && !cylinder.Visible() && cylinder.Color()[3]==0 && max_x>10 && partial_alpha && counts.created==1);
        std::cout<<"original H_077 cylinder four tasks completed in "<<frames<<" frames\n";return 0;
    }
    Target target;auto show=Config("ShowobjTask",2,0,0);auto color=Config("ChangeColorTask",2,.1f,.2f);
    color.attributes.push_back({"Attr_Task_ChangeColor_Alpha",1,std::int32_t(1)});auto hide=Config("HideobjTask",1,0,0);
    EffectTasks tasks({{show,&target},{color,&target},{hide,&target}});
    Check(!tasks.Finished() && !target.visible);tasks.Advance(.05f);Check(target.visible && target.shows==1 && target.color[3]==254);
    tasks.Advance(.05f);Check(target.visible && target.color[3]==254);tasks.Advance(.05f);Check(target.visible && target.color[3]<254 && target.color[3]>0);
    for(int i=0;i<20 && !tasks.Finished();++i)tasks.Advance(.05f);
    Check(tasks.Finished() && !target.visible && target.hides==1 && target.color==std::array<std::uint8_t,4>{251,238,0,0});
    std::ostringstream report;tasks.WriteReport(report);Check(report.str().find("\"deleted\":3")!=std::string::npos);
    auto scale=Config("ScaleTask",2,0,.2f);scale.attributes.insert(scale.attributes.end(),{{"Attr_Task_Scale_Result",1,std::int32_t(1)},{"Attr_Task_Scale_x",2,2.f},{"Attr_Task_Scale_y",2,3.f},{"Attr_Task_Scale_z",2,4.f}});
    {
        // Repeated nested dialogs must run the same wait/scale/color phases
        // whether the scheduler owns or borrows the immutable XML.
        const std::array plan{show,scale,color,hide};
        EffectTaskReport final;
        std::string expected;
        for(unsigned run=0;run<3;++run){
            Target a,b;
            std::vector<EffectTaskBinding> owned,borrowed;
            for(unsigned repeat=0;repeat<8;++repeat)for(const auto& node:plan){
                owned.push_back({node,&a});
                borrowed.push_back({{},&b});
                borrowed.back().plan_node=&node;
            }
            EffectTasks original(std::move(owned)),nested(std::move(borrowed));
            for(unsigned step=0;step<400;++step){
                original.Advance(.05f);nested.Advance(.05f);
                std::ostringstream left,right;
                original.WriteReport(left);nested.WriteReport(right);
                Check(left.str()==right.str() && a.visible==b.visible && a.color==b.color &&
                      a.scale==b.scale && a.shows==b.shows && a.hides==b.hides);
                if((run<2 && step==run) || (run==2 && nested.Finished())){
                    expected=left.str();nested.CaptureReport(final);
                }
                if(nested.Finished())break;
            }
            Check(original.Finished() && nested.Finished());
            std::ostringstream archived;
            final.WriteReport(archived);
            Check(archived.str()==expected && final.finished==(run==2));
        }
        std::ostringstream after;
        final.WriteReport(after);
        Check(!expected.empty() && after.str()==expected && final.entries.size()==32);
    }
    {EffectTasks scaling({{scale,&target}});for(int i=0;i<20 && !scaling.Finished();++i)scaling.Advance(.05f);Check(scaling.Finished() && target.scale==std::array<float,3>{2,3,4});}
    Reject([&]{EffectTasks bad({{Config("UnknownTask",2,0,0),&target}});});Reject([&]{EffectTasks bad({{show,nullptr}});});
    Reject([&]{tasks.Advance(-1);});{EffectTasks stopped({{Config("ShowobjTask",2,0,-1),&target}});stopped.Advance(.1f);Check(!stopped.Finished());stopped.Stop();Check(stopped.Finished());}
    // 后一任务继承前一任务的等待/预期时间，而非自己的XML值。
    auto inherited=scale;inherited.attributes.push_back({"Attr_Inherit_Pre_Task",1,std::int32_t(1)});
    EffectTasks inheritance({{Config("ShowobjTask",2,.3f,.7f),&target},{inherited,&target}});
    std::ostringstream inheritance_report;inheritance.WriteReport(inheritance_report);Check(inheritance_report.str().find("\"expect_time\":0.699999988")!=std::string::npos);
    SlowMotionUsesCameraFacetAndRestoresOnlyOnSecondTask();
    RevoluteTaskUsesSharedConstructionCameraAndCorrection();
    WobbleUsesPositionFacetAndClock();
    PositionUsesActualFaceAndControlFacets();
    std::cout<<"original Dialog initialization/GOM phases, visual facets, timing inheritance and cleanup passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
