#include "core/effects/effect_system_process.h"
#include "core/effects/effect_system_registry.h"
namespace pal4::portable {
namespace {
struct ProcessRegistry {
    EffectSystemRegistry registry;
    ProcessRegistry(){registry.Start();}
    ~ProcessRegistry(){registry.Stop();}
};
}
std::shared_ptr<EffectSystemRegistry> AcquireProcessEffectSystemRegistry(){
    static const auto process=std::make_shared<ProcessRegistry>();
    return {process,&process->registry};
}
}
