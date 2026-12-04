#include "core/session/tree_shadow_pass.h"

#include "render/librw/q01_material_lighting.h"
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_dff_source.h"
#include "core/scene/scene_world_renderer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
using Vec3=std::array<float,3>;
using Matrix=std::array<float,16>;
constexpr float kDirectionRefreshDot=.994521895f; // Six degrees.
constexpr std::size_t kMaxActiveCasters=32;

Matrix Identity(){Matrix m{};m[0]=m[5]=m[10]=m[15]=1;return m;}
Vec3 Normalize(Vec3 v){
    const auto length=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(!std::isfinite(length)||length<1e-5f)throw std::invalid_argument("tree shadow direction is empty");
    for(auto& value:v)value/=length;
    return v;
}
float Dot(Vec3 a,Vec3 b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
bool TreeTexture(std::string_view name){
    std::string normalized(name);
    for(auto& value:normalized)if(value>='A'&&value<='Z')value=static_cast<char>(value-'A'+'a');
    if(normalized.size()>=4 && normalized.substr(normalized.size()-4)==".dds")normalized.resize(normalized.size()-4);
    if(normalized.starts_with("cao"))return false;
    return graphics::ClassifyQ01Material(normalized)==graphics::SceneMaterialKind::foliage;
}
Actor StaticMaskActor(const Scene& source,std::span<const std::size_t> drawIndices){
    if(drawIndices.empty())throw std::invalid_argument("empty tree shadow caster geometry");
    Actor actor;actor.frames.push_back({-1,Identity()});actor.palettes.push_back({0,Identity()});
    actor.mesh.saturation={1,1,1};actor.mesh.brightness=0;
    actor.mesh.minimum.fill(std::numeric_limits<float>::infinity());
    actor.mesh.maximum.fill(-std::numeric_limits<float>::infinity());
    std::vector<std::int32_t> textureRemap(source.textures.size(),-1);
    auto& bindings=actor.render_bindings.emplace();
    bindings.atomics.push_back({0,0});bindings.geometry_flags.push_back(0x02u|0x04u|0x08u|0x40u);
    bindings.geometry_materials.emplace_back();
    bindings.material_surface_properties.emplace();
    for(const auto sourceIndex:drawIndices){
        const auto& sourceDraw=source.draws.at(sourceIndex);
        if(sourceDraw.first>source.vertices.size()||sourceDraw.count>source.vertices.size()-sourceDraw.first)
            throw std::invalid_argument("tree shadow draw exceeds source vertices");
        Draw draw=sourceDraw;draw.first=static_cast<std::uint32_t>(actor.mesh.vertices.size());
        draw.lightmap=-1;draw.uv_animations={};draw.color[0]=draw.color[1]=draw.color[2]=1;
        if(sourceDraw.diffuse>=0){
            const auto sourceTexture=static_cast<std::size_t>(sourceDraw.diffuse);
            if(sourceTexture>=source.textures.size())throw std::invalid_argument("tree shadow diffuse texture is invalid");
            auto& mapped=textureRemap[sourceTexture];
            if(mapped<0){mapped=static_cast<std::int32_t>(actor.mesh.textures.size());actor.mesh.textures.push_back(source.textures[sourceTexture]);}
            draw.diffuse=mapped;
        }
        const auto material=static_cast<std::uint32_t>(bindings.materials.size());
        bindings.materials.push_back({255,255,255,255});
        bindings.geometry_materials[0].push_back(material);
        bindings.material_surface_properties->push_back({1,0,1});
        bindings.draws.push_back({0,material});
        for(std::size_t i=sourceDraw.first;i<static_cast<std::size_t>(sourceDraw.first)+sourceDraw.count;++i){
            auto vertex=source.vertices[i];vertex.color[0]=vertex.color[1]=vertex.color[2]=1;
            for(unsigned axis=0;axis<3;++axis){actor.mesh.minimum[axis]=std::min(actor.mesh.minimum[axis],vertex.position[axis]);actor.mesh.maximum[axis]=std::max(actor.mesh.maximum[axis],vertex.position[axis]);}
            actor.mesh.vertices.push_back(vertex);
            actor.influences.push_back({{0,0,0,0},{1,0,0,0}});
        }
        actor.mesh.draws.push_back(draw);
    }
    Vec3 center{};for(unsigned axis=0;axis<3;++axis)center[axis]=(actor.mesh.minimum[axis]+actor.mesh.maximum[axis])*.5f;
    float radiusSquared{};for(const auto& vertex:actor.mesh.vertices){
        const float x=vertex.position[0]-center[0],y=vertex.position[1]-center[1],z=vertex.position[2]-center[2];
        radiusSquared=std::max(radiusSquared,x*x+y*y+z*z);
    }
    const auto radius=std::sqrt(radiusSquared);
    if(!std::isfinite(radius)||radius<.01f)throw std::invalid_argument("tree shadow caster has no spatial extent");
    actor.atomic_spheres.push_back({0,{center[0],center[1],center[2],radius}});
    return actor;
}
std::vector<std::string> EnvironmentTextureNames(const Scene& scene){
    std::vector<std::string> names(scene.textures.size());
    if(!scene.dff_source)return names;
    for(const auto& item:scene.dff_source->textures)if(item.texture<names.size())names[item.texture]=item.name;
    return names;
}
}

