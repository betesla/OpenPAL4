#include "core/mods/actorfx_context.h"
#include "core/characters/actor_dff_source.h"
#include "render/actor_cost.h"
#include "atomic_submission.h"
#include "render/vulkan/query_audit.h"
#include "render/vulkan/ray_casters.h"
#include "render/vulkan/directional_frame.h"
#include "render/vulkan/dynamic_receiver.h"
#ifdef PAL4_VULKAN_SCENE_INSPECTOR
#include "render/vulkan/skin_surface.h"
#endif
#include "skin_draw_run.h"
#include "native_skin_template.h"
#include "skin_cutout_group.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include "atomic_ambient.h"
#include "effect_pixel_center.h"
#if defined(__SWITCH__) || defined(__ANDROID__)
#include "atomic_clip_visibility.h"
#include "core/base/frame_profile.h"
#endif
#ifdef __SWITCH__
#include "core/base/queue_profile.h"
#endif
#include <rw.h>
#include "render/vulkan/ray_texels.h"
#include <stdexcept>
#include <limits>
#include <chrono>


namespace pal4::vulkan {
namespace {
// Adjacent ranges can share uploads, but never merge draws across a change
// of transform. Textures remain owned by the commands
// until the queue finishes, not by the temporary render material.
struct SkinRun {
    AtomicRaster* raster{};
    AtomicMesh mesh;
    SkinRows rows;
    std::vector<AtomicRaster::SkinTransform> transforms;
    void Reset() noexcept {
        transforms.clear();
        rows.clear();
        mesh.vertices.clear();mesh.indices.clear();mesh.batches.clear();
        raster=nullptr;
    }
    void Flush(){
        if(!raster)return;
        raster->DrawSkinRanges(mesh,transforms,rows);
        Reset();
    }
    void Append(AtomicRaster& target,const AtomicMesh& part,const std::array<float,16>& mvp,
                const SkinRows& palette,bool reducedDetail){
        if(std::none_of(part.batches.begin(),part.batches.end(),[](const auto& b){return b.indexCount!=0;}))return;
        if(raster!=&target ||
           rows.empty()!=palette.empty() || rows.size()+palette.size()>3u*65536u ||
           mesh.vertices.size()+part.vertices.size()>16384 || mesh.indices.size()+part.indices.size()>65536)
            Flush();
        raster=&target;
        if(transforms.empty() || std::memcmp(transforms.back().mvp.data(),mvp.data(),sizeof(float)*16)!=0)
            transforms.push_back({mesh.batches.size(),mvp});
        const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
        const auto start=static_cast<std::uint32_t>(mesh.indices.size());
        mesh.vertices.insert(mesh.vertices.end(),part.vertices.begin(),part.vertices.end());
        if(!palette.empty()){
            const auto first=static_cast<std::uint32_t>(rows.size()/3);
            if(first)for(std::size_t v=base;v<mesh.vertices.size();++v)
                for(auto& pair:mesh.vertices[v].lightUv)
                    pair=std::bit_cast<float>(std::bit_cast<std::uint32_t>(pair)+first*65537u);
            rows.insert(rows.end(),palette.begin(),palette.end());
        }
        for(auto index:part.indices)mesh.indices.push_back(base+index);
        for(auto batch:part.batches)if(batch.indexCount){
            batch.firstIndex+=start;
            // Smooth quality: resolve the solid layer then the soft edges of
            // one continuous material, rather than one pair per DFF fragment.
            if(reducedDetail && !palette.empty() && mesh.batches.size()>transforms.back().firstBatch &&
               batch.color[3]==1.f && batch.alphaCutoff==0.f &&
               AdjacentSkinMaterial(mesh.batches.back(),batch)){
                mesh.batches.back().indexCount+=batch.indexCount;
                continue;
            }
            mesh.batches.push_back(batch);
        }
    }
};
thread_local SkinRun* currentSkinRun{};
}
void DrawSkinRun(const std::function<void()>& draws){
    if(currentSkinRun)currentSkinRun->Flush();
    // Keep the bounded upload vectors between queue runs. Nested runs must
    // not alias the caller, and exceptions must release all borrowed data.
    static thread_local SkinRun scratch;
    SkinRun nested;
    auto& run=currentSkinRun?nested:scratch;
    struct Restore {SkinRun* previous;~Restore(){currentSkinRun->Reset();currentSkinRun=previous;}} restore{currentSkinRun};
    currentSkinRun=&run;
    ScopedSceneRasterState state(true);
    draws();
    run.Flush();
}
namespace { thread_local VulkanStaticPreparationStats prepStats{};
thread_local std::weak_ptr<void> staticLease;thread_local const void* staticKey{};thread_local std::size_t staticMesh=std::numeric_limits<std::size_t>::max();
void SetStaticPose(AtomicMesh& mesh,rw::Atomic& atomic){
    auto* frame=atomic.getFrame();
    const auto* transform=frame?frame->getLTM():nullptr;
    if(!transform)throw std::logic_error("static atomic frame unavailable");
    mesh.objectToWorld={transform->right.x,transform->right.y,transform->right.z,0,
        transform->up.x,transform->up.y,transform->up.z,0,transform->at.x,transform->at.y,transform->at.z,0,
        transform->pos.x,transform->pos.y,transform->pos.z,1};
}
}
// Keep one TLS slot for the whole material, including nested callbacks.
thread_local ScopedAtomicLightmap::State ScopedAtomicLightmap::current_{};
ScopedAtomicLightmap::ScopedAtomicLightmap(rw::Texture* texture,std::array<float,4> scale,float cutoff,int blend,int culling,bool sky,bool uvAlreadyApplied)
    :previous_(current_) {
    current_={texture,scale,cutoff,blend,culling,sky,uvAlreadyApplied};
}
ScopedAtomicLightmap::~ScopedAtomicLightmap(){current_=previous_;}
ScopedStaticAtomic::ScopedStaticAtomic(std::weak_ptr<void> lease):previous_(staticLease),previousKey_(staticKey),previousMesh_(staticMesh){staticLease=std::move(lease);staticKey=nullptr;staticMesh=std::numeric_limits<std::size_t>::max();}
ScopedStaticAtomic::ScopedStaticAtomic(std::weak_ptr<void> lease,const void* key,std::size_t meshIndex):previous_(staticLease),previousKey_(staticKey),previousMesh_(staticMesh){staticLease=std::move(lease);staticKey=key;staticMesh=meshIndex;}
ScopedStaticAtomic::~ScopedStaticAtomic(){staticLease=std::move(previous_);staticKey=previousKey_;staticMesh=previousMesh_;}
VulkanStaticPreparationStats LastVulkanStaticPreparationStats() noexcept{return prepStats;}
void ResetVulkanStaticPreparationStats() noexcept{prepStats={};}
void SetVulkanStaticPreparationStages(double wait,double bsp,double dff) noexcept{prepStats.waitMs=wait;prepStats.bspMs=bsp;prepStats.dffMs=dff;}
#ifdef __SWITCH__
void AtomicSubmission::BeginStaticPreparation(){raster_.BeginStaticPreparation();}
bool AtomicSubmission::PrimeStaticMesh(rw::Atomic& atomic,const void* key,const std::shared_ptr<void>& lease,
                                       std::optional<std::size_t> meshIndex,const AtomicMesh* prepared){
    if(!key || !lease)throw std::invalid_argument("static preparation needs a key and lease");
    if(const auto found=staticMeshes_.find(key);found!=staticMeshes_.end() && found->second.lease.lock()==lease){
        const auto start=std::chrono::steady_clock::now();
        const bool admitted=raster_.PrimeStaticMesh(found->second.mesh,key,lease);
        prepStats.gpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if(admitted)++prepStats.admitted;else ++prepStats.rejected;return admitted;
    }
    const auto cpuStart=std::chrono::steady_clock::now();
    AtomicMesh source;
    if(!prepared){source=CopyStaticAtomic(atomic);prepared=&source;}
    AtomicMesh value;
    if(meshIndex){
        if(*meshIndex>=prepared->batches.size())throw std::logic_error("static preparation mesh index unavailable");
        auto batch=prepared->batches[*meshIndex];
        if(std::size_t(batch.firstIndex)+batch.indexCount>prepared->indices.size())throw std::logic_error("static preparation indices invalid");
        value.vertices=prepared->vertices;value.objectToWorld=prepared->objectToWorld;
        value.indices.assign(prepared->indices.begin()+batch.firstIndex,prepared->indices.begin()+batch.firstIndex+batch.indexCount);
        batch.firstIndex=0;value.batches.push_back(batch);
    }else value=*prepared;
    replacedUvComponents_+=PrepareFiniteUvs(value);++prepStats.converted;
    prepStats.cpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-cpuStart).count();
    if(value.vertices.empty() || value.indices.empty()){++prepStats.rejected;return false;}
    const auto gpuStart=std::chrono::steady_clock::now();
    const bool admitted=raster_.PrimeStaticMesh(value,key,lease);
    prepStats.gpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-gpuStart).count();
    if(!admitted){++prepStats.rejected;return false;}
    staticLeaseTracker_.Track(lease);
    auto [entry,inserted]=staticMeshes_.try_emplace(key);
    if(!inserted && entry->second.lease.lock()!=lease)entry->second={};
    entry->second.lease=lease;entry->second.mesh=std::move(value);++prepStats.admitted;return true;
}
#endif

