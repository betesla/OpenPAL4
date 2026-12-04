#include "render/librw/librw_scene_renderer.h"
#include "render/librw/librw_actor_renderer.h"
#include "pal4_pipeline.h"
#include "texture_resource.h"
#include "render_state_scope.h"
#include "actor_sector_membership.h"
#ifndef PAL4_WORLD_ACTOR_SECTOR_INDEX
#define PAL4_WORLD_ACTOR_SECTOR_INDEX 0
#endif
#include "native_scene_resource.h"
#include "sector_tree.h"
#include "actor_state_codec.h"
#include "world_state_codec.h"
#include "bsp_diffuse_uv_upload.h"
#include "bsp_normal_upload.h"
#include "render/librw/scene_material_lighting.h"
#include "render/librw/scene_normal_maps.h"
#include "core/scene/scene_dff_source.h"
#include "core/scene/rw_box_compat.h"

#include "core/scene/scene.h"
#include "core/effects/scene_render_queue.h"
#include "core/base/frame_profile.h"
#include "core/effects/render_profile_detail.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>
#include <set>
#include <map>

#ifndef PAL4_REUSE_SCENE_OPTIONS
#define PAL4_REUSE_SCENE_OPTIONS 0
#endif

namespace pal4::graphics {
namespace profile=portable::profile;
namespace {

void WorldMetricAdd(unsigned kind,double value){
    static constexpr const char* names[]{"detail.world.options", "detail.world.static_submit", "detail.world.actor_submit"};
    struct Slots {std::uint64_t frame{};std::array<unsigned,3> indices{};};
    static thread_local Slots slots;
    if(slots.frame!=profile::current.id){slots.frame=profile::current.id;slots.indices.fill(512);}
    auto& index=slots.indices[kind];
    if(index==512){
        if(profile::current.count==profile::current.events.size()){++profile::current.dropped;return;}
        index=profile::current.count++;auto& event=profile::current.events[index];
        const std::string_view name(names[kind]);name.copy(event.name.data(),name.size());event.name[name.size()]=0;
        event.start_ms=profile::Now()-profile::current.start_ms;event.depth=0;
    }
    profile::current.events[index].duration_ms+=value;
}

template<class T> struct Destroy {
    void operator()(T* object) const { if (object) object->destroy(); }
};
template<class T> using Owner = std::unique_ptr<T, Destroy<T>>;

template<class T> T* Require(T* object, const char* message) {
    if (!object) throw std::runtime_error(message);
    return object;
}

rw::uint8 Channel(float value) {
    return static_cast<rw::uint8>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}
rw::RGBA Color(const float* color) {
    return {Channel(color[0]), Channel(color[1]), Channel(color[2]), Channel(color[3])};
}

bool HasCutoutCoverage(const portable::Texture& texture){
    if(!texture.alpha)return false;
    std::size_t clear{},solid{},samples{};
    const auto stride=std::max<std::size_t>(1,texture.rgba.size()/4/4096)*4;
    for(std::size_t i=3;i<texture.rgba.size();i+=stride){
        const auto alpha=texture.rgba[i];
        clear+=alpha<=32;solid+=alpha>=208;++samples;
    }
    // Treat textures with clear and solid regions as coverage materials, not
    // as opaque solids or nearly-uniform translucent surfaces.
    return clear*20>=samples && solid*20>=samples && (clear+solid)*2>=samples;
}

BspDiffuseUvUpload Validate(const portable::Scene& scene) {
    BspDiffuseUvUpload uv(scene);
    for (const auto& draw : scene.draws) {
        if (draw.first > scene.vertices.size() ||
            draw.count > scene.vertices.size() - draw.first || draw.count % 3 != 0)
            throw std::runtime_error("librw bridge: invalid triangle-list draw range");
        for (auto index : {draw.diffuse, draw.lightmap})
            if (index < -1 || (index >= 0 && static_cast<std::size_t>(index) >= scene.textures.size()))
                throw std::runtime_error("librw bridge: texture index outside scene");
        for (float channel : draw.color)
            if (!std::isfinite(channel)) throw std::runtime_error("librw bridge: non-finite draw color");
    }
    for (const auto& vertex : scene.vertices) {
        for (float value : vertex.position)
            if (!std::isfinite(value)) throw std::runtime_error("librw bridge: non-finite position");
        // UV0 is checked by BspDiffuseUvUpload, including the narrow original
        // BSP sentinel compatibility path. Other numeric gates stay strict.
        for (float value : vertex.uv1)
            if (!std::isfinite(value)) throw std::runtime_error("librw bridge: non-finite lightmap UV");
        for (float value : vertex.color)
            if (!std::isfinite(value)) throw std::runtime_error("librw bridge: non-finite vertex color");
    }
    for (const auto& texture : scene.textures) {
        // Image uses signed stride and dimensions; reject before multiplication.
        constexpr auto limit = static_cast<std::size_t>(std::numeric_limits<rw::int32>::max());
        if (!texture.width || !texture.height || texture.width > limit / 4 ||
            texture.height > limit / (static_cast<std::size_t>(texture.width) * 4) ||
            texture.rgba.size() != static_cast<std::size_t>(texture.width) * texture.height * 4)
            throw std::runtime_error("librw bridge: invalid RGBA texture dimensions or storage");
    }
    for(float value:scene.saturation)if(!std::isfinite(value))throw std::runtime_error("librw bridge: non-finite lightmap saturation");
    if(!std::isfinite(scene.brightness))throw std::runtime_error("librw bridge: non-finite lightmap brightness");
    for(const auto& center:scene.atomic_centers)for(float value:center)
        if(!std::isfinite(value))throw std::runtime_error("librw bridge: non-finite atomic center");
    return uv;
}


struct Batch {
    rw::World* world{};
    Owner<rw::Material> material;
    Owner<rw::Geometry> geometry;
    Owner<rw::Frame> frame;
    Owner<rw::Atomic> atomic;
    std::size_t draw{};
    ~Batch() {
        if (atomic && atomic->world) world->removeAtomic(atomic.get());
        atomic.reset();
        frame.reset();
        geometry.reset();
        material.reset();
    }
};



} // namespace

struct LibrwSceneRenderer::Impl {
    Impl(rw::World& owner, std::shared_ptr<Pal4Pipeline> effect) : world(owner), pipeline(std::move(effect)) {
        if (!pipeline) throw std::invalid_argument("librw scene requires a material pipeline");
    }
    rw::World& world;
    portable::SceneRenderStats stats;
    portable::Scene metadata;
    std::vector<bool> vertex_alpha;
    std::vector<bool> cutout_coverage;
    std::vector<std::string> texture_names;
    std::vector<std::array<float,2>> wind_v;
    std::vector<bool> constant_bsp_uv;
    std::shared_ptr<Pal4Pipeline> pipeline;
    // Destruction runs in reverse order: batches before shared textures.
    std::vector<Owner<rw::Texture>> textures;
    std::vector<std::unique_ptr<Batch>> batches;
    std::vector<std::vector<Batch*>> drawBatches;
    std::unique_ptr<NativeSceneResource> native;
};

LibrwSceneRenderer::LibrwSceneRenderer(rw::World& world) : LibrwSceneRenderer(world, std::make_shared<Pal4Pipeline>()) {}
LibrwSceneRenderer::LibrwSceneRenderer(rw::World& world, std::shared_ptr<Pal4Pipeline> pipeline)
    : impl_(std::make_shared<Impl>(world, std::move(pipeline))) {}
LibrwSceneRenderer::LibrwSceneRenderer(std::shared_ptr<Impl> resource):impl_(std::move(resource)){}
LibrwSceneRenderer::~LibrwSceneRenderer() = default;
std::vector<rw::Frame*> LibrwSceneRenderer::RuntimeFrames()const{
    if(impl_->native)return impl_->native->RuntimeFrames();
    std::vector<rw::Frame*> frames;for(const auto& batch:impl_->batches)frames.push_back(batch->frame.get());return frames;
}
std::vector<rw::Atomic*> LibrwSceneRenderer::RuntimeAtomics()const{
    if(impl_->native)return impl_->native->RuntimeAtomics();
    std::vector<rw::Atomic*> atomics;for(const auto& batch:impl_->batches)atomics.push_back(batch->atomic.get());return atomics;
}
portable::RenderSceneFrameState LibrwSceneRenderer::RuntimeFrameIdentity()const{
    portable::RenderSceneFrameState state;
    if(impl_->metadata.dff_source)state.original_dff=impl_->metadata.dff_source->bytes;
    else if(impl_->metadata.bsp_source)state.world_layout=world_state::Layout(*impl_->metadata.bsp_source);
    else throw std::logic_error("global Frame checkpoint requires original scene sources");
    return state;
}

void LibrwSceneRenderer::Build(const portable::Scene& scene) {
    const auto uv_upload=Validate(scene);
    auto next = std::make_shared<Impl>(impl_->world, impl_->pipeline);
    next->metadata.bsp_source=scene.bsp_source;
    next->metadata.dff_source=scene.dff_source;
    next->metadata.draws=scene.draws;
    next->constant_bsp_uv=uv_upload.Draws();
    next->drawBatches.resize(scene.draws.size());
    next->metadata.atomic_centers=scene.atomic_centers;
    if(next->metadata.atomic_centers.size()!=scene.draws.size()){
        next->metadata.atomic_centers.clear();
        for(const auto& draw:scene.draws){
            const auto* p=draw.count?scene.vertices[draw.first].position:scene.minimum.data();
            next->metadata.atomic_centers.push_back({p[0],p[1],p[2]});
        }
    }
    for(const auto& draw:scene.draws){
        bool alpha{};
        for(std::size_t i=draw.first;i<static_cast<std::size_t>(draw.first)+draw.count;++i)alpha=alpha||scene.vertices[i].color[3]<1.f;
        next->vertex_alpha.push_back(alpha);
    }
    next->metadata.saturation=scene.saturation;
    next->metadata.brightness=scene.brightness;
    next->metadata.textures.resize(scene.textures.size());
    for(std::size_t i=0;i<scene.textures.size();++i)next->metadata.textures[i].alpha=scene.textures[i].alpha;
    next->stats.source_draws = scene.draws.size();
    next->texture_names.resize(scene.textures.size());
    if(scene.bsp_source&&!scene.bsp_source->texture_names.empty()){
        if(scene.bsp_source->texture_names.size()!=scene.textures.size())throw std::runtime_error("BSP texture names differ from scene textures");
        next->texture_names=scene.bsp_source->texture_names;
    }
    if(scene.dff_source)for(const auto& texture:scene.dff_source->textures)next->texture_names.at(texture.texture)=texture.name;
    if(scene.dff_source){
        next->wind_v.resize(scene.draws.size());
        for(std::size_t d=0;d<scene.draws.size();++d){
            const auto& draw=scene.draws[d];
            if(draw.diffuse<0||!draw.count||ClassifyQ01Wind(next->texture_names[draw.diffuse])==Q01WindKind::none)continue;
            // A branch may live in UV tile 1 rather than 0, and long vines
            // repeat the atlas. Derive the attachment from the whole card.
            float lo=scene.vertices[draw.first].uv0[1],hi=lo;
            for(std::size_t i=draw.first;i<std::size_t(draw.first)+draw.count;++i){
                const float v=scene.vertices[i].uv0[1];lo=std::min(lo,v);hi=std::max(hi,v);
            }
            next->wind_v[d]={lo,hi};
        }
    }
    for (const auto& source : scene.textures) {
        next->textures.push_back(Owner<rw::Texture>(CreateTexture(source)));
        next->cutout_coverage.push_back(HasCutoutCoverage(source));
        ++next->stats.textures;
        next->stats.alpha_textures += source.alpha;
        next->stats.trilinear_textures += source.filter == portable::TextureFilter::trilinear;
    }
    if(scene.dff_source){
        std::vector<rw::Texture*> textures;for(const auto& texture:next->textures)textures.push_back(texture.get());
        next->native=std::make_unique<NativeSceneResource>(scene,textures);
        next->stats.native_dff=true;next->stats.atomics=next->native->AtomicCount();
        next->stats.alpha_queue_atomics=next->native->AlphaQueueAtomicCount();
        for(const auto& draw:scene.draws){next->stats.triangles+=draw.count/3;next->stats.lightmap_draws+=draw.lightmap>=0;
            next->stats.uv_animation_draws+=std::any_of(draw.uv_animations.begin(),draw.uv_animations.end(),[](const auto& name){return !name.empty();});}
        impl_.swap(next);return;
    }
    // 65535 is divisible by three and all local indices fit into uint16.
    const BspNormalUpload normal_upload(scene);
    constexpr std::uint32_t max_batch_vertices = 65535;
    for (const auto& draw : scene.draws) {
        next->stats.lightmap_draws += draw.lightmap >= 0;
        next->stats.uv_animation_draws += std::any_of(draw.uv_animations.begin(), draw.uv_animations.end(), [](const auto& name) { return !name.empty(); });
        next->stats.split_draws += draw.count > max_batch_vertices;
        for (std::uint32_t offset = 0; offset < draw.count;) {
            const auto count = std::min(max_batch_vertices, draw.count - offset);
            auto batch = std::make_unique<Batch>();
            batch->world = &next->world;
            batch->draw=static_cast<std::size_t>(&draw-scene.draws.data());
            const auto& normals=normal_upload.At(batch->draw);
            batch->material.reset(Require(rw::Material::create(), "librw bridge: Material allocation failed"));
            batch->material->color = Color(draw.color);
            if (draw.diffuse >= 0) batch->material->setTexture(next->textures[draw.diffuse].get());
            batch->geometry.reset(Require(rw::Geometry::create(count, count / 3,
                rw::Geometry::POSITIONS | rw::Geometry::PRELIT | rw::Geometry::TEXTURED2 | rw::Geometry::MODULATE |
                (normals.empty()?0u:static_cast<unsigned>(rw::Geometry::NORMALS))), "librw bridge: Geometry allocation failed"));
            auto& geometry = *batch->geometry;
            if (geometry.matList.appendMaterial(batch->material.get()) < 0)
                throw std::runtime_error("librw bridge: material list allocation failed");
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto& vertex = scene.vertices[static_cast<std::size_t>(draw.first) + offset + i];
                geometry.morphTargets[0].vertices[i] = {vertex.position[0], vertex.position[1], vertex.position[2]};
                const auto uv=uv_upload.At(static_cast<std::size_t>(draw.first)+offset+i);
                geometry.texCoords[0][i] = {uv[0], uv[1]};
                geometry.texCoords[1][i] = {vertex.uv1[0], vertex.uv1[1]};
                geometry.colors[i] = Color(vertex.color);
                if(!normals.empty()){
                    const auto& n=normals[offset+i];geometry.morphTargets[0].normals[i]={n[0],n[1],n[2]};
                }
            }
            for (std::uint32_t i = 0; i < count / 3; ++i)
                geometry.triangles[i] = {{static_cast<rw::uint16>(i * 3), static_cast<rw::uint16>(i * 3 + 1), static_cast<rw::uint16>(i * 3 + 2)}, 0};
            geometry.calculateBoundingSphere();
            geometry.buildMeshes();
            batch->frame.reset(Require(rw::Frame::create(), "librw bridge: Frame allocation failed"));
            batch->atomic.reset(Require(rw::Atomic::create(), "librw bridge: Atomic allocation failed"));
            batch->atomic->setFrame(batch->frame.get());
            batch->atomic->setGeometry(&geometry, 0);
            next->world.addAtomic(batch->atomic.get());
            next->drawBatches[batch->draw].push_back(batch.get());
            next->batches.push_back(std::move(batch));
            ++next->stats.atomics;
            next->stats.triangles += count / 3;
            offset += count;
        }
    }
    impl_.swap(next);
}

