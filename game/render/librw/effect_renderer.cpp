#include "render/librw/librw_effect_renderer.h"
#include "pal4_pipeline.h"
#include "texture_resource.h"
#include "render_state_scope.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#ifndef PAL4_EFFECT_VALIDATED_COLOR_FASTPATH
#define PAL4_EFFECT_VALIDATED_COLOR_FASTPATH 0
#endif

namespace pal4::graphics {
namespace {
void Check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
template<class T> struct Destroy {void operator()(T* p)const{if(p)p->destroy();}};
template<class T> using Owner=std::unique_ptr<T,Destroy<T>>;
rw::uint32 Blend(portable::EffectBlendFactor factor){
    using F=portable::EffectBlendFactor;
    switch(factor){
    case F::zero:return rw::BLENDZERO;case F::one:return rw::BLENDONE;
    case F::source_color:return rw::BLENDSRCCOLOR;case F::inverse_source_color:return rw::BLENDINVSRCCOLOR;
    case F::source_alpha:return rw::BLENDSRCALPHA;case F::inverse_source_alpha:return rw::BLENDINVSRCALPHA;
    case F::destination_color:return rw::BLENDDESTCOLOR;case F::inverse_destination_color:return rw::BLENDINVDESTCOLOR;
    case F::destination_alpha:return rw::BLENDDESTALPHA;case F::inverse_destination_alpha:return rw::BLENDINVDESTALPHA;
    }
    throw std::runtime_error("librw effect: invalid blend factor");
}
rw::uint8 Color(float value){
    Check(std::isfinite(value)&&value>=0&&value<=1,"librw effect: invalid prelight color");
    const auto byte=static_cast<rw::uint8>(std::lround(value*255));
    Check(float(byte)/255.f==value,"librw effect: prelight is not original RGBA8");
    return byte;
}
rw::uint8 ValidatedColor(float value){
#if PAL4_EFFECT_VALIDATED_COLOR_FASTPATH
    // The complete preflight established exact original RGBA8 values.
    return static_cast<rw::uint8>(value*255.f+0.5f);
#else
    return Color(value);
#endif
}
class Effect final:public portable::EffectRenderer {
    Pal4Pipeline pipeline_;
    std::vector<Owner<rw::Texture>> textures_;
    std::vector<rw::gl3::Im3DVertex> stream_;
public:
    void Build(std::span<const portable::Texture> textures) override {
        std::vector<Owner<rw::Texture>> next;
        for(const auto& source:textures)next.emplace_back(CreateTexture(source));
        textures_.swap(next);
    }
    std::uint32_t Render(std::span<const portable::Vertex> vertices,std::span<const portable::Draw> draws,
                         const std::array<float,16>& model,const portable::EffectRenderState& options,
                         std::span<const portable::DrawAppearance> appearance) override {
        rw::uint32 source{},destination{};unsigned cull{};
        {
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::effect_validate);
        Check(rw::engine->currentCamera!=nullptr,"librw effect: active camera required");
        Check(appearance.empty()||appearance.size()==draws.size(),"librw effect: appearance count mismatch");
        source=Blend(options.source);destination=Blend(options.destination);
        cull=static_cast<unsigned>(options.cull);
        Check(cull>=1&&cull<=3,"librw effect: invalid cull mode");
        for(float value:model)Check(std::isfinite(value),"librw effect: nonfinite model");
        Check(model[3]==0&&model[7]==0&&model[11]==0&&model[15]==1,"librw effect: non-affine model");
        // Reject all malformed input before the first draw or state mutation.
        for(std::size_t i=0;i<draws.size();++i){
            const auto& draw=draws[i];
            Check(draw.first<=vertices.size() && draw.count<=vertices.size()-draw.first && draw.count%3==0 &&
                  draw.count<=static_cast<std::uint32_t>(std::numeric_limits<rw::int32>::max()),"librw effect: invalid triangle range");
            Check(draw.lightmap==-1,"librw effect: Im3D does not supply lightmap coordinates");
            Check(draw.diffuse>=-1&&(draw.diffuse<0||static_cast<std::size_t>(draw.diffuse)<textures_.size()),"librw effect: texture index out of range");
            for(float value:draw.color)Check(std::isfinite(value),"librw effect: invalid material color");
            if(!appearance.empty()){
                for(float value:appearance[i].color)Check(std::isfinite(value),"librw effect: invalid appearance color");
                for(const auto& uv:appearance[i].uv)for(float value:uv)Check(std::isfinite(value),"librw effect: invalid UV transform");
            }
            for(std::size_t v=draw.first;v<static_cast<std::size_t>(draw.first)+draw.count;++v){
                for(float value:vertices[v].position)Check(std::isfinite(value),"librw effect: invalid vertex");
                for(float value:vertices[v].uv0)Check(std::isfinite(value),"librw effect: invalid texture coordinate");
                for(float value:vertices[v].color)(void)Color(value);
            }
        }
        }
        rw::Matrix transform{};transform.right={model[0],model[1],model[2]};transform.up={model[4],model[5],model[6]};
        transform.at={model[8],model[9],model[10]};transform.pos={model[12],model[13],model[14]};
        RenderStateScope restore;
        AdditiveEquation equation;
        rw::SetRenderState(rw::ZTESTENABLE,options.depth_test);rw::SetRenderState(rw::ZWRITEENABLE,options.depth_write);
        rw::SetRenderState(rw::CULLMODE,cull);rw::SetRenderState(rw::SRCBLEND,source);rw::SetRenderState(rw::DESTBLEND,destination);
        rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::GSALPHATEST,0);
        std::uint32_t triangles{};
        for(std::size_t i=0;i<draws.size();++i){
            const auto& draw=draws[i];if(!draw.count||(!appearance.empty()&&!appearance[i].visible))continue;
            {
            portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::effect_convert);
            stream_.resize(draw.count);
            for(std::size_t v=0;v<draw.count;++v){
                const auto& input=vertices[draw.first+v];auto& output=stream_[v];
                output.position={input.position[0],input.position[1],input.position[2]};output.normal={0,0,0};
                output.setColor(ValidatedColor(input.color[0]),ValidatedColor(input.color[1]),ValidatedColor(input.color[2]),ValidatedColor(input.color[3]));
                output.u=input.uv0[0];output.v=input.uv0[1];
            }
            }
            Pal4MaterialState state;state.blend=options.blend;state.alpha_cutoff=0;
            state.particle_look=options.particle_look;
            if(draw.diffuse>=0)state.diffuse=textures_[draw.diffuse].get();
            std::copy_n(draw.color,4,state.color.begin());
            if(!appearance.empty()){state.color=appearance[i].color;state.uv=appearance[i].uv;}
            pipeline_.RenderImmediate(stream_,transform,state);triangles+=draw.count/3;
        }
        return triangles;
    }
};
}
std::unique_ptr<portable::EffectRenderer> CreateLibrwEffectRenderer(){return std::make_unique<Effect>();}
}
