#include "core/scene/game_world_render_state.h"
#include "core/scene/world_fog_state.h"
#include "core/base/fog_config.h"
#include <bit>

namespace pal4 {
namespace {
using Parameter=WorldFogParameter;
struct MemorySettings {
    std::uint32_t address;IGameWorldRenderStateRuntime& runtime;
    auto Active(){return runtime.ReadByte(address);}
    auto Enabled(){return runtime.ReadByte(address+1);}
    auto Mode(){return runtime.ReadWord(address+8);}
    auto Color(){return runtime.ReadWord(address+4);}
    auto Start(){return runtime.ReadWord(address+12);}
    auto End(){return runtime.ReadWord(address+16);}
    auto Density(){return runtime.ReadWord(address+20);}
};
struct NumericSettings {
    const FogConfigState& state;
    auto Active(){return state.active;}auto Enabled(){return state.enabled;}
    auto Mode(){return state.word8;}auto Color(){return state.word4;}
    auto Start(){return std::bit_cast<std::uint32_t>(state.float12);}
    auto End(){return std::bit_cast<std::uint32_t>(state.float16);}
    auto Density(){return std::bit_cast<std::uint32_t>(state.float20);}
};
struct OriginalSink final:IWorldFogStateSink {
    IGameWorldRenderStateRuntime& runtime;std::uint32_t device{};
    explicit OriginalSink(IGameWorldRenderStateRuntime& r):runtime(r){}
    bool Available()override{device=runtime.GetD3DDevice();return device!=0;}
    void Set(Parameter parameter,std::uint32_t value)override{
        constexpr std::uint32_t native[]{28,35,140,48,34,36,37,38};
        runtime.SetRenderState(device,native[static_cast<unsigned>(parameter)],value);
    }
};
template<class Settings>void ApplySettings(Settings settings,IWorldFogStateSink& sink){
    if(settings.Active()==0||!sink.Available())return;
    if(settings.Enabled()==0){sink.Set(Parameter::enabled,0);return;}
    sink.Set(Parameter::table_mode,settings.Mode());
    sink.Set(Parameter::vertex_mode,0);sink.Set(Parameter::range_based,0);
    sink.Set(Parameter::color,settings.Color());sink.Set(Parameter::enabled,1);
    // The original reads mode twice, including after the state writes.
    if(settings.Mode()==3){sink.Set(Parameter::start,settings.Start());sink.Set(Parameter::end,settings.End());}
    else sink.Set(Parameter::density,settings.Density());
}
template<class Settings>void ClearSettings(Settings settings,IWorldFogStateSink& sink){
    if(settings.Active()==0||!sink.Available())return;
    sink.Set(Parameter::enabled,0);sink.Set(Parameter::table_mode,0);
    sink.Set(Parameter::vertex_mode,0);sink.Set(Parameter::range_based,0);
}
}
void GameWorldRenderState::Apply(std::uint32_t world,IGameWorldRenderStateRuntime& runtime){
    const auto settings=runtime.ReadWord(world+0x1f8u);if(!settings)return;
    OriginalSink sink(runtime);ApplySettings(MemorySettings{settings,runtime},sink);
}
void GameWorldRenderState::Clear(std::uint32_t world,IGameWorldRenderStateRuntime& runtime){
    const auto settings=runtime.ReadWord(world+0x1f8u);if(!settings)return;
    OriginalSink sink(runtime);ClearSettings(MemorySettings{settings,runtime},sink);
}
void WorldFogStatePolicy::Apply(const FogConfigState& settings,IWorldFogStateSink& sink){ApplySettings(NumericSettings{settings},sink);}
void WorldFogStatePolicy::Clear(const FogConfigState& settings,IWorldFogStateSink& sink){ClearSettings(NumericSettings{settings},sink);}
}