struct ChapterTreeShadowPass::Impl {
    struct Caster {
        Actor source;
        std::unique_ptr<ChapterCharacterShadowPass> pass;
        Vec3 center{};
        std::uint32_t triangles{};
        bool pending{true};
        bool active{};
    };
    RenderBackend& backend;
    std::vector<Caster> casters;
    ChapterTreeShadowStats stats;
    Vec3 direction{};
    float strength{.55f};
    bool haveDirection{},enabled{true};
    std::vector<Matrix> bindFrames{Identity()};
    Matrix identity{Identity()};

    explicit Impl(RenderBackend& owner,const ArenaResources& arena):backend(owner){
        const auto add=[&](const Scene& source,const std::vector<std::size_t>& draws,bool environment){
            if(draws.empty())return;
            Caster caster;caster.source=StaticMaskActor(source,draws);caster.triangles=0;
            for(unsigned axis=0;axis<3;++axis)caster.center[axis]=(caster.source.mesh.minimum[axis]+caster.source.mesh.maximum[axis])*.5f;
            for(auto draw:draws)caster.triangles+=source.draws.at(draw).count/3;
            stats.source_triangles+=caster.triangles;
            if(environment)++stats.environment_atomic_casters;else ++stats.bsp_sector_casters;
            casters.push_back(std::move(caster));
        };

        // Environment DFFs retain their original Atomic/material mapping. One
        // caster contains the complete material set of each foliage Atomic.
        for(const auto& layer:arena.environment){
            if(layer.kind!="clip"&&layer.kind!="clipNA"&&layer.kind!="trans")continue;
            if(!layer.mesh.dff_source||layer.mesh.dff_source->draws.size()!=layer.mesh.draws.size())continue;
            const auto names=EnvironmentTextureNames(layer.mesh);
            std::vector<std::vector<std::size_t>> atomics(layer.mesh.dff_source->atomic_count);
            for(std::size_t draw=0;draw<layer.mesh.draws.size();++draw)
                atomics.at(layer.mesh.dff_source->draws[draw].atomic).push_back(draw);
            for(const auto& atomic:atomics){
                const bool foliage=std::any_of(atomic.begin(),atomic.end(),[&](auto draw){
                    const auto diffuse=layer.mesh.draws[draw].diffuse;
                    return diffuse>=0&&static_cast<std::size_t>(diffuse)<names.size()&&TreeTexture(names[diffuse]);
                });
                if(foliage)add(layer.mesh,atomic,true);
            }
        }

        // BSP foliage has no Atomic boundary. Keep each sector's foliage
        // material draws together so its mask remains spatially local.
        if(arena.world.bsp_source){
            const auto& names=arena.world.bsp_source->texture_names;
            for(const auto& sector:arena.world.bsp_source->sectors){
                std::vector<std::size_t> draws;
                for(std::size_t draw=sector.firstDraw;draw<static_cast<std::size_t>(sector.firstDraw)+sector.drawCount;++draw){
                    if(draw>=arena.world.draws.size())throw std::invalid_argument("tree shadow BSP draw range is invalid");
                    const auto diffuse=arena.world.draws[draw].diffuse;
                    if(diffuse>=0&&static_cast<std::size_t>(diffuse)<names.size()&&TreeTexture(names[diffuse]))draws.push_back(draw);
                }
                add(arena.world,draws,false);
            }
        }
        stats.pending_masks=static_cast<std::uint32_t>(casters.size());
    }

