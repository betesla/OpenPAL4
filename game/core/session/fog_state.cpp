#include "core/session/fog_state.h"
#include "core/effects/render_device.h"
#include "core/scene/world_fog_state.h"
#include <stdexcept>
namespace pal4::portable {
namespace {
class Sink final:public IWorldFogStateSink {
    RenderDevice& device_;RenderFogRuntimeState state_;bool changed_{};
public:
    explicit Sink(RenderDevice& device):device_(device){}
    bool Available()override{state_=device_.sceneFogState();return true;}
    void Set(WorldFogParameter parameter,std::uint32_t value)override{
        switch(parameter){
        case WorldFogParameter::enabled:state_.enabled=value!=0;break;
        case WorldFogParameter::table_mode:
            switch(value){
            case 0:state_.mode=RenderFogMode::constant;state_.parameters[3]=0;break;
            case 1:state_.mode=RenderFogMode::exponential;break;
            case 2:state_.mode=RenderFogMode::exponential_squared;break;
            case 3:state_.mode=RenderFogMode::linear;break;
            default:throw std::logic_error("original scene fog mode unsupported");
            }break;
        case WorldFogParameter::vertex_mode:
        case WorldFogParameter::range_based:
            if(value)throw std::logic_error("original scene fog requires vertex/range fog disabled");
            break;
        case WorldFogParameter::color:
            state_.color={std::uint8_t(value>>16),std::uint8_t(value>>8),std::uint8_t(value),std::uint8_t(value>>24)};break;
        case WorldFogParameter::start:state_.parameters[0]=value;break;
        case WorldFogParameter::end:state_.parameters[1]=value;break;
        case WorldFogParameter::density:state_.parameters[2]=value;break;
        }
        changed_=true;
    }
    void Commit(){
        // Original writes have no intervening draw. Validate/publish the complete
        // state together so a valid final range may cross a degenerate interim
        // start/end value without partially changing a failed device request.
        if(changed_){std::string error;if(!device_.setSceneFogState(state_,error))throw std::runtime_error(error);}
    }
};
}
void ApplyChapterFog(const std::optional<FogConfigState>& fog,RenderDevice& device){if(fog){Sink sink(device);WorldFogStatePolicy::Apply(*fog,sink);sink.Commit();}}
void ClearChapterFog(const std::optional<FogConfigState>& fog,RenderDevice& device){if(fog){Sink sink(device);WorldFogStatePolicy::Clear(*fog,sink);sink.Commit();}}
}
