// Private to atomic_raster.cpp. Keep Vulkan handles device-owned: a pending
// request, including when the device is re-created, contains only CPU data.
#include "material.h"
#include "forward.h"
#include "../scene_inspector.h"
#include <stdexcept>
#include <utility>

namespace pal4::vkmods {
namespace {
struct MaterialRequest {
    std::string slot;
    std::shared_ptr<const Program> program;
    Parameters values{};
    std::string origins;
};
struct Selection {
    MaterialRequest current,candidate;
    MaterialStatus status;
};
thread_local Selection selection;
struct Defaults {
    std::shared_ptr<const Program> current,candidate;
    ForwardStatus status;
};
thread_local Defaults defaults;
void RequireBoundary(){
    if(portable::SceneViewActive())throw std::logic_error("render.material: change during view family");
}
}
MaterialStatus GetMaterialStatus(){return selection.status;}
ForwardStatus GetDefaultForwardStatus(){return defaults.status;}
void SetDefaultForward(std::shared_ptr<const Program> program){
    RequireBoundary();
    auto& s=defaults;
    s.candidate.reset();
    if(program){
        if(program->origins.empty() || program->key.empty() ||
           !program->plan.temporaries.empty() || program->plan.order!=Schedule(LegacyForward()).order)
            throw std::invalid_argument("render.forward: expected complete base program");
        ValidateAtomic(program->words);
        s.candidate=std::move(program);
        ++s.status.requests;
    }else{
        s.current.reset();
        s.status.origin.clear();
        s.status.key.clear();
        s.status.generation=++s.status.requests;
    }
    s.status.error.clear();
}
std::uint64_t StageMaterial(std::string slot,std::shared_ptr<const Program> program,Parameters values){
    RequireBoundary();
    auto& s=selection;
    s.candidate={};
    s.status.pending=false;
    if(!program || slot.empty() || program->key.empty())throw std::invalid_argument("render.material: missing slot or program");
    if(!program->plan.temporaries.empty() || program->plan.order!=Schedule(LegacyForward()).order)
        throw std::invalid_argument("render.material: unsupported graph for atomic forward");
    PackFlags(false,values);
    ValidateAtomic(program->words);
    std::string origins;
    for(const auto& uri:program->origins){
        if(!origins.empty())origins+=" -> ";
        origins+=uri;
    }
    s.candidate={std::move(slot),std::move(program),values,std::move(origins)};
    s.status.pending=true;
    s.status.error.clear();
    return ++s.status.requested;
}
std::uint64_t UpdateMaterial(Parameters values){
    RequireBoundary();
    auto& s=selection;
    PackFlags(false,values);
    if(s.status.pending){
        s.candidate.values=values;
        return ++s.status.requested;
    }
    if(!s.current.program)throw std::logic_error("render.material: no active material");
    s.current.values=values;
    s.status.hits=0;
    s.status.error.clear();
    return s.status.generation=++s.status.requested;
}
std::uint64_t UndoMaterial(){
    RequireBoundary();
    auto& s=selection;
    s.current={};
    s.candidate={};
    s.status.slot.clear();
    s.status.key.clear();
    s.status.pending=false;
    s.status.error.clear();
    s.status.hits=0;
    return s.status.generation=++s.status.requested;
}
} // namespace pal4::vkmods