void LibrwSceneRenderer::Render(std::span<const portable::DrawAppearance> appearance,const portable::SceneRenderOptions& options) {
    ValidateFrame(appearance,options);RenderSubset(appearance,options);
}
void LibrwSceneRenderer::ValidateFrame(std::span<const portable::DrawAppearance> appearance,const portable::SceneRenderOptions& options) const {
    if(!appearance.empty() && appearance.size()!=impl_->metadata.draws.size())throw std::runtime_error("librw bridge: appearance count mismatch");
    if(!std::isfinite(options.alpha_cutoff)||options.alpha_cutoff<0||options.alpha_cutoff>1)throw std::runtime_error("librw bridge: invalid alpha cutoff");
    if(!rw::engine->currentCamera)throw std::runtime_error("librw bridge: rendering requires Camera::beginUpdate");
    for(const auto& item:appearance){
        const auto draw=static_cast<std::size_t>(&item-appearance.data());
        BspDiffuseUvUpload::ValidateTransform(impl_->constant_bsp_uv[draw],item.uv[0]);
        for(float value:item.color)if(!std::isfinite(value))throw std::runtime_error("librw bridge: non-finite appearance color");
        for(const auto& uv:item.uv)for(float value:uv)if(!std::isfinite(value))throw std::runtime_error("librw bridge: non-finite appearance UV");
        if(item.sort_distance&&!std::isfinite(*item.sort_distance))throw std::runtime_error("librw bridge: non-finite sort distance");
    }
}
void LibrwSceneRenderer::RenderSubset(std::span<const portable::DrawAppearance> appearance,const portable::SceneRenderOptions& options,
    std::optional<std::size_t> atomic,std::optional<std::pair<std::size_t,std::size_t>> draws){
    const auto* realtime=ScopedSceneMaterialLighting::Current();
    const bool waterCapture=realtime&&realtime->q01_water_reflection_capture;
    if(waterCapture&&options.sky)return;
    auto material=[&](std::size_t index){
        const auto& draw=impl_->metadata.draws[index];
        Pal4MaterialState state;
        if(draw.diffuse>=0)state.diffuse=impl_->textures[draw.diffuse].get();
        if(draw.lightmap>=0){state.lightmap=impl_->textures[draw.lightmap].get();state.saturation=impl_->metadata.saturation;state.brightness=impl_->metadata.brightness;}
        if(!appearance.empty()){state.color=appearance[index].color;state.uv=appearance[index].uv;}
        else if(draw.lightmap<0)std::copy(std::begin(draw.color),std::end(draw.color),state.color.begin());
        else if(realtime)state.color[3]=draw.color[3];
        state.alpha_cutoff=options.alpha_cutoff;
        state.sky=options.sky;
        state.blend=state.color[3]<1 || impl_->vertex_alpha[index] || (draw.diffuse>=0 && impl_->metadata.textures[draw.diffuse].alpha);
        if(draw.diffuse>=0){
            const auto& name=impl_->texture_names[draw.diffuse];
            if(waterCapture){
                if(realtime->q01_water_tuning)state.q01_water=ClassifyQ01Water(name);
                if(impl_->metadata.bsp_source&&realtime->weather_wetness>0.f)
                    state.q01_rain_surface=ClassifyQ01RainSurface(name);
                return state;
            }
            if(state.sky && realtime){
                if(q01_material_detail::Equal(name,"yun"))
                    state.uv[0][4]+=realtime->q01_sky_rotation;
                else if(realtime->q01_geometry_mountains && q01_material_detail::Equal(name,"yj01"))
                    state.sky_treatment=Pal4SkyTreatment::clear_gradient;
            }
            const auto kind=realtime&&realtime->classify&&!name.empty()?realtime->classify(name):SceneMaterialKind::automatic;
            state.q01_mountain=realtime && kind==SceneMaterialKind::terrain &&
                (q01_material_detail::Equal(name,"s01_9") || q01_material_detail::Equal(name,"s01_10"));
            switch(kind){
            case SceneMaterialKind::terrain:state.normal_response=Pal4NormalResponse::terrain;break;
            case SceneMaterialKind::stone:state.normal_response=Pal4NormalResponse::stone;break;
            case SceneMaterialKind::wood:state.normal_response=Pal4NormalResponse::wood;break;
            case SceneMaterialKind::foliage:
                state.normal_response=Pal4NormalResponse::foliage;
                state.q01_foliage=realtime->q01_foliage_tuning;
                state.q01_canopy=state.q01_foliage&&ClassifyQ01Canopy(name);
                break;
            case SceneMaterialKind::unlit:state.normal_response=Pal4NormalResponse::unlit;break;
            case SceneMaterialKind::automatic:
                if(impl_->cutout_coverage[draw.diffuse])state.normal_response=Pal4NormalResponse::foliage;
                break;
            }
            if(realtime && realtime->q01_water_tuning && !state.sky){
                state.q01_water=ClassifyQ01Water(name);
                if(state.q01_water!=Q01WaterKind::none)
                    state.normal_response=Pal4NormalResponse::unlit;
            }
            if(realtime && !state.sky){
                if(impl_->metadata.bsp_source && realtime->q01_short_turf){
                    if(ClassifyQ01PaintedGrass(name))state.q01_short_turf=1.f;
                    else if(ClassifyQ01GrassFringe(name))
                        state.q01_short_turf=q01_material_detail::Equal(name,"s01_4_2")?.58f:.70f;
                }
                if(realtime->weather_wind>0.f && !impl_->wind_v.empty()){
                    state.q01_wind=ClassifyQ01Wind(name);
                    state.q01_wind_v=impl_->wind_v[index];
                }
                if(impl_->metadata.bsp_source && realtime->weather_wetness>0.f){
                    state.q01_rain_surface=ClassifyQ01RainSurface(name);
                    if(state.q01_rain_surface==Q01RainSurfaceKind::none && draw.lightmap>=0 &&
                       realtime->classify==ClassifyQ01Material && !ScopedSceneShadowDepth::Current())
                        state.q01_rain_surface=ClassifyQ01CabinRain(name,impl_->texture_names[draw.lightmap]);
                }
            }
            if(realtime&&realtime->normal_maps&&(kind==SceneMaterialKind::stone||kind==SceneMaterialKind::wood))
                state.normal_map=realtime->normal_maps->Find(name);
            if(realtime && realtime->q01_wood_details && impl_->metadata.bsp_source && !state.sky &&
               !ScopedSceneShadowDepth::Current() && !state.normal_map && draw.lightmap>=0){
                const auto detail=ClassifyQ01WoodDetail(index,name,impl_->texture_names[draw.lightmap]);
                if(detail!=Q01WoodDetailKind::none){
                    state.normal_map=realtime->q01_wood_details->Find(detail==Q01WoodDetailKind::bark?"bark":"cabin");
                    if(state.normal_map)state.q01_wood_detail=detail;
                }
            }
            if(realtime && !state.sky && !ScopedSceneShadowDepth::Current() && draw.lightmap>=0){
                const auto& cabin=realtime->q01_cabin_atlases;
                if(cabin.source && cabin.source==impl_->metadata.bsp_source.get()){
                    const auto atlas=ClassifyQ01CabinAtlas(index,name,impl_->texture_names[draw.lightmap]);
                    if(atlas!=Q01CabinAtlas::none){
                        const auto slot=static_cast<std::size_t>(atlas);
                        state.diffuse=cabin.albedo[slot];
                        state.normal_map=cabin.detail[slot];
                        state.q01_wood_detail=state.normal_map?Q01WoodDetailKind::cabin_uv:Q01WoodDetailKind::none;
                        if(realtime->stats){
                            ++realtime->stats->cabin_albedo_draws[slot];
                            if(state.normal_map)++realtime->stats->cabin_pbr_draws[slot];
                        }
                    }
                }
            }
            // Dedicated cabin/wood studies take precedence over general surface replacements.
            if(realtime && !state.sky &&
               state.q01_wood_detail==Q01WoodDetailKind::none &&
               state.diffuse==impl_->textures[draw.diffuse].get()){
                for(const auto& replacement:realtime->surface_replacements){
                    const bool sourceMatch=(replacement.bsp_source && replacement.bsp_source==impl_->metadata.bsp_source.get()) ||
                        (replacement.dff_source && replacement.dff_source==impl_->metadata.dff_source.get());
                    if(sourceMatch && (!ScopedSceneShadowDepth::Current() || replacement.redraw_alpha) &&
                       q01_material_detail::Equal(name,replacement.texture_name) &&
                       std::ranges::find(replacement.draw_ids,static_cast<std::uint32_t>(index))!=replacement.draw_ids.end()){
                        state.diffuse=replacement.albedo;
                        state.normal_map=ScopedSceneShadowDepth::Current()?nullptr:replacement.detail;
                        const auto family=ClassifyQ01Material(name);
                        const bool projectedStone=family==SceneMaterialKind::stone||state.q01_mountain;
                        state.q01_surface_original_uv=!projectedStone;
                        if(state.normal_map){
                            if(projectedStone)state.q01_wood_detail=Q01WoodDetailKind::stone_uv;
                            else if(family==SceneMaterialKind::terrain)state.q01_wood_detail=Q01WoodDetailKind::terrain_uv;
                            else if(family==SceneMaterialKind::wood)state.q01_wood_detail=Q01WoodDetailKind::cabin_uv;
                            else if(family==SceneMaterialKind::foliage){
                                state.q01_wood_detail=Q01WoodDetailKind::foliage_uv;
                                state.q01_foliage_detail_masked=replacement.detail_alpha_mask;
                            }
                            else if(IsQ01AuditedPropAtlas(name))state.q01_wood_detail=Q01WoodDetailKind::prop_uv;
                        }
                        break;
                    }
                }
            }
            if(realtime&&!state.sky){
                const auto& leaves=realtime->foliage_replacement;
                const auto& source=impl_->metadata.dff_source;
                const auto& flora=realtime->ground_flora_replacement;
                if(source && flora.source==source.get()){
                    const auto slot=std::ranges::find(flora.texture_indices,draw.diffuse);
                    if(slot!=flora.texture_indices.end()){
                        const auto index=static_cast<std::size_t>(slot-flora.texture_indices.begin());
                        state.diffuse=flora.textures[index];
                        if(state.q01_wood_detail==Q01WoodDetailKind::foliage_uv ||
                           (flora.details[index] && !ScopedSceneShadowDepth::Current())){
                            state.normal_map=flora.details[index];
                            state.q01_wood_detail=state.normal_map?Q01WoodDetailKind::foliage_uv:Q01WoodDetailKind::none;
                        }
                        state.q01_ground_flora_hd=true;
                        state.q01_foliage_detail_masked=state.normal_map &&
                            state.q01_wood_detail==Q01WoodDetailKind::foliage_uv;
                        if(realtime->stats&&!ScopedSceneShadowDepth::Current())
                            ++realtime->stats->ground_flora_replaced[index];
                    }
                }
                using q01_material_detail::Equal;
                const bool leafTexture=Equal(name,"t02_4")||Equal(name,"t02_4.dds");
                const bool trunkTexture=Equal(name,"shui1_2")||Equal(name,"shui1_2.dds");
                if(leaves.diffuse&&source&&leaves.source==source.get()&&(leafTexture||trunkTexture)){
                    const auto streamAtomic=source->draws.at(index).atomic;
                    if(trunkTexture && streamAtomic==3520u && leaves.bark_diffuse){
                        state.diffuse=leaves.bark_diffuse;
                        state.q01_bark_axis=leaves.bark_axis;
                        state.q01_bark_geometry=leaves.bark_geometry;
                        if(leaves.bark_detail && leaves.bark_relief){
                            state.normal_map=leaves.bark_detail;
                            state.q01_wood_detail=Q01WoodDetailKind::bark_aligned;
                            state.q01_bark_height=leaves.bark_height;
                        }
                    }
                    const auto selected=std::find(leaves.atomic_ids.begin(),leaves.atomic_ids.end(),streamAtomic);
                    if(leafTexture&&selected!=leaves.atomic_ids.end()){
                        // Original name, UV, blend/cutout classification, and
                        // wind attachment stay shared between both passes.
                        state.diffuse=leaves.diffuse;
                        if(state.q01_wood_detail==Q01WoodDetailKind::foliage_uv){
                            state.normal_map=nullptr; state.q01_wood_detail=Q01WoodDetailKind::none;
                            state.q01_foliage_detail_masked=false;
                        }
                        state.q01_leaf_cutout=true;
                        state.q01_leaf_sunlight=leaves.sunlight;
                        const auto cluster=static_cast<std::size_t>(selected-leaves.atomic_ids.begin());
                        if(cluster<leaves.cluster_light.size())state.q01_leaf_cluster=leaves.cluster_light[cluster];
                        // The more open spray breaks the repeated silhouette
                        // on exposed branch tips; dense interior sprays stay.
                        const bool tip=leaves.tip_diffuse && state.q01_leaf_cluster>.58f && streamAtomic%3u!=0;
                        if(tip)
                            state.diffuse=leaves.tip_diffuse;
                        if(leaves.sunlight){
                            state.normal_map=tip?leaves.tip_normal:leaves.leaf_normal;
                            state.q01_leaf_detail=tip?leaves.tip_detail:leaves.leaf_detail;
                        }
                        if(cluster<leaves.cross_cards.size()&&leaves.tip_diffuse){
                            state.q01_leaf_cross=leaves.cross_cards[cluster];
                            state.q01_leaf_cross_diffuse=leaves.tip_diffuse;
                            if(leaves.sunlight){
                                state.q01_leaf_cross_normal=leaves.tip_normal;
                                state.q01_leaf_cross_detail=leaves.tip_detail;
                            }
                        }
                        if(realtime->stats&&!ScopedSceneShadowDepth::Current())
                            ++realtime->stats->foliage_replaced;
                    }
                }
            }
        }
        return state;
    };
    if(impl_->native){impl_->native->Render(impl_->pipeline,appearance,options,material,atomic);return;}
    profile::Scope timing("librw.bsp.submit");
    RenderStateScope restore;
    rw::SetRenderState(rw::ZTESTENABLE,1);
    rw::SetRenderState(rw::ZWRITEENABLE,options.sky?0:1);
    rw::SetRenderState(rw::CULLMODE,options.culling==portable::SceneCulling::none?rw::CULLNONE:options.culling==portable::SceneCulling::clockwise?rw::CULLBACK:rw::CULLFRONT);
    rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);
    rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);
    rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);
    rw::SetRenderState(rw::GSALPHATEST,0);
    std::vector<Batch*> transparent;
    const auto submit=[&](Batch* batch){
        if(!appearance.empty()&&!appearance[batch->draw].visible)return;
        auto state=material(batch->draw);
        if(state.blend)transparent.push_back(batch);
        else impl_->pipeline->Render(*batch->atomic,state);
    };
    if(draws){
        for(std::size_t i=draws->first;i<draws->first+draws->second;++i)
            for(auto* batch:impl_->drawBatches.at(i))submit(batch);
    }else{
        for(const auto& batch:impl_->batches)submit(batch.get());
    }
    auto depth=[&](const Batch* batch){
        if(!appearance.empty()&&appearance[batch->draw].sort_distance)return *appearance[batch->draw].sort_distance;
        const auto& p=impl_->metadata.atomic_centers[batch->draw];
        const auto* camera=static_cast<rw::Camera*>(rw::engine->currentCamera);
        const auto& frame=*camera->getFrame()->getLTM();
        return (p[0]-frame.pos.x)*frame.at.x+(p[1]-frame.pos.y)*frame.at.y+(p[2]-frame.pos.z)*frame.at.z;
    };
    std::stable_sort(transparent.begin(),transparent.end(),[&](const auto* a,const auto* b){return depth(a)>depth(b);});
    for(const auto* batch:transparent){auto state=material(batch->draw);impl_->pipeline->Render(*batch->atomic,state);}
}

