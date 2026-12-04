#include "core/session/fog_state.h"
#include "core/effects/render_device.h"
#include <bit>
#include <iostream>
#include <stdexcept>
namespace {
using namespace pal4::portable;
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
template<class F>void Reject(F&& f){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"unsupported fog operation accepted");}
// Unit-test state transport only. Real rendering/resource acceptance is in the
// SDL/Android original-CPK owner probes, not simulated by this test device.
struct Device final:RenderDevice {
    RenderFogRuntimeState state;mutable unsigned reads{};unsigned writes{};bool fail{};
    RenderFogRuntimeState sceneFogState()const override{++reads;return state;}
    bool setSceneFogState(const RenderFogRuntimeState& next,std::string& error)override{++writes;if(fail){error="fog transport sentinel";return false;}state=next;return true;}
    bool setRenderTarget(RenderTexture*,std::string&)override{throw std::logic_error("unexpected target");}
    bool downsampleTexture(RenderTexture&,RenderTexture&,std::string&)override{throw std::logic_error("unexpected downsample");}
    bool filterTexture(RenderTexture&,RenderTexture&,std::uint32_t,std::string&)override{throw std::logic_error("unexpected filter");}
    bool renderShadowMask(RenderTexture&,ActorRenderer&,const RenderCamera&,std::string&)override{throw std::logic_error("unexpected shadow");}
    bool setCamera(const RenderCamera&,std::string&)override{throw std::logic_error("unexpected camera");}
    bool classifySphere(const std::array<float,4>&,SphereVisibility&,std::string&)override{throw std::logic_error("unexpected sphere");}
    bool setAmbientLight(const std::array<float,4>&,std::string&)override{throw std::logic_error("unexpected light");}
    bool beginFrame(const std::array<std::uint8_t,4>&,std::string&)override{throw std::logic_error("unexpected begin");}
    bool resumeAfterExternalDraw(std::string&)override{throw std::logic_error("unexpected resume");}
    bool captureRgba(std::vector<std::uint8_t>&,std::string&)override{throw std::logic_error("unexpected capture");}
    bool endFrame(std::string&)override{throw std::logic_error("unexpected end");}
    bool present(std::string&)override{throw std::logic_error("unexpected present");}
    const RenderDeviceInfo& info()const override{throw std::logic_error("unexpected info");}
};
}
int main()try{
    Device device;pal4::FogConfigState config;
    ApplyChapterFog({},device);ClearChapterFog({},device);ApplyChapterFog(config,device);ClearChapterFog(config,device);
    Check(device.reads==0&&device.writes==0,"absent/inactive fog accessed device");
    config.active=1;config.enabled=1;config.word8=3;config.word4=0x7f204080;config.float12=1;config.float16=2;
    device.state.mode=RenderFogMode::linear;const auto before=device.state;
    ApplyChapterFog(config,device);
    Check(device.reads==1&&device.writes==1&&device.state.enabled,"fog was not committed once");
    Check(device.state.parameters[0]==std::bit_cast<std::uint32_t>(1.f)&&device.state.parameters[1]==std::bit_cast<std::uint32_t>(2.f),"valid final range was lost while crossing previous end");
    Check(device.state.color==std::array<std::uint8_t,4>{32,64,128,127},"ARGB source color packed incorrectly");
    const auto applied=device.state;config.enabled=0;ApplyChapterFog(config,device);auto expected=applied;expected.enabled=false;
    Check(device.state==expected,"disabled record changed more than enable");
    ClearChapterFog(config,device);expected.mode=RenderFogMode::constant;expected.parameters[3]=0;
    Check(device.state==expected,"original clear did not preserve untouched parameters");
    config.enabled=1;config.word8=4;const auto writes=device.writes;const auto preserved=device.state;
    Reject([&]{ApplyChapterFog(config,device);});Check(device.writes==writes&&device.state==preserved,"unsupported mode partially published state");
    config.word8=3;device.fail=true;Reject([&]{ApplyChapterFog(config,device);});Check(device.state==preserved,"failed state transport committed locally");
    Check(before.parameters[1]==std::bit_cast<std::uint32_t>(config.float12),"test did not cross the original end value");
    std::cout<<"fog transport gates, atomic range/color publication and failure preservation passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
