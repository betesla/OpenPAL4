#pragma once
#include "core/scene/scene.h"
#include <stdexcept>

namespace pal4::graphics {
// Included after rw.h (upstream headers have no include guards). Borrow a frozen
// numeric matrix for one draw and restore the material's effect and operands.
// The first animated use may allocate the library-owned MatFX storage. Returning
// to NOTHING retains that storage until material destruction, as its API does.
class SkinUvScope final {
public:
    SkinUvScope(rw::Material& material,const portable::DrawAppearance* appearance):material_(material){
        if(!appearance || appearance->preserve_native_uv)return;
        const auto& uv=appearance->uv[0];
        effect_=rw::MatFX::getEffects(&material);
        if(uv==portable::kIdentityUv && effect_==rw::MatFX::NOTHING)return;
        if(effect_!=rw::MatFX::NOTHING && effect_!=rw::MatFX::UVTRANSFORM){
            if(uv!=portable::kIdentityUv)throw std::logic_error("actor UV cannot replace an unsupported material effect");
            return;
        }
        matrix_.setIdentity();matrix_.right={uv[0],uv[1],0};matrix_.up={uv[2],uv[3],0};matrix_.pos={uv[4],uv[5],0};
        matrix_.update();
        if(effect_==rw::MatFX::UVTRANSFORM)rw::MatFX::get(&material)->getUVTransformMatrices(&base_,&dual_);
        else rw::MatFX::setEffects(&material,rw::MatFX::UVTRANSFORM);
        rw::MatFX::get(&material)->setUVTransformMatrices(&matrix_,nullptr);bound_=true;
    }
    ~SkinUvScope(){if(bound_){
        if(effect_==rw::MatFX::UVTRANSFORM)rw::MatFX::get(&material_)->setUVTransformMatrices(base_,dual_);
        else rw::MatFX::setEffects(&material_,effect_);
    }}
    SkinUvScope(const SkinUvScope&)=delete;
    SkinUvScope& operator=(const SkinUvScope&)=delete;
private:
    rw::Material& material_;rw::uint32 effect_{};rw::Matrix* base_{};rw::Matrix* dual_{};rw::Matrix matrix_{};bool bound_{};
};
}