class LibrwSceneWorldRenderer final:public portable::SceneWorldRenderer {
    std::unique_ptr<LibrwSceneRenderer> world_;
    std::vector<std::unique_ptr<LibrwSceneRenderer>> layers_;
    std::vector<std::unique_ptr<LibrwActorRenderer>> actors_;
    std::vector<std::vector<std::size_t>> actorIds_;
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
    std::vector<std::vector<std::uint32_t>> actorSectors_;
#endif
    std::map<rw::Frame*,std::size_t> actorRoots_;
    std::vector<std::uint64_t> actorRevisions_;
    std::vector<bool> actorAssociated_;
    std::vector<portable::SceneWorldActorHandle> actorHandles_;
    std::map<std::uint64_t,std::size_t> actorSlots_;
    std::vector<std::size_t> freeActors_,freeAtomics_;
    SectorTree tree_;
    portable::WorldRenderOrder order_;
    struct Atomic {std::size_t layer,node;bool actor{};rw::Sphere sphere{};};
    std::vector<Atomic> atomics_;
    std::vector<std::vector<std::size_t>> members_;
    static std::vector<portable::SceneWorldActorHandle> IssueHandles(std::size_t count){
        static std::atomic<std::uint64_t> next{1};std::vector<portable::SceneWorldActorHandle> result;result.reserve(count);
        for(std::size_t i=0;i<count;++i){auto value=next.load(std::memory_order_relaxed);
            do{if(value==std::numeric_limits<std::uint64_t>::max())throw std::runtime_error("librw world: actor handle exhaustion");}
            while(!next.compare_exchange_weak(value,value+1,std::memory_order_relaxed));result.push_back({value});}
        return result;
    }
public:
    LibrwSceneWorldRenderer(LibrwSceneRenderer& world,std::span<LibrwSceneRenderer* const> layers,portable::WorldRenderOrder order)
        :world_(new LibrwSceneRenderer(world.impl_)),tree_(*world.impl_->metadata.bsp_source),order_(order),members_(tree_.Bounds().size()){
        std::set<const LibrwSceneRenderer::Impl*> bound;
        std::map<rw::Frame*,std::size_t> roots;
        for(auto* layer:layers){
            if(!layer||!layer->impl_->native||&layer->impl_->world!=&world.impl_->world||!bound.insert(layer->impl_.get()).second)
                throw std::runtime_error("librw world: invalid, duplicate or foreign environment resource");
            const auto index=layers_.size();layers_.push_back(std::unique_ptr<LibrwSceneRenderer>(new LibrwSceneRenderer(layer->impl_)));
            if(!roots.emplace(layer->impl_->native->RegisterSpatialRoot(),index).second)
                throw std::runtime_error("librw world: shared environment frame hierarchy");
        }
        // World binding marks the real library roots dirty. Consume librw's
        // actual dirty-root and Frame/object order; association links prepend.
        // Do not replace this with either Clump-list or input-layer sorting.
        std::size_t synchronized{};
        FORLIST(link,rw::engine->frameDirtyList){
            auto* root=LLLinkGetData(link,rw::Frame,inDirtyList);const auto found=roots.find(root);
            if(found==roots.end())continue;
            ++synchronized;const auto index=found->second;
            const auto spatial=layers_[index]->impl_->native->SpatialAtomics();
            for(const auto& atomic:spatial){
                const auto& s=atomic.sphere;const rw::Sphere sphere{{s[0],s[1],s[2]},s[3]};
                const auto id=atomics_.size();atomics_.push_back({index,atomic.node,false,sphere});
                for(auto sector:tree_.Membership(sphere))members_.at(sector).push_back(id);
            }
        }
        if(synchronized!=roots.size())throw std::runtime_error("librw world: bound Frame root missing from dirty list");
        for(auto& members:members_)std::reverse(members.begin(),members.end());
    }
    ~LibrwSceneWorldRenderer()override{
        for(const auto& actor:actors_)if(actor)actor->UnregisterSpatialRoot();
    }
    void QueryShadowGround(const portable::ShadowProjectionBox& box,const portable::ShadowProjectionVisitor& visit)const override{
        if(!visit)throw std::invalid_argument("librw world: missing shadow visitor");
        // Retain the actual uploaded world's immutable source throughout the
        // callback. Neither deferred work nor a flattened draw mesh is used.
        const auto source=world_->impl_->metadata.bsp_source;
        if(!source)throw std::logic_error("librw world: original BSP source unavailable");
        portable::rw_collision::ForAllWorldBoxIntersections(*source,box.minimum,box.maximum,
            [&](const portable::rw_collision::WorldBoxHit& hit){
                visit({hit.normal,{*hit.vertices[0],*hit.vertices[1],*hit.vertices[2]}});return true;
            });
    }
    std::vector<portable::SceneWorldActorHandle> AttachActors(std::span<portable::ActorRenderer* const> resources)override{
        std::set<const void*> bound;
        for(const auto& actor:actors_)if(actor)bound.insert(actor->impl_.get());
        struct Incoming {LibrwActorRenderer* renderer;std::vector<std::size_t> atomics;};
        std::vector<Incoming> incoming;std::set<rw::Frame*> requestedRoots;
        // Validate immutable identities without consuming original Frame LTMs.
        // Public SDK AddClump publishes no sector ties until dirty Frames sync.
        for(auto* resource:resources){auto* actor=dynamic_cast<LibrwActorRenderer*>(resource);
            if(!actor||!actor->stats().native_dff||!actor->OwnsWorld(world_->impl_->world)||!bound.insert(actor->impl_.get()).second)
                throw std::runtime_error("librw world: duplicate or foreign actor resource");
            auto* root=actor->SpatialRoot();
            if(actorRoots_.contains(root)||!requestedRoots.insert(root).second)
                throw std::runtime_error("librw world: shared actor frame hierarchy");
            Incoming source{actor,{}};const auto order=actor->SpatialOrder();source.atomics.assign(order.begin(),order.end());
            std::vector<bool> seen(actor->stats().original_alpha_queue.size());
            for(auto atomic:source.atomics){
                if(atomic>=seen.size()||seen[atomic])throw std::runtime_error("librw world: invalid spatial Atomic identity");
                seen[atomic]=true;
            }
            incoming.push_back(std::move(source));
        }
        if(incoming.empty())return {};
        // Entry identities never repeat. Recycled slots are backend storage.
        auto handles=IssueHandles(incoming.size());
        for(std::size_t i=0;i<incoming.size();++i){auto& source=incoming[i];auto* actor=source.renderer;std::size_t index;
            if(freeActors_.empty()){
                index=actors_.size();actors_.emplace_back();actorIds_.emplace_back();actorRevisions_.push_back(0);
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
                actorSectors_.emplace_back();
#endif
                actorAssociated_.push_back(false);actorHandles_.push_back({});
            }else{index=freeActors_.back();freeActors_.pop_back();}
            actors_[index]=std::unique_ptr<LibrwActorRenderer>(new LibrwActorRenderer(actor->impl_));
            actorRoots_.emplace(actor->RegisterSpatialRoot(),index);actorAssociated_[index]=false;
            actorRevisions_[index]=actor->SpatialRevision();actorHandles_[index]=handles[i];actorSlots_.emplace(handles[i].value,index);
            actorIds_[index].assign(actor->stats().original_alpha_queue.size(),std::numeric_limits<std::size_t>::max());
            for(auto atomic:source.atomics){
                std::size_t id;
                if(freeAtomics_.empty()){id=atomics_.size();atomics_.push_back({index,atomic,true,{}});}
                else{id=freeAtomics_.back();freeAtomics_.pop_back();atomics_[id]={index,atomic,true,{}};}
                actorIds_[index].at(atomic)=id;
            }
        }
        return handles;
    }
    void DetachActors(std::span<const portable::SceneWorldActorHandle> handles)override{
        std::set<std::size_t> removed;
        for(auto handle:handles){const auto found=actorSlots_.find(handle.value);
            if(found==actorSlots_.end()||!removed.insert(found->second).second)
                throw std::runtime_error("librw world: stale, duplicate or foreign actor handle");}
        std::size_t freed{};for(auto index:removed)for(auto id:actorIds_[index])freed+=id!=std::numeric_limits<std::size_t>::max();
        freeActors_.reserve(freeActors_.size()+removed.size());freeAtomics_.reserve(freeAtomics_.size()+freed);
        // No synchronization is needed for removal: discard actual ties even
        // when a departing actor still has unconsumed pose/transform changes.
        for(auto& members:members_)std::erase_if(members,[&](auto id){return atomics_[id].actor&&removed.contains(atomics_[id].layer);});
        for(auto index:removed){
            actorRoots_.erase(actors_[index]->SpatialRoot());actors_[index]->UnregisterSpatialRoot();
            actorSlots_.erase(actorHandles_[index].value);actorHandles_[index]={};actors_[index].reset();
            for(auto id:actorIds_[index])if(id!=std::numeric_limits<std::size_t>::max())freeAtomics_.push_back(id);
            actorIds_[index].clear();
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
            actorSectors_[index].clear();
#endif
            actorRevisions_[index]=0;actorAssociated_[index]=false;freeActors_.push_back(index);
        }
    }
    void Synchronize()override{
        struct Update {std::size_t actor;std::vector<SpatialAtomic> atomics;std::vector<std::vector<std::uint32_t>> sectors;};
        std::vector<Update> updates;std::size_t pending{};
        for(std::size_t i=0;i<actors_.size();++i)pending+=actors_[i]&&(!actorAssociated_[i]||actors_[i]->SpatialRevision()!=actorRevisions_[i]);
        if(!pending)return;
        // Preserve actual dirty-root order before any lazy Frame getter or draw
        // consumes it. Validate every changed resource before changing links.
        FORLIST(link,rw::engine->frameDirtyList){
            auto* root=LLLinkGetData(link,rw::Frame,inDirtyList);const auto found=actorRoots_.find(root);
            if(found==actorRoots_.end())continue;
            const auto index=found->second;if(actorAssociated_[index]&&actors_[index]->SpatialRevision()==actorRevisions_[index])continue;
            Update update{index,actors_[index]->SpatialAtomics(),{}};
            for(const auto& atomic:update.atomics){const auto& s=atomic.sphere;update.sectors.push_back(tree_.Membership({{s[0],s[1],s[2]},s[3]}));}
            updates.push_back(std::move(update));
        }
        if(updates.size()!=pending)throw std::runtime_error("librw world: synchronize changed actors before Camera::beginUpdate consumes dirty Frames");
        for(auto& update:updates){
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
            std::vector<std::uint32_t> nextSectors;
            for(const auto& sectors:update.sectors)nextSectors.insert(nextSectors.end(),sectors.begin(),sectors.end());
            ReplaceActorSectorMembership(members_,actorSectors_[update.actor],std::move(nextSectors),
                [&](auto id){return atomics_[id].actor&&atomics_[id].layer==update.actor;},[&]{
#else
            for(auto& members:members_)std::erase_if(members,[&](auto id){return atomics_[id].actor&&atomics_[id].layer==update.actor;});
#endif
            for(std::size_t i=0;i<update.atomics.size();++i){const auto& source=update.atomics[i];const auto id=actorIds_[update.actor].at(source.node);
                const auto& s=source.sphere;atomics_.at(id).sphere={{s[0],s[1],s[2]},s[3]};
                for(auto sector:update.sectors[i])members_[sector].insert(members_[sector].begin(),id);
            }
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
            });
#endif
            actorRevisions_[update.actor]=actors_[update.actor]->SpatialRevision();actorAssociated_[update.actor]=true;
        }
    }
    std::vector<portable::SceneWorldAssociation> Associations()const override{
        std::vector<portable::SceneWorldAssociation> output;
        for(std::uint32_t sector=0;sector<members_.size();++sector)for(auto id:members_[sector]){
            const auto& atomic=atomics_[id];const auto& s=atomic.sphere;
              output.push_back({sector,atomic.actor,atomic.layer,atomic.node,{s.center.x,s.center.y,s.center.z,s.radius},
                  atomic.actor?actorHandles_.at(atomic.layer):portable::SceneWorldActorHandle{}});}
        return output;
    }
    portable::SceneWorldActorHandle ActorHandle(const portable::ActorRenderer& input)const override{
        const auto* actor=dynamic_cast<const LibrwActorRenderer*>(&input);if(!actor||!actor->stats().native_dff)return {};
        const auto found=actorRoots_.find(actor->SpatialRoot());return found==actorRoots_.end()?portable::SceneWorldActorHandle{}:actorHandles_[found->second];
    }
    portable::SceneWorldRuntimeState CaptureRuntimeState(std::span<const portable::SceneWorldActorHandle> order)const override{
        using actor_state::Require;using actor_state::Capture;
        Require(order.size()==actorSlots_.size(),"world checkpoint: complete actor handle order required");
        portable::SceneWorldRuntimeState state;state.back_to_front=order_==portable::WorldRenderOrder::back_to_front;
        state.world_layout=world_state::Layout(*world_->impl_->metadata.bsp_source);state.members.resize(members_.size());
        state.static_spheres.resize(layers_.size());
        for(std::size_t i=0;i<layers_.size();++i){
            state.environment_dff.push_back(layers_[i]->impl_->metadata.dff_source->bytes);
            state.static_spheres[i].resize(layers_[i]->stats().atomics);
        }
        for(const auto& atomic:atomics_)if(!atomic.actor)state.static_spheres.at(atomic.layer).at(atomic.node)=Capture(atomic.sphere);
        std::map<std::size_t,std::size_t> identities;std::map<rw::Frame*,portable::SceneWorldRuntimeState::DirtyRoot> roots;
        for(std::size_t i=0;i<order.size();++i){
            const auto found=actorSlots_.find(order[i].value);Require(found!=actorSlots_.end()&&identities.emplace(found->second,i).second,"world checkpoint: stale or duplicate actor handle");
            const auto slot=found->second;const auto& actor=*actors_[slot];portable::SceneWorldRuntimeState::Actor saved;
            saved.resource=actor.CaptureRuntimeState();saved.synchronized_revision=actorRevisions_[slot];saved.associated=actorAssociated_[slot];
            for(auto node:actor.SpatialOrder())saved.cached_spheres.push_back(Capture(atomics_.at(actorIds_[slot].at(node)).sphere));
            state.actors.push_back(std::move(saved));
            Require(roots.emplace(actor.SpatialRoot(),portable::SceneWorldRuntimeState::DirtyRoot{i,false}).second &&
                roots.emplace(actor.RenderRoot(),portable::SceneWorldRuntimeState::DirtyRoot{i,true}).second,"world checkpoint: shared actor root");
        }
        for(std::size_t sector=0;sector<members_.size();++sector)for(auto id:members_[sector]){
            const auto& atomic=atomics_.at(id);state.members[sector].push_back({atomic.actor,atomic.actor?identities.at(atomic.layer):atomic.layer,atomic.node});
        }
        FORLIST(link,rw::engine->frameDirtyList){
            auto* root=LLLinkGetData(link,rw::Frame,inDirtyList);const auto found=roots.find(root);
            if(found!=roots.end())state.actor_dirty_roots.push_back(found->second);
        }
        return state;
    }
    std::vector<portable::SceneWorldActorHandle> RestoreRuntimeState(const portable::SceneWorldRuntimeState& state,std::span<portable::ActorRenderer* const> input)override{
        using actor_state::Require;using actor_state::Capture;
        Require(actors_.empty()&&actorSlots_.empty(),"world restoration: fresh destination required");
        Require(state.version==1&&state.back_to_front==(order_==portable::WorldRenderOrder::back_to_front) &&
            state.world_layout==world_state::Layout(*world_->impl_->metadata.bsp_source),"world restoration: BSP partition/layout differs");
        Require(state.environment_dff.size()==layers_.size() && state.static_spheres.size()==layers_.size() && state.members.size()==members_.size(),"world restoration: environment/sector count differs");
        for(std::size_t i=0;i<layers_.size();++i)Require(state.environment_dff[i]==layers_[i]->impl_->metadata.dff_source->bytes && state.static_spheres[i].size()==layers_[i]->stats().atomics,"world restoration: original environment differs");
        Require(state.actors.size()==input.size(),"world restoration: actor count differs");
        // All allocations and validation precede native registration/list edits.
        std::vector<Atomic> atomics=atomics_;
        std::map<std::pair<std::size_t,std::size_t>,std::size_t> staticIds;
        for(std::size_t id=0;id<atomics.size();++id){const auto& atomic=atomics[id];
            Require(!atomic.actor && Capture(atomic.sphere)==state.static_spheres.at(atomic.layer).at(atomic.node),"world restoration: immutable static sphere differs");
            Require(staticIds.emplace(std::pair{atomic.layer,atomic.node},id).second,"world restoration: duplicate static Atomic");}
        std::vector<std::unique_ptr<LibrwActorRenderer>> actors;std::vector<std::vector<std::size_t>> ids;
        std::vector<std::uint64_t> revisions;std::vector<bool> associated;
        std::map<rw::Frame*,std::size_t> roots;std::set<const void*> unique;
        for(std::size_t i=0;i<input.size();++i){auto* actor=dynamic_cast<LibrwActorRenderer*>(input[i]);const auto& saved=state.actors[i];
            Require(actor && actor->stats().native_dff && actor->OwnsWorld(world_->impl_->world) && !actor->SpatiallyRegistered() && unique.insert(actor->impl_.get()).second,"world restoration: bound, duplicate or foreign actor");
            Require(actor->CaptureRuntimeState()==saved.resource,"world restoration: actor checkpoint was not restored exactly");
            Require(saved.synchronized_revision<=actor->SpatialRevision(),"world restoration: future synchronized revision");
            const auto order=actor->SpatialOrder();Require(order.size()==saved.cached_spheres.size(),"world restoration: actor spatial layout differs");
            std::vector<std::size_t> index(actor->stats().original_alpha_queue.size(),std::numeric_limits<std::size_t>::max());
            for(std::size_t j=0;j<order.size();++j){index.at(order[j])=atomics.size();atomics.push_back({i,order[j],true,actor_state::Sphere(saved.cached_spheres[j])});}
            ids.push_back(std::move(index));revisions.push_back(saved.synchronized_revision);associated.push_back(saved.associated);
            Require(roots.emplace(actor->SpatialRoot(),i).second,"world restoration: shared spatial root");
            actors.push_back(std::unique_ptr<LibrwActorRenderer>(new LibrwActorRenderer(actor->impl_)));
        }
        std::vector<std::vector<std::size_t>> members(state.members.size());
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
        std::vector<std::vector<std::uint32_t>> actorSectors(actors.size());
#endif
        std::vector<std::vector<std::uint32_t>> actualSectors(atomics.size());
        for(std::uint32_t sector=0;sector<state.members.size();++sector){std::set<std::size_t> seen;
            for(const auto& member:state.members[sector]){std::size_t id;
                if(member.actor){
                    Require(member.resource<ids.size() && member.atomic<ids[member.resource].size() && associated[member.resource],"world restoration: invalid or unpublished actor member");
                    id=ids[member.resource][member.atomic];Require(id<atomics.size(),"world restoration: actor Atomic absent");
                }else{
                    const auto found=staticIds.find({member.resource,member.atomic});Require(found!=staticIds.end(),"world restoration: static Atomic absent");id=found->second;
                }
                Require(seen.insert(id).second,"world restoration: duplicate sector member");members[sector].push_back(id);actualSectors[id].push_back(sector);
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
                if(member.actor)actorSectors[member.resource].push_back(sector);
#endif
            }
        }
        for(std::size_t id=0;id<atomics.size();++id){const auto& atomic=atomics[id];
            auto expected=atomic.actor&&!associated[atomic.layer]?std::vector<std::uint32_t>{}:tree_.Membership(atomic.sphere);
            std::sort(expected.begin(),expected.end());Require(expected==actualSectors[id],"world restoration: cached sphere/membership differs");}
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
        for(auto& sectors:actorSectors)sectors.erase(std::unique(sectors.begin(),sectors.end()),sectors.end());
#endif
        std::vector<std::array<bool,2>> dirty(input.size());std::vector<std::vector<std::uint32_t>> localOrder(input.size());
        std::vector<rw::Frame*> dirtyOrder;
        for(const auto& item:state.actor_dirty_roots){Require(item.actor<actors.size()&&!dirty[item.actor][item.render_root],"world restoration: duplicate or foreign dirty root");
            auto* root=item.render_root?actors[item.actor]->RenderRoot():actors[item.actor]->SpatialRoot();
            Require(root->object.privateFlags&rw::Frame::HIERARCHYSYNC,"world restoration: dirty-root flags differ");
            dirty[item.actor][item.render_root]=true;localOrder[item.actor].push_back(item.render_root?1u:0u);dirtyOrder.push_back(root);
        }
        for(std::size_t i=0;i<actors.size();++i){
            Require(dirty[i][0]==bool(actors[i]->SpatialRoot()->object.privateFlags&rw::Frame::HIERARCHYSYNC) &&
                dirty[i][1]==bool(actors[i]->RenderRoot()->object.privateFlags&rw::Frame::HIERARCHYSYNC) && localOrder[i]==state.actors[i].resource.native.dirty_roots,"world restoration: owned root order differs");
            Require((associated[i]&&revisions[i]==actors[i]->SpatialRevision())||dirty[i][0],"world restoration: pending actor lost its dirty root");
        }
        auto handles=IssueHandles(actors.size());auto publishedHandles=handles;std::map<std::uint64_t,std::size_t> slots;
        for(std::size_t i=0;i<handles.size();++i)slots.emplace(handles[i].value,i);
        for(auto& actor:actors)actor->RegisterRestoredSpatialRoot();
        // Only owned actor roots are reordered here. The scene owner must also
        // preserve environment/camera/unbound-player state for full EGL restore.
        for(auto* root:dirtyOrder)root->inDirtyList.remove();
        for(auto* root:dirtyOrder)rw::engine->frameDirtyList.append(&root->inDirtyList);
        actors_.swap(actors);actorIds_.swap(ids);actorRevisions_.swap(revisions);actorAssociated_.swap(associated);
#if PAL4_WORLD_ACTOR_SECTOR_INDEX
        actorSectors_.swap(actorSectors);
#endif
        actorRoots_.swap(roots);actorHandles_.swap(publishedHandles);actorSlots_.swap(slots);atomics_.swap(atomics);members_.swap(members);
        return handles;
    }
    void Render(std::span<const portable::DrawAppearance> appearance,const portable::SceneRenderOptions& options,
                std::span<const portable::SceneWorldLayer> input,std::span<const portable::SceneWorldActor> actors)override{
        profile::Scope renderTiming("librw.world.render");
        const bool detail=profile::active&&profile::render_detail_enabled.load(std::memory_order_relaxed);
        double optionsMs=0,staticMs=0,actorMs=0;
        if(input.size()!=layers_.size()||actors.size()!=actorSlots_.size())throw std::runtime_error("librw world: bound resource appearance count mismatch");
        std::vector<const portable::SceneWorldActor*> actorInput(actors_.size());
        for(const auto& actor:actors){const auto found=actorSlots_.find(actor.handle.value);
            if(found==actorSlots_.end()||actorInput[found->second])throw std::runtime_error("librw world: stale, duplicate or foreign actor input");
            actors_[found->second]->ValidateFrame(actor.appearance);actorInput[found->second]=&actor;
        }
        Synchronize();
        world_->ValidateFrame(appearance,options);
        for(std::size_t i=0;i<input.size();++i)layers_[i]->ValidateFrame(input[i].appearance,input[i].options);
        auto* camera=static_cast<rw::Camera*>(rw::engine->currentCamera);
        std::vector<std::uint32_t> visible;
        {
            profile::Scope timing("librw.world.cull");
            visible=tree_.Visible(*camera,order_);
        }
        std::vector<bool> visited(atomics_.size());
        portable::SceneRenderQueue local;
#if PAL4_REUSE_SCENE_OPTIONS
        std::vector<std::optional<portable::SceneRenderOptions>> reusableOptions(input.size());
#endif
        {
            profile::Scope timing("librw.world.submit");
            for(auto sector:visible){
                const auto& source=world_->impl_->metadata.bsp_source->sectors[sector];
                world_->RenderSubset(appearance,options,{},std::pair<std::size_t,std::size_t>{source.firstDraw,source.drawCount});
                for(auto id:members_[sector]){
                    if(visited[id])continue;
                    visited[id]=true;const auto& atomic=atomics_[id];
                    if(atomic.actor){
                        const auto& actor=*actorInput[atomic.layer];if(!actor.visible||camera->frustumTestSphere(&atomic.sphere)==rw::Camera::SPHEREOUTSIDE)continue;
                        const auto start=detail?profile::Now():0;
                        auto drawOptions=actor.options;if(!drawOptions.alpha_queue)drawOptions.alpha_queue=&local;
                        const auto submit=detail?profile::Now():0;
                        actors_[atomic.layer]->RenderSubset(actor.appearance,drawOptions,atomic.node);
                        if(detail){optionsMs+=submit-start;actorMs+=profile::Now()-submit;}
                        continue;
                    }
                    const auto start=detail?profile::Now():0;
                    const auto& layer=input[atomic.layer];
#if PAL4_REUSE_SCENE_OPTIONS
                    std::optional<portable::SceneRenderOptions> perAtomicOptions;
                    auto* drawOptions=&perAtomicOptions;
                    if(layer.options.reuse_atomic_appearance && !layer.options.submission_observer)
                        drawOptions=&reusableOptions[atomic.layer];
                    if(!*drawOptions){drawOptions->emplace(layer.options);if(!(*drawOptions)->alpha_queue)(*drawOptions)->alpha_queue=&local;}
#else
                    auto drawOptions=layer.options;
                    if(!drawOptions.alpha_queue)drawOptions.alpha_queue=&local;
#endif
                    const auto submit=detail?profile::Now():0;
#if PAL4_REUSE_SCENE_OPTIONS
                    layers_[atomic.layer]->RenderSubset(layer.appearance,**drawOptions,atomic.node);
#else
                    layers_[atomic.layer]->RenderSubset(layer.appearance,drawOptions,atomic.node);
#endif
                    if(detail){optionsMs+=submit-start;staticMs+=profile::Now()-submit;}
                }
            }
        }
        {profile::Scope timing("librw.world.queue_flush");local.Flush();}
        if(detail){
            WorldMetricAdd(0,optionsMs);WorldMetricAdd(1,staticMs);WorldMetricAdd(2,actorMs);
        }
    }
};
std::unique_ptr<portable::SceneWorldRenderer> LibrwSceneRenderer::CreateWorld(
    std::span<LibrwSceneRenderer* const> layers,portable::WorldRenderOrder order){
    if(!impl_->metadata.bsp_source||impl_->native)throw std::runtime_error("librw world: original BSP source required");
    if(order!=portable::WorldRenderOrder::front_to_back&&order!=portable::WorldRenderOrder::back_to_front)
        throw std::runtime_error("librw world: invalid render order");
    std::vector<bool> seen(impl_->metadata.draws.size());
    for(const auto& sector:impl_->metadata.bsp_source->sectors){
        if(sector.firstDraw>seen.size()||sector.drawCount>seen.size()-sector.firstDraw)
            throw std::runtime_error("librw world: sector draw range exceeds resource");
        for(std::size_t i=sector.firstDraw;i<sector.firstDraw+sector.drawCount;++i){
            if(seen[i])throw std::runtime_error("librw world: overlapping sector draw bindings");
            seen[i]=true;
        }
    }
    for(bool value:seen)if(!value)throw std::runtime_error("librw world: draw missing from sectors");
    return std::make_unique<LibrwSceneWorldRenderer>(*this,layers,order);
}

const portable::SceneRenderStats& LibrwSceneRenderer::stats() const { return impl_->stats; }
std::shared_ptr<const portable::ClumpDistanceSource> LibrwSceneRenderer::DistanceSource() const {
    return impl_->native?impl_->native->DistanceSource():nullptr;
}

std::unique_ptr<portable::SceneRenderer> CreateLibrwSceneRenderer(rw::World& world) {
    return std::make_unique<LibrwSceneRenderer>(world);
}
std::unique_ptr<portable::SceneRenderer> CreateLibrwSceneRenderer(rw::World& world, std::shared_ptr<Pal4Pipeline> pipeline) {
    return std::make_unique<LibrwSceneRenderer>(world, std::move(pipeline));
}

} // namespace pal4::graphics
