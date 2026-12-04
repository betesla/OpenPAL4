#pragma once
#include "diagnostics/comparison_frame_gate.h"
#include <array>
#include <bit>
#include <charconv>
namespace pal4 {
enum class ComparisonDeviceStage { cooperative,presentation };
struct ComparisonDeviceFaultPlan {
    std::uint32_t first_loss{},loss_count{},present_loss{};
    static ComparisonDeviceFaultPlan Parse(const char* text,bool checkpoint_gate){
        if(!text || !*text)return {};
        if(!checkpoint_gate)throw std::invalid_argument("device faults require an explicit fixed-clock checkpoint gate");
        std::string_view value(text);std::array<std::uint32_t,3> fields{};
        for(unsigned i=0;i<3u;++i){
            const auto separator=value.find(',');
            const auto part=value.substr(0,separator);
            const auto result=std::from_chars(part.data(),part.data()+part.size(),fields[i]);
            if(part.empty() || result.ec!=std::errc{} || result.ptr!=part.data()+part.size() ||
               (i<2u && separator==value.npos) || (i==2u && separator!=value.npos))
                throw std::invalid_argument("device fault plan must be first_loss,loss_count,present_loss");
            if(separator!=value.npos)value.remove_prefix(separator+1u);
        }
        if(!fields[0] || fields[0]>1000000u || !fields[1] || fields[1]>8u ||
           fields[2]<=fields[0]+fields[1] || fields[2]>=1000000u)
            throw std::invalid_argument("device fault plan ranges or recovery ordering differ");
        return {fields[0],fields[1],fields[2]};
    }
};
class ComparisonDeviceFaultInputs final {
public:
    struct Sample {bool selected{},applied{};std::uint32_t ordinal{};std::uint64_t frame{};std::int32_t supplied{};};
    explicit ComparisonDeviceFaultInputs(ComparisonDeviceFaultPlan plan):plan_(plan){}
    bool Enabled()const noexcept{return plan_.first_loss!=0u;}
    Sample Apply(ComparisonDeviceStage stage,std::int32_t actual,const ComparisonFrameGate::Observation& gate){
        Sample result{};result.supplied=actual;
        if(!Enabled() || gate.phase!=ComparisonFrameGate::Phase::running || gate.depth!=1u ||
           gate.arm_source!=ComparisonFrameGate::ArmSource::checkpoint || !gate.checkpoint_allowed ||
           gate.arm_pending || gate.arm_calls!=1u || gate.arm_period)return result;
        const auto frame=gate.completed+1u;std::uint32_t index{},status{};
        if(stage==ComparisonDeviceStage::cooperative && frame>=plan_.first_loss && frame<plan_.first_loss+plan_.loss_count){
            index=static_cast<std::uint32_t>(frame-plan_.first_loss);status=0x88760868u;
        }else if(stage==ComparisonDeviceStage::cooperative && frame==plan_.first_loss+plan_.loss_count){
            index=plan_.loss_count;status=0x88760869u;
        }else if(stage==ComparisonDeviceStage::presentation && frame==plan_.present_loss){
            index=plan_.loss_count+1u;status=0x88760868u;
        }else if(stage==ComparisonDeviceStage::cooperative && frame==plan_.present_loss+1u){
            index=plan_.loss_count+2u;status=0x88760869u;
        }else return result;
        if(consumed_.at(index))return result;
        consumed_[index]=true;result.selected=true;result.frame=frame;result.ordinal=index;
        // A real failure is evidence, never something to replace with a planned input.
        if(actual==0){result.applied=true;result.supplied=std::bit_cast<std::int32_t>(status);}
        return result;
    }
private:
    ComparisonDeviceFaultPlan plan_;
    std::array<bool,11> consumed_{};
};
}