rw::vulkan::AtomicSubmission AtomicSubmission::Callback() noexcept {
    return {this, &AtomicSubmission::Submit};
}

#if defined(__SWITCH__) || defined(__ANDROID__)
bool AtomicSubmission::TrySubmitCachedScene(rw::Atomic& atomic,const std::shared_ptr<void>& lease,const void* key,std::size_t mesh,
                                           const std::array<std::uint8_t,4>& color){
    if(!rw::engine || !key || !rw::engine->vulkanSubmission.hostContext ||
       rw::engine->vulkanSubmission.submitAtomic!=&AtomicSubmission::Submit)return false;
    auto* self=static_cast<AtomicSubmission*>(rw::engine->vulkanSubmission.hostContext);
    if(!lease)return false;
    self->PrepareFrame();
    const auto entry=self->staticMeshes_.find(key);
    if(entry==self->staticMeshes_.end() || entry->second.lease.lock()!=lease)return false;
    auto& cached=entry->second.mesh;
    if(cached.batches.size()!=1 || mesh>=atomic.geometry->meshHeader->numMeshes)
        throw std::logic_error("cached DFF mesh index unavailable");
    const auto* material=atomic.geometry->meshHeader->getMeshes()[mesh].material;
    if(!material)throw std::logic_error("static DFF material unavailable");
    SetStaticPose(cached,atomic);
    cached.batches[0].color={color[0]/255.f,color[1]/255.f,color[2]/255.f,color[3]/255.f};
    cached.batches[0].texture=material->texture;
    if(key!=atomic.geometry)++self->staticDffCacheHits_;
#ifdef __ANDROID__
    self->DrawMesh(cached,key,lease,false,&entry->second.clip);
#else
    self->DrawMesh(cached,key,lease);
#endif
    return true;
}
#endif

