#include "core/scene/world_manager_stage_events.h"

namespace pal4 {

void WorldManagerStageEvents::JoinWrapper(
    const std::uint32_t manager, const std::uint32_t event_args,
    IWorldManagerStageEventRuntime& runtime) {
    Join(manager, event_args, runtime);
}

void WorldManagerStageEvents::Join(
    const std::uint32_t manager, const std::uint32_t event_args,
    IWorldManagerStageEventRuntime& runtime) {
    JoinScene(manager+116u,event_args,runtime);
}

void WorldManagerStageEvents::JoinScene(
    const std::uint32_t scene,const std::uint32_t event_args,
    IWorldManagerStageEventRuntime& runtime) {
    struct Services {
        std::uint32_t scene,event;IWorldManagerStageEventRuntime& runtime;
        std::uint32_t EventActor(){return runtime.DialogData(event);}
        std::uint32_t Model(std::uint32_t actor){return runtime.ReadWord(actor+808u);}
        void Activate(std::uint32_t child){runtime.ActivateActor(child,runtime.ReadWord(scene+16u),scene+212u);}
    } services{scene,event_args,runtime};
    JoinResolved(services);
}

void WorldManagerStageEvents::LeaveWrapper(
    const std::uint32_t manager, const std::uint32_t event_args,
    IWorldManagerStageEventRuntime& runtime) {
    Leave(manager, event_args, runtime);
}

void WorldManagerStageEvents::Leave(
    const std::uint32_t manager, const std::uint32_t event_args,
    IWorldManagerStageEventRuntime& runtime) {
    (void)manager;
    struct Services {
        std::uint32_t event;IWorldManagerStageEventRuntime& runtime;
        std::uint32_t EventActor(){return runtime.DialogData(event);}
        std::uint32_t Model(std::uint32_t actor){return runtime.ReadWord(actor+808u);}
        void Position(std::uint32_t child,const std::array<std::uint32_t,3>& position,std::uint32_t mode){runtime.LeaveActor(child,position,mode);}
    } services{event_args,runtime};
    LeaveResolved(services);
}

}  // namespace pal4