    void Update(Vec3 sun,float nextStrength,unsigned budget,Vec3 focus){
        if(!backend.device().resourceChangesAllowed())throw std::logic_error("tree shadows must refresh while the device is idle");
        for(float value:sun)if(!std::isfinite(value))throw std::invalid_argument("tree shadow direction is nonfinite");
        for(float value:focus)if(!std::isfinite(value))throw std::invalid_argument("tree shadow focus is nonfinite");
        if(!std::isfinite(nextStrength)||nextStrength<0||nextStrength>1)throw std::invalid_argument("tree shadow strength is outside [0,1]");
        sun=Normalize(sun);
        std::vector<std::size_t> nearest(casters.size());
        for(std::size_t i=0;i<nearest.size();++i)nearest[i]=i;
        const auto distanceSquared=[&](std::size_t index){
            float result{};for(unsigned axis=0;axis<3;++axis){const auto delta=casters[index].center[axis]-focus[axis];result+=delta*delta;}return result;
        };
        const auto activeCount=std::min(kMaxActiveCasters,nearest.size());
        if(activeCount<nearest.size()){
            std::partial_sort(nearest.begin(),nearest.begin()+activeCount,nearest.end(),[&](auto a,auto b){return distanceSquared(a)<distanceSquared(b);});
            nearest.resize(activeCount);
        }
        std::vector<bool> selected(casters.size());for(auto index:nearest)selected[index]=true;
        for(std::size_t i=0;i<casters.size();++i){
            auto& caster=casters[i];
            if(caster.active&&!selected[i]){caster.pass.reset();caster.pending=true;}
            if(!caster.active&&selected[i])caster.pending=true;
            caster.active=selected[i];
        }
        stats.active_casters=static_cast<std::uint32_t>(activeCount);
        const bool directionChanged=!haveDirection||Dot(direction,sun)<kDirectionRefreshDot;
        if(directionChanged){direction=sun;haveDirection=true;for(auto& caster:casters)caster.pending=true;}
        strength=nextStrength;
        for(auto& caster:casters)if(caster.pass&&caster.pass->Ready())caster.pass->SetProjectionStrength(strength);
        budget=std::min<unsigned>(budget,static_cast<unsigned>(casters.size()));
        for(auto index:nearest){auto& caster=casters[index];
            if(!budget)break;
            if(!caster.pending)continue;
            if(!caster.pass)caster.pass=std::make_unique<ChapterCharacterShadowPass>(backend,caster.source,true);
            caster.pass->Update(bindFrames,identity,direction,strength);
            caster.pending=false;--budget;++stats.mask_updates;
        }
        stats.ready_masks=0;stats.pending_masks=0;
        for(const auto& caster:casters)if(caster.active){if(caster.pass&&caster.pass->Ready())++stats.ready_masks;if(caster.pending)++stats.pending_masks;}
    }

    ShadowProjectionStats Draw(const SceneWorldRenderer& world){
        ShadowProjectionStats total;
        if(!enabled)return total;
        for(const auto& caster:casters)if(caster.active&&caster.pass&&caster.pass->Ready()){
            const auto drawn=caster.pass->Draw([&world](const auto& box,const auto& visit){world.QueryShadowGround(box,visit);});
            total.triangles+=drawn.triangles;total.batches+=drawn.batches;total.vertices+=drawn.vertices;
        }
        stats.projected_triangles=total.triangles;return total;
    }
};

ChapterTreeShadowPass::ChapterTreeShadowPass(RenderBackend& backend,const ArenaResources& arena)
    :impl_(std::make_unique<Impl>(backend,arena)){}
ChapterTreeShadowPass::~ChapterTreeShadowPass()=default;
void ChapterTreeShadowPass::SetEnabled(bool enabled){impl_->enabled=enabled;}
bool ChapterTreeShadowPass::Enabled()const{return impl_->enabled;}
void ChapterTreeShadowPass::Update(const std::array<float,3>& sun_direction,float strength,unsigned refreshBudget,const std::array<float,3>& focus){impl_->Update(sun_direction,strength,refreshBudget,focus);}
ShadowProjectionStats ChapterTreeShadowPass::Draw(const SceneWorldRenderer& world){return impl_->Draw(world);}
void ChapterTreeShadowPass::Invalidate(){
    for(auto& caster:impl_->casters){caster.pass.reset();caster.pending=true;}
    impl_->stats.ready_masks=0;impl_->stats.pending_masks=impl_->stats.active_casters;
}
bool ChapterTreeShadowPass::HasLiveResources()const{
    return std::any_of(impl_->casters.begin(),impl_->casters.end(),[](const auto& caster){return bool(caster.pass);});
}
ChapterTreeShadowStats ChapterTreeShadowPass::Stats()const{return impl_->stats;}
} // namespace pal4::portable