void AtomicSubmission::PrepareFrame(){
    if (device_) {
        const auto frame=device_->info().framesBegun;
        if (!frame) throw std::logic_error("Vulkan atomic requires an active frame");
        if (frame!=preparedFrame_) {
            raster_.Begin();
            preparedFrame_=frame;
            {
#if defined(__SWITCH__) || defined(__ANDROID__)
                portable::profile::Scope timing("vulkan.static.cpu_collect");
                if(staticLeaseTracker_.RemoveExpired())
#endif
                {
                    for(auto it=staticMeshes_.begin();it!=staticMeshes_.end();){
                        if(it->second.lease.expired())it=staticMeshes_.erase(it);else ++it;
                    }
                }
            }
        }
        SetViewProjection(CurrentViewProjection(*device_));
    }
    if (!hasViewProjection_) throw std::logic_error("Vulkan view-projection is not set");
}

void AtomicSubmission::Submit(void* context, rw::Atomic* atomic, rw::vulkan::AtomicPipeline pipeline) {
    if (!context || !atomic) throw std::invalid_argument("invalid Vulkan atomic submission");
    if(pipeline==rw::vulkan::AtomicPipeline::MatFX && atomic->geometry && rw::Skin::get(atomic->geometry))
        throw std::logic_error("Vulkan MatFX skinned atomic requires its skin pipeline");
    auto& self = *static_cast<AtomicSubmission*>(context);
    self.PrepareFrame();
    auto& costs=actorcost::sample;
    const bool nativeSkin=actorcost::active && portable::actorfx::current && pipeline==rw::vulkan::AtomicPipeline::Skin && self.device_;
    if(nativeSkin)costs.begin(self.device_->info().framesBegun);
    const bool measure=nativeSkin && costs.enabled;
    actorcost::Timer whole(measure,costs.submitNs);
    const auto lease=staticLease.lock();const void* key=lease && pipeline==rw::vulkan::AtomicPipeline::Default ? (staticKey?staticKey:atomic->geometry) : nullptr;
    AtomicMesh dynamicMesh;AtomicMesh* selected=&dynamicMesh;
    if(key){
        auto found=self.staticMeshes_.find(key);
        if(found!=self.staticMeshes_.end() && found->second.lease.lock()!=lease)self.staticMeshes_.erase(found);
        auto [entry,created]=self.staticMeshes_.try_emplace(key);
        if(!created && staticKey)++self.staticDffCacheHits_;
        if(created){try{
#if defined(__SWITCH__) || defined(__ANDROID__)
            self.staticLeaseTracker_.Track(lease);
#endif
            entry->second.lease=lease;entry->second.mesh=CopyStaticAtomic(*atomic);
            if(staticKey){if(staticMesh>=entry->second.mesh.batches.size())throw std::logic_error("static DFF mesh index unavailable");
                const auto selectedBatch=entry->second.mesh.batches[staticMesh];entry->second.mesh.batches={selectedBatch};}
            self.replacedUvComponents_+=PrepareFiniteUvs(entry->second.mesh);}catch(...){self.staticMeshes_.erase(entry);throw;}}
        selected=&entry->second.mesh;
        if(selected->batches.size()!=1)throw std::logic_error("static scene cache requires one material batch");
        const auto materialIndex=staticKey?staticMesh:0;
        if(materialIndex>=atomic->geometry->meshHeader->numMeshes)throw std::logic_error("static material index unavailable");
        const auto* material=atomic->geometry->meshHeader->getMeshes()[materialIndex].material;
        // The mesh is immutable; the frame is not. Always use the current LTM.
        SetStaticPose(*selected,*atomic);
        if(!material)throw std::logic_error("static BSP material unavailable");
        const auto& color=material->color;
        selected->batches[0].color={color.red/255.f,color.green/255.f,color.blue/255.f,color.alpha/255.f};
        selected->batches[0].texture=material->texture;
    }else{
        const auto camera=self.device_?self.device_->observedCamera():std::optional<portable::RenderCamera>{};
        const auto ambient=self.device_?CurrentAmbientLight(*self.device_):std::array<float,4>{};
        const auto* cameraPtr=camera?&*camera:nullptr;
        if(pipeline==rw::vulkan::AtomicPipeline::Skin){
#ifdef __SWITCH__
            const bool profiling=portable::profile::active;const auto started=profiling?portable::profile::Now():0.0;
#endif
            actorcost::Timer preparation(measure,costs.skinNs);
            self.skinRows_.clear();
            const bool gpu=currentSkinRun && !ScopedAtomicLightmap::current_.texture && !ScopedAtomicLightmap::current_.sky && !self.effectViewport_[0] &&
                !(portable::actorfx::current && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current));
            if(gpu && !ScopedAtomicAmbient::Active()){
                if(const auto* source=ScopedNativeSkin::Current(*atomic);
                   source && PrepareNativeSkin(*source,self.skinRows_)){
                    self.replacedUvComponents_+=source->storage.repairedUvs;
                    preparation.stop();
                    self.DrawMesh(source->storage.mesh,nullptr,{},true);
                    return;
                }
            }
            PrepareSkinAtomic(*atomic,self.skinScratch_,cameraPtr,&ambient,gpu?&self.skinRows_:nullptr);
            selected=&self.skinScratch_;
#ifdef __SWITCH__
            if(profiling)portable::profile::actor_skin_ms+=portable::profile::Now()-started;
#endif
        }else dynamicMesh=pipeline==rw::vulkan::AtomicPipeline::MatFX ? CopyUvMatFxAtomic(*atomic,!ScopedAtomicLightmap::current_.uvOverride,cameraPtr,&ambient) : CopyStaticAtomic(*atomic);
        // Rigid objects also use the Skin pipeline. Apply the current
        // world's ambient to the upload copy only, never to shadow masks.
        if(ScopedAtomicAmbient::Active() && self.device_ && !IsShadowMaskPass(*self.device_)){
            const auto& geometry=*atomic->geometry;
            constexpr auto lit=rw::Geometry::PRELIT|rw::Geometry::LIGHT;
            if((geometry.flags&lit)==lit && geometry.colors){
                const auto* meshes=geometry.meshHeader->getMeshes();
                ApplyAtomicAmbient(*selected,ambient,[&](std::size_t i){
                    return meshes[i].material->surfaceProps.ambient;
                });
            }
        }
        if(selected==&self.skinScratch_ && !self.skinRows_.empty()){
            // lightUv contains integer pairs, including legal NaN bit patterns.
            for(auto& vertex:selected->vertices)for(auto& uv:vertex.uv)
                if(!std::isfinite(uv)){uv=0.f;++self.replacedUvComponents_;}
        }else self.replacedUvComponents_+=PrepareFiniteUvs(*selected);
    }
    // The original skin pass uses ALPHAGREATER with a reference of zero.
    // Blending alone does not prevent transparent texels from writing depth.
    self.DrawMesh(*selected,key,lease,pipeline==rw::vulkan::AtomicPipeline::Skin);
}

