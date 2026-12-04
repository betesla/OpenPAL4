#include "diagnostics/comparison_device_faults.h"
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool value){if(!value)throw std::runtime_error("device fault input policy");}
}
int main()try{
    using namespace pal4;
    Check(!ComparisonDeviceFaultInputs(ComparisonDeviceFaultPlan::Parse(nullptr,false)).Enabled());
    for(const char* invalid:{"6,2,16","0,2,16","6,0,16","6,9,16","6,2,8","6,2,1000000","6,2","6,2,16,1","+6,2,16","6,2,x","4294967296,2,16"}){
        bool rejected{};try{(void)ComparisonDeviceFaultPlan::Parse(invalid,std::string_view(invalid)!="6,2,16");}catch(const std::invalid_argument&){rejected=true;}Check(rejected);
    }
    const auto plan=ComparisonDeviceFaultPlan::Parse("6,2,16",true);
    ComparisonDeviceFaultInputs inputs(plan);
    ComparisonFrameGate::Observation gate{};
    gate.phase=ComparisonFrameGate::Phase::running;gate.depth=1u;gate.checkpoint_allowed=true;gate.arm_calls=1u;
    gate.arm_source=ComparisonFrameGate::ArmSource::checkpoint;
    gate.completed=5u;
    auto wrong=gate;wrong.depth=2u;Check(!inputs.Apply(ComparisonDeviceStage::cooperative,0,wrong).selected);
    wrong=gate;wrong.phase=ComparisonFrameGate::Phase::held;Check(!inputs.Apply(ComparisonDeviceStage::cooperative,0,wrong).selected);
    wrong=gate;wrong.arm_source=ComparisonFrameGate::ArmSource::countdown;Check(!inputs.Apply(ComparisonDeviceStage::cooperative,0,wrong).selected);
    for(unsigned frame=1u;frame<=24u;++frame){
        gate.completed=frame-1u;
        for(const auto stage:{ComparisonDeviceStage::cooperative,ComparisonDeviceStage::presentation}){
            const auto sample=inputs.Apply(stage,0,gate);
            const bool wanted=(stage==ComparisonDeviceStage::cooperative && (frame==6u || frame==7u || frame==8u || frame==17u)) ||
                              (stage==ComparisonDeviceStage::presentation && frame==16u);
            Check(sample.selected==wanted && sample.applied==wanted);
            if(wanted){
                Check(std::bit_cast<std::uint32_t>(sample.supplied)==((frame==8u || frame==17u)?0x88760869u:0x88760868u));
                Check(!inputs.Apply(stage,0,gate).selected);
            }else Check(sample.supplied==0);
        }
    }
    ComparisonDeviceFaultInputs refusal(plan);gate.completed=5u;
    const auto real=std::bit_cast<std::int32_t>(0x88760827u);
    auto sample=refusal.Apply(ComparisonDeviceStage::cooperative,real,gate);
    Check(sample.selected && !sample.applied && sample.supplied==real);
    Check(!refusal.Apply(ComparisonDeviceStage::cooperative,0,gate).selected);
    std::cout<<"PASS: device plan validation, gate boundaries, exact five inputs, no replay and real-failure refusal\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