namespace {
// RGBA8 is the same CPU view as AtomicRaster::CreateTexture. No GPU readback.
// The first dynamic caster path approximates cutouts per triangle, not per ray.
bool CastOpaque(const AtomicBatch& batch,const AtomicVertex& a,const AtomicVertex& b,const AtomicVertex& c){
    if(!batch.texture || batch.blend==0)return true;
    auto* tex=batch.texture;
    const auto* r=tex->raster;
    if(!r || !r->pixels || r->depth!=32 || r->format!=rw::Raster::C8888 ||
       (r->privateFlags&rw::Raster::PRIVATELOCK_WRITE) || r->width<=0 || r->height<=0 ||
       r->stride<4ll*r->width)return false;
    auto pixel=[](float x,int extent,bool wrap){
        if(!std::isfinite(x))return -1;
        x=wrap?x-std::floor(x):std::clamp(x,0.f,1.f);
        return std::min(extent-1,static_cast<int>(x*extent));
    };
    auto x=pixel((a.uv[0]+b.uv[0]+c.uv[0])/3.f,r->width,tex->getAddressU()==rw::Texture::WRAP);
    auto y=pixel((a.uv[1]+b.uv[1]+c.uv[1])/3.f,r->height,tex->getAddressV()==rw::Texture::WRAP);
    return x>=0 && y>=0 && r->pixels[std::size_t(y)*r->stride+std::size_t(x)*4+3]>=192;
}
}
void AtomicSubmission::DrawMesh(AtomicMesh& mesh,const void* key,const std::shared_ptr<void>& lease,bool skin,[[maybe_unused]] StaticClipResult* clip){
    const auto& lightState=ScopedAtomicLightmap::current_;
    auto& costs=actorcost::sample;
    const bool measure=actorcost::active && skin && portable::actorfx::current && device_ && costs.enabled;
    if(measure){
        ++costs.draws;costs.vertices+=mesh.vertices.size();costs.triangles+=mesh.indices.size()/3;
        if(!skinRows_.empty())++costs.packed;
    }
    const float alphaCutoff=lightState.cutoff>=0.f?lightState.cutoff:(skin?0.f:-1.f);
    for(auto& batch:mesh.batches){batch.alphaCutoff=alphaCutoff;batch.blend=lightState.blend;batch.culling=device_ && lightState.culling ? 3-lightState.culling : lightState.culling;batch.sky=lightState.sky;batch.lightTexture=lightState.texture;
        if(batch.environment && lightState.texture)throw std::logic_error("Vulkan environment and lightmap samplers cannot be combined");
        if(batch.environment && batch.sky)throw std::logic_error("Vulkan environment sky is unsupported");
        if(lightState.texture){
            for(unsigned i=0;i<4;++i)batch.color[i]*=lightState.scale[i];}}
    std::array<float, 16> mvp{};
    for (unsigned column = 0; column < 4; ++column)
        for (unsigned row = 0; row < 4; ++row)
            for (unsigned k = 0; k < 4; ++k)
                mvp[column * 4 + row] += viewProjection_[k * 4 + row] * mesh.objectToWorld[column * 4 + k];
    ApplyEffectPixelCenter(mvp,effectViewport_[0],effectViewport_[1]);
#if defined(__SWITCH__) || defined(__ANDROID__)
    // Scripted cameras can leave most of the world inside the RW bounds.
    // Test the exact submitted MVP, never a shadow or offscreen projection.
    if(device_ &&
#ifdef __SWITCH__
       !lease &&
#endif
       !lightState.sky && !SelectedRenderTarget(*device_) &&
       !IsShadowMaskPass(*device_)){
        if(skin && !skinRows_.empty()){
            if(OutsideClip(mesh.vertices,mvp,[&](const AtomicVertex& v){
                return SkinCoveragePosition(v,skinRows_);
            }))return;
        }else if(clip?clip->Outside(mesh.vertices,mvp):AtomicOutsideClip(mesh.vertices,mvp))return;
    }
#endif
    if(!staticBspDraw && !effectViewport_[0] && !lightState.sky && device_){
        if(auto* dst=raster_.DynamicCasters()){
            using Rows=std::span<const std::array<float,4>>;
            const auto& output=skin?dst->actors:dst->objects;
            const auto mark=output.size();
            ray::gather(*dst,mesh,skin,skin?Rows(skinRows_):Rows{},CastOpaque,
                        [](const AtomicBatch& b){return ray::texels(b.texture);});
            // Gather has already filtered alpha and rolled back failed batches.
            if(queryaudit::capture && mark!=output.size()){
                const auto* identity=portable::actorfx::current;
                if(identity && identity->source)
                    queryaudit::capture->appendOwned(dst,skin,mark,output.size(),identity->source->bytes,identity->atomic,identity->source);
                else queryaudit::capture->append(dst,skin,mark,output.size(),{},0);
            }
        }
    }
#ifdef PAL4_VULKAN_SCENE_INSPECTOR
    // Pose once, then use one and the same upload for the material pass and
    // its EQUAL-depth receivers. Never mutate a cached mesh, LTM or palette.
    auto& context=receivers::current;
    if((context.host || portable::skin::lookup) && !staticBspDraw && device_ && !effectViewport_[0] && !lightState.sky &&
       !SelectedRenderTarget(*device_) && !IsShadowMaskPass(*device_)){
        const bool shading=portable::skin::lookup &&
            context.material.fits(mesh.indices.size(),mesh.vertices.size(),mesh.batches.size()) &&
            std::none_of(mesh.batches.begin(),mesh.batches.end(),[](const AtomicBatch& b){
                return b.indexCount && (b.environment || b.lightTexture);
            }) && std::any_of(mesh.batches.begin(),mesh.batches.end(),[](const AtomicBatch& b){
                return b.indexCount && portable::skin::resolve(b.texture);
            });
        const bool receives=context.host && std::any_of(mesh.batches.begin(),mesh.batches.end(),[](const AtomicBatch& b){
           return b.indexCount && !b.environment && b.color[3]>=1.f && (b.blend<=0 || b.alphaCutoff==0.f);
       });
        const auto fits=[&](const receivers::Group& group){
            return group.budgets[skin].fits(mesh.indices.size(),mesh.vertices.size(),mesh.batches.size());
        };
        const unsigned mask=(receives && fits(context.sun)?1u:0u)|
                            (receives && fits(context.points)?2u:0u)|(shading?4u:0u);
        if(mask){
            actorcost::Timer poseTime(measure,costs.poseNs);
            // Only recycle the transient working copy, never geometry, colours,
            // palette, transforms, visibility or prepared normals. Avoid retaining
            // scene/large user geometry and give reentrant draws their own copy.
            static thread_local AtomicMesh scratch;
            static thread_local bool borrowed{};
            const bool useScratch=actorcost::active && skin && portable::actorfx::current && !borrowed &&
                mesh.vertices.size()<=16384 && mesh.indices.size()<=65536 && mesh.batches.size()<=256;
            AtomicMesh local;
            auto& posed=useScratch?scratch:local;
            struct RestorePose{
                AtomicMesh& copy;bool& busy;bool used;
                ~RestorePose(){
                    if(!used)return;
                    if(copy.vertices.capacity()>16384 || copy.indices.capacity()>65536 || copy.batches.capacity()>256)
                        copy=AtomicMesh{};
                    else {copy.vertices.clear();copy.indices.clear();copy.batches.clear();}
                    busy=false;
                }
            } releasePose{posed,borrowed,useScratch};
            if(useScratch)borrowed=true;
            receivers::Envelope bounds;
            try{
                posed=mesh;
                const auto palette=skin?std::span<const std::array<float,4>>(skinRows_):
                                        std::span<const std::array<float,4>>{};
                for(auto& vertex:posed.vertices){
                    vertex.position=ray::transform(SkinCoveragePosition(vertex,palette),mesh.objectToWorld);
                    if(!palette.empty()){vertex.lightUv={};vertex.environmentColor={};}
                    bounds.add(vertex.position);
                }
                posed.objectToWorld={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
                if(shading && !surface::prepare(posed))posed.vertices.clear();
            }catch(...){posed.vertices.clear();}
            poseTime.stop();
            if(!posed.vertices.empty()){
                if(measure && shading)++costs.shaded;
                if(currentSkinRun)currentSkinRun->Flush();
                auto registerObject=[&](receivers::Group& group){
                    group.budgets[skin].take(mesh.indices.size(),mesh.vertices.size(),mesh.batches.size());
                    const int index=group.hulls.offer(bounds,skin,posed,group.publish!=nullptr);
                    if(index>=0 && group.audit){
                        auto& item=(*group.audit)[static_cast<unsigned>(index)];
                        item={};item.low=bounds.low;item.high=bounds.high;
                        const auto* actor=portable::actorfx::current;
                        if(actor && actor->source){
                            std::uint64_t hash=14695981039346656037ull;
                            for(const auto byte:actor->source->bytes){hash^=byte;hash*=1099511628211ull;}
                            item.asset=hash;item.atomic=static_cast<std::uint32_t>(actor->atomic);
                        }
                    }
                };
                if(mask&1u)registerObject(context.sun);
                if(mask&2u)registerObject(context.points);
                if(shading)context.material.take(mesh.indices.size(),mesh.vertices.size(),mesh.batches.size());
                receivers::Draw receiving(mask,skin);
                actorcost::Timer recordTime(measure,costs.recordNs);
                raster_.Draw(posed,viewProjection_);
                return;
            }
        }
    }
#endif
    if(currentSkinRun){
        if(skin && !(portable::actorfx::current && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current)) &&
           mesh.vertices.size()<=4096 && !mesh.indices.empty() &&
           mesh.indices.size()<=16384 && !effectViewport_[0] && !lightState.sky){
            currentSkinRun->Append(raster_,mesh,mvp,skinRows_,reduceDetail_);
            return;
        }
        currentSkinRun->Flush();
    }
    if(key)raster_.DrawStatic(mesh,mvp,key,lease);else raster_.Draw(mesh,mvp);
}
}
