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
#ifdef PAL4_VULKAN_STATIC_CACHE
#include "atomic_clip_visibility.h"
#include "core/base/frame_profile.h"
#endif
#ifdef __SWITCH__
#include "core/base/queue_profile.h"
#include "core/base/actor_submission_profile.h"
#include "static_scene_vertices.h"
#include "static_foliage.h"
#include "skin_range_cache.h"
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
#ifdef __SWITCH__
    SkinClipTransform clip;
    SkinRangeCache cache;
    bool streamSorted{};
#endif
    AtomicMesh mesh;
    SkinRows rows;
    std::vector<AtomicRaster::SkinTransform> transforms;
    void Reset() noexcept {
#ifdef __SWITCH__
        cache.Release(mesh,false);
#endif
        transforms.clear();
        rows.clear();
        mesh.vertices.clear();mesh.indices.clear();mesh.batches.clear();
        raster=nullptr;
    }
    void Flush(){
        if(!raster)return;
#ifdef __SWITCH__
        auto lease=cache.Finish(mesh);
        auto* stats=portable::profile::ActorStats();
        if(stats){
            ++stats->skinRuns;
            stats->runBatches+=mesh.batches.size();
            stats->runVertices+=mesh.vertices.size();
            stats->runIndices+=mesh.indices.size();
            stats->runBones+=rows.size()/3;
        }
        const auto start=stats?portable::profile::Now():0.;
        raster->DrawSkinRanges(mesh,transforms,rows,lease);
        cache.Release(mesh,true);
        if(stats)stats->runDrawMs+=portable::profile::Now()-start;
#else
        raster->DrawSkinRanges(mesh,transforms,rows);
#endif
        Reset();
    }
    void CopyBindGeometry(const AtomicMesh& part,std::uint32_t base,std::uint32_t start){
        const auto first=static_cast<std::uint32_t>(rows.size()/3);
        // Rebase the two packed pairs while writing the run. Do not read
        // the temporary upload back a second time just to update two words.
        if(first){
            const auto end=base+part.vertices.size();
            if(end>mesh.vertices.capacity())mesh.vertices.reserve(std::min<std::size_t>(16384,std::max(end,mesh.vertices.capacity()*2)));
            for(const auto& original:part.vertices){
                auto& vertex=mesh.vertices.emplace_back(original);
                for(auto& pair:vertex.lightUv)
                    pair=std::bit_cast<float>(std::bit_cast<std::uint32_t>(pair)+first*65537u);
            }
        }else mesh.vertices.insert(mesh.vertices.end(),part.vertices.begin(),part.vertices.end());
        mesh.indices.resize(start+part.indices.size());
        std::transform(part.indices.begin(),part.indices.end(),mesh.indices.begin()+start,[base](auto i){return base+i;});
    }
    void Append(AtomicRaster& target,const AtomicMesh& part,const std::array<float,16>& mvp,
                std::span<const std::array<float,4>> palette,bool reducedDetail,[[maybe_unused]] std::uint64_t id){
        if(std::none_of(part.batches.begin(),part.batches.end(),[](const auto& b){return b.indexCount!=0;}))return;
#ifdef __SWITCH__
        if(streamSorted)id=0;
        if(cache.Active()!=bool(id) || (id && !transforms.empty() && transforms.back().mvp!=mvp))
            Flush();
        const auto nv=cache.Vertices(mesh),ni=cache.Indices(mesh);
#else
        const auto nv=mesh.vertices.size(),ni=mesh.indices.size();
#endif
        if(raster!=&target ||
           rows.empty()!=palette.empty() || rows.size()+palette.size()>3u*65536u ||
           nv+part.vertices.size()>16384 || ni+part.indices.size()>65536)
            Flush();
#ifdef __SWITCH__
        auto* stats=portable::profile::ActorStats();
        const auto begin=stats?portable::profile::Now():0.;
        if(id && !cache.Active())cache.Begin(mesh,id);
#endif
        raster=&target;
        if(transforms.empty() || std::memcmp(transforms.back().mvp.data(),mvp.data(),sizeof(float)*16)!=0)
            transforms.push_back({mesh.batches.size(),mvp});
#ifdef __SWITCH__
        const auto base=static_cast<std::uint32_t>(cache.Vertices(mesh));
        const auto start=static_cast<std::uint32_t>(cache.Indices(mesh));
        const bool copy=!id || !cache.Match(mesh,id,palette.size(),part);
#else
        const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
        const auto start=static_cast<std::uint32_t>(mesh.indices.size());
        constexpr bool copy=true;
#endif
        if(copy)CopyBindGeometry(part,base,start);
        if(!palette.empty())rows.insert(rows.end(),palette.begin(),palette.end());
        for(auto batch:part.batches)if(batch.indexCount){
            batch.firstIndex+=start;
            // Smooth quality or distant skin: resolve solid then soft edges of
            // one continuous material, rather than one pair per DFF fragment.
            if(reducedDetail && !palette.empty() && mesh.batches.size()>transforms.back().firstBatch &&
               batch.color[3]==1.f && batch.alphaCutoff==0.f &&
               AdjacentSkinMaterial(mesh.batches.back(),batch)){
                mesh.batches.back().indexCount+=batch.indexCount;
                continue;
            }
            mesh.batches.push_back(batch);
        }
#ifdef __SWITCH__
        if(stats)stats->runBuildMs+=portable::profile::Now()-begin;
#endif
    }
};
thread_local SkinRun* currentSkinRun{};
}
#ifdef __SWITCH__
// Sorting very fragmented actors interleaves transforms. Once encountered,
// pack the rest of this queue run into transient pages. Switching back and
// forth at each part would force a flush and a palette bind for every part.
void StreamSortedSkinRun() noexcept {
    if(currentSkinRun)currentSkinRun->streamSorted=true;
}
#endif
void DrawSkinRun(const std::function<void()>& draws){
    if(currentSkinRun)currentSkinRun->Flush();
    // Keep the bounded upload vectors between queue runs. Nested runs must
    // not alias the caller, and exceptions must release all borrowed data.
    static thread_local SkinRun scratch;
    std::optional<SkinRun> nested;
    auto& run=currentSkinRun?nested.emplace():scratch;
#ifdef __SWITCH__
    run.streamSorted=false;
#endif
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
namespace { thread_local FoliageStats foliageStats; }
FoliageStats LastFoliageStats() noexcept {return foliageStats;}
void AtomicSubmission::BeginStaticPreparation(){raster_.BeginStaticPreparation();}
bool AtomicSubmission::PrimeStaticMesh(rw::Atomic& atomic,const void* key,const std::shared_ptr<void>& lease,
                                       std::optional<std::size_t> meshIndex,const AtomicMesh* prepared,
                                       rw::Texture* bspLightmap,BspCoverageBuilder* coverage,BspPacketBounds* bounds){
    if(bounds)bounds->ready=false;
    if(!key || !lease)throw std::invalid_argument("static preparation needs a key and lease");
    // The live material can change while its cached vertex slice stays valid.
    // Never dereference a texture pointer retained by the slice.
    if(auto* header=atomic.geometry?atomic.geometry->meshHeader:nullptr){
        auto* meshes=header->getMeshes();
        for(std::size_t i=0;i<header->numMeshes;++i){
            if(meshIndex && i!=*meshIndex)continue;
            if(meshes[i].numIndices && meshes[i].material)
                raster_.PrimeStaticTexture(meshes[i].material->texture,!meshIndex && bspLightmap);
        }
        if(bspLightmap)raster_.PrimeStaticTexture(bspLightmap);
    }
    if(const auto found=staticMeshes_.find(key);found!=staticMeshes_.end() && found->second.lease.lock()==lease){
        const auto start=std::chrono::steady_clock::now();
        const bool admitted=raster_.PrimeStaticMesh(found->second.mesh,key,lease);
        if(bounds && admitted && !meshIndex && !found->second.staticProp)
            bounds->Prepare(found->second.mesh.vertices);
        prepStats.gpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if(admitted)++prepStats.admitted;else ++prepStats.rejected;return admitted;
    }
    const auto cpuStart=std::chrono::steady_clock::now();
    AtomicMesh value;
    if(meshIndex){
        AtomicMesh source;
        if(!prepared){source=CopyStaticAtomic(atomic);prepared=&source;}
        if(*meshIndex>=prepared->batches.size())throw std::logic_error("static preparation mesh index unavailable");
        auto batch=prepared->batches[*meshIndex];
        if(std::size_t(batch.firstIndex)+batch.indexCount>prepared->indices.size())throw std::logic_error("static preparation indices invalid");
        value.vertices=prepared->vertices;value.objectToWorld=prepared->objectToWorld;
        value.indices.assign(prepared->indices.begin()+batch.firstIndex,prepared->indices.begin()+batch.firstIndex+batch.indexCount);
        batch.firstIndex=0;value.batches.push_back(batch);
    }else if(prepared)value=*prepared;
    else value=CopyStaticAtomic(atomic);
    replacedUvComponents_+=PrepareFiniteUvs(value);++prepStats.converted;
    if(meshIndex)prepStats.dffVertices+=value.vertices.size();
    CompactStaticSceneVertices(value);
    if(meshIndex)prepStats.dffUniqueVertices+=value.vertices.size();
    prepStats.cpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-cpuStart).count();
    if(value.vertices.empty() || value.indices.empty()){++prepStats.rejected;return false;}
    const auto gpuStart=std::chrono::steady_clock::now();
    const bool admitted=raster_.PrimeStaticMesh(value,key,lease);
    prepStats.gpuMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-gpuStart).count();
    if(!admitted){++prepStats.rejected;return false;}
    staticLeaseTracker_.Track(lease);
    auto [entry,inserted]=staticMeshes_.try_emplace(key);
    if(!inserted && entry->second.lease.lock()!=lease)entry->second={};
    entry->second.lease=lease;entry->second.mesh=std::move(value);
    entry->second.leaseAddress=lease.get();
    entry->second.staticProp=meshIndex.has_value();
    const auto& mesh=entry->second.mesh;
    if(meshIndex)entry->second.card=DuplicateCard::Prepare(mesh);
    entry->second.solidVertices=std::all_of(mesh.vertices.begin(),mesh.vertices.end(),
        [](const auto& v){return v.color[3]==1.f;});
    if(coverage && !meshIndex && entry->second.solidVertices)
        entry->second.coverage=coverage->Prepare(mesh,bspLightmap);
    if(bounds && !meshIndex)bounds->Prepare(mesh.vertices);
    ++prepStats.admitted;return true;
}

void AtomicSubmission::PrefetchStaticMesh(const void* key,const StaticMeshHint& hint) noexcept {
    // No map walk, pose query or texture access ahead of the actual draw.
    if(auto* entry=staticMeshes_.Hinted(key,hint)){
        __builtin_prefetch(entry);
        __builtin_prefetch(entry->mesh.batches.data());
        __builtin_prefetch(&entry->leaseAddress);
        __builtin_prefetch(&entry->coverage);
        raster_.PrefetchStaticBuffer(key,entry->bufferHint);
    }
}
#endif

rw::vulkan::AtomicSubmission AtomicSubmission::Callback() noexcept {
    return {this, &AtomicSubmission::Submit};
}

#ifdef __SWITCH__
bool AtomicSubmission::TrySubmitBsp(rw::Atomic& atomic,const std::shared_ptr<void>& lease,
        const void* key,StaticMeshHint& hint,const BspPacketBounds& bounds,
        const std::array<std::uint8_t,4>& color,rw::Texture* light,const std::array<float,4>& scale,
        float cutoff,int blend,int culling){
    auto* run=StaticSceneRun::Current();
    if(!bounds.ready || !run || currentSkinRun || !device_ || effectViewport_[0] ||
       !rw::engine || rw::engine->vulkanSubmission.hostContext!=this ||
       rw::engine->vulkanSubmission.submitAtomic!=&AtomicSubmission::Submit ||
       !key || atomic.geometry!=key || !atomic.geometry->meshHeader ||
       atomic.geometry->meshHeader->numMeshes!=1 || atomic.renderCB!=rw::Atomic::defaultRenderCB)
        return false;
    const auto* driver=rw::engine->driver[rw::PLATFORM_VULKAN];
    if(!driver || atomic.getPipeline()!=driver->defaultPipeline)return false;
    run->PrepareFor(this,[this]{
        PrepareFrame();
        return IsMainColorPass(*device_);
    });
    if(!run->MainTarget())return false;
    auto* frame=atomic.getFrame();
    const auto* ltm=frame?frame->getLTM():nullptr;
    if(!ltm || !BspPacketView::Identity(*ltm))return false;
    auto* entry=staticMeshes_.Resolve(key,&hint);
    if(!entry || !SameStaticLease(entry->lease,entry->leaseAddress,lease) || entry->staticProp ||
       entry->mesh.batches.size()!=1 || entry->mesh.batches.front().environment)return false;
    const auto* material=atomic.geometry->meshHeader->getMeshes()[0].material;
    if(!material)return false;
    // SetViewProjection invalidates this product, including after nested RW
    // callbacks. Do not substitute the raw VP (signed zeros can differ).
    if(!bspView_.Ready())bspView_.Set(ProjectAtomic(viewProjection_,BspPacketView::identity));
    if(!bspView_.Ready())return false;
    if(bspView_.Outside(bounds))return true;

    // Same single-batch state as DrawMesh, without rewriting the pose,
    // installing a TLS lightmap override or scanning the static clip cache.
    auto& batch=entry->mesh.batches.front();
    if(color==std::array<std::uint8_t,4>{255,255,255,255})batch.color={1,1,1,1};
    else batch.color={color[0]/255.f,color[1]/255.f,color[2]/255.f,color[3]/255.f};
    batch.texture=material->texture;
    batch.lightTexture=light;
    if(light)for(unsigned i=0;i<4;++i)batch.color[i]*=scale[i];
    batch.alphaCutoff=cutoff>=0.f?cutoff:-1.f;
    batch.blend=blend;
    batch.culling=culling?3-culling:0;
    batch.sky=false;
    StaticDrawInfo info;
    info.solidVertices=entry->solidVertices;
    info.worldDiffuse=true;
    info.bufferHint=&entry->bufferHint;
    info.coveredBsp=entry->coverage.Matches(batch);
    raster_.DrawStatic(entry->mesh,bspView_.mvp,key,lease,info);
    return true;
}
#endif

#ifdef PAL4_VULKAN_STATIC_CACHE
bool AtomicSubmission::TrySubmitCachedScene(rw::Atomic& atomic,const std::shared_ptr<void>& lease,const void* key,std::size_t mesh,
                                           const std::array<std::uint8_t,4>& color,[[maybe_unused]] const FoliageSlot* foliage,
                                           [[maybe_unused]] StaticMeshHint* hint){
    if(!rw::engine || !key || !rw::engine->vulkanSubmission.hostContext ||
       rw::engine->vulkanSubmission.submitAtomic!=&AtomicSubmission::Submit)return false;
    auto* self=static_cast<AtomicSubmission*>(rw::engine->vulkanSubmission.hostContext);
    if(!lease)return false;
#ifdef __SWITCH__
    if(auto* run=StaticSceneRun::Current();run && self->device_ && !self->effectViewport_[0]){
        run->PrepareFor(self,[self]{
            self->PrepareFrame();
            return IsMainColorPass(*self->device_);
        });
    }else
#endif
    self->PrepareFrame();
#ifdef __SWITCH__
    auto* entry=self->staticMeshes_.Resolve(key,hint);
    if(!entry || !SameStaticLease(entry->lease,entry->leaseAddress,lease))return false;
#else
    const auto found=self->staticMeshes_.find(key);
    if(found==self->staticMeshes_.end() || found->second.lease.lock()!=lease)return false;
    auto* entry=&found->second;
#endif
    auto& cached=entry->mesh;
    if(cached.batches.size()!=1 || mesh>=atomic.geometry->meshHeader->numMeshes)
        throw std::logic_error("cached DFF mesh index unavailable");
    const auto* material=atomic.geometry->meshHeader->getMeshes()[mesh].material;
    if(!material)throw std::logic_error("static DFF material unavailable");
    SetStaticPose(cached,atomic);
#ifdef __SWITCH__
    if(color==std::array<std::uint8_t,4>{255,255,255,255})cached.batches[0].color={1,1,1,1};
    else
#endif
    cached.batches[0].color={color[0]/255.f,color[1]/255.f,color[2]/255.f,color[3]/255.f};
    cached.batches[0].texture=material->texture;
    if(key!=atomic.geometry)++self->staticDffCacheHits_;
#ifdef __SWITCH__
    const auto& light=ScopedAtomicLightmap::current_;
    if(foliage && entry->staticProp && self->device_ && self->detailPass_ &&
       !self->effectViewport_[0] && !light.sky && !light.texture && light.blend && light.cutoff==0.f && color[3]==255){
        if(portable::profile::active)++foliageStats.pairedCards;
        auto decision=foliage->Before(*self->device_,self->preparedFrame_,self->viewProjection_,color);
        if(decision.skip){
            if(portable::profile::active)++foliageStats.skippedCards;
        }else if(self->DrawMesh(cached,key,lease,false,entry))decision.Drawn();
        return true;
    }
#endif
    self->DrawMesh(cached,key,lease,false,entry);
    return true;
}
#endif

#ifdef __SWITCH__
bool AtomicSubmission::InFrontOfSky(const BspBackdropBounds& bounds) const {
    return device_ && !effectViewport_[0] && ActiveSampleCount(*device_)==VK_SAMPLE_COUNT_1_BIT &&
        bounds.InFrontOfSky(CurrentViewProjectionRef(*device_));
}
#endif
void AtomicSubmission::PrepareFrame(){
    if (device_) {
        const auto frame=device_->info().framesBegun;
        if (!frame) throw std::logic_error("Vulkan atomic requires an active frame");
        if (frame!=preparedFrame_) {
            raster_.Begin();
            preparedFrame_=frame;
#ifdef __SWITCH__
            skinProjection_.Reset();
            detailPass_=IsMainColorPass(*device_) &&
                ActiveSampleCount(*device_)==VK_SAMPLE_COUNT_1_BIT;
            if(detailPass_)detailExtent_=ActiveViewport(*device_).extent;
            foliageStats={};
#endif
            {
#ifdef PAL4_VULKAN_STATIC_CACHE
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
#ifdef __SWITCH__
        // Skin runs may include arbitrary callbacks. Always sample the live
        // device view here, and the target separately at the actual clip
        // test. The device-owned reference is never retained.
        const auto& live=CurrentViewProjectionRef(*device_);
        if(!currentSkinRun || StaticSceneRun::Current() || !skinProjection_.MatchesView(viewProjection_,live))
            SetViewProjection(live);
#else
        SetViewProjection(CurrentViewProjection(*device_));
#endif
    }
    if (!hasViewProjection_) throw std::logic_error("Vulkan view-projection is not set");
}

bool SkinDrawPacket::Submit()const{
    const auto& light=ScopedAtomicLightmap::current_;
    if(!currentSkinRun || rows.empty() || light.texture || light.sky || ScopedAtomicAmbient::Active() ||
       !rw::engine || rw::engine->vulkanSubmission.submitAtomic!=&AtomicSubmission::Submit ||
       atomic.renderCB!=rw::Atomic::defaultRenderCB)return false;
    auto* owner=static_cast<AtomicSubmission*>(rw::engine->vulkanSubmission.hostContext);
    const auto* driver=rw::engine->driver[rw::PLATFORM_VULKAN];
    const auto* pipeline=rw::skinGlobals.pipelines[rw::PLATFORM_VULKAN];
    // librw's Vulkan driver registers the same dispatcher for default
    // and Skin. Never short-circuit a replaced pipeline or custom callback.
    if((portable::actorfx::current && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current)) ||
       !owner || owner->effectViewport_[0] || !driver || !driver->defaultPipeline ||
       !pipeline || atomic.getPipeline()!=pipeline || pipeline->pluginID!=rw::ID_SKIN ||
       !pipeline->impl.render || pipeline->impl.render!=driver->defaultPipeline->impl.render)return false;
    auto* g=atomic.geometry;
    auto& mesh=storage.mesh;
    if(!g || !g->meshHeader || g->meshHeader->numMeshes!=1 || g->flags&rw::Geometry::NATIVE ||
       !g->morphTargets || !g->morphTargets[0].vertices || !atomic.getFrame() ||
       mesh.vertices.empty() || mesh.vertices.size()>4096 || mesh.vertices.size()!=std::size_t(g->numVertices) ||
       mesh.indices.empty() || mesh.indices.size()>16384 || mesh.batches.size()!=1)return false;
    const auto& part=g->meshHeader->getMeshes()[0];
    const auto* hierarchy=rw::Skin::getHierarchy(&atomic);
    const auto* skin=rw::Skin::get(g);
    if(!part.material || !part.numIndices || rw::MatFX::getEffects(part.material)!=rw::MatFX::NOTHING ||
       !hierarchy || !(hierarchy->flags&rw::HAnimHierarchy::LOCALSPACEMATRICES) || !hierarchy->matrices ||
       !skin || !skin->inverseMatrices || skin->numBones!=hierarchy->numNodes || skin->numBones>256)return false;
    owner->PrepareFrame();
#ifdef __SWITCH__
    auto* stats=portable::profile::ActorStats();
    const auto start=stats?portable::profile::Now():0.;
#endif
    // Same warm-template inputs as PrepareNativeSkin. The live material
    // need not be overwritten and restored just to transfer its frozen tint.
    SetStaticPose(mesh,atomic);
    auto& batch=mesh.batches.front();
    batch.texture=part.material->texture;
    batch.color={tint[0]/255.f,tint[1]/255.f,tint[2]/255.f,tint[3]/255.f};
    owner->replacedUvComponents_+=storage.repairedUvs;
#ifdef __SWITCH__
    if(stats){
        const auto ms=portable::profile::Now()-start;
        ++stats->nativeInputs;stats->nativeMs+=ms;portable::profile::actor_skin_ms+=ms;
    }
#endif
    // A rejected clip test still consumes this sorted command. Append
    // takes ownership of the rows before the caller releases its pose.
    owner->DrawMesh(mesh,nullptr,{},true,nullptr,rows,storage.bindIdentity);
    return true;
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
#ifdef PAL4_VULKAN_STATIC_CACHE
            self.staticLeaseTracker_.Track(lease);
#endif
            entry->second.lease=lease;entry->second.mesh=CopyStaticAtomic(*atomic);
            if(staticKey){if(staticMesh>=entry->second.mesh.batches.size())throw std::logic_error("static DFF mesh index unavailable");
                const auto selectedBatch=entry->second.mesh.batches[staticMesh];entry->second.mesh.batches={selectedBatch};}
            self.replacedUvComponents_+=PrepareFiniteUvs(entry->second.mesh);
#ifdef __SWITCH__
            // A lazy miss has the same representation as prewarmed data.
            // Dynamic UV draws have no lease and never take this path.
            CompactStaticSceneVertices(entry->second.mesh);
            entry->second.leaseAddress=lease.get();
            entry->second.staticProp=staticKey!=nullptr;
#endif
        }catch(...){self.staticMeshes_.erase(entry);throw;}}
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
        const bool skinned=pipeline==rw::vulkan::AtomicPipeline::Skin;
        const bool gpu=skinned && currentSkinRun && !ScopedAtomicLightmap::current_.texture && !ScopedAtomicLightmap::current_.sky && !self.effectViewport_[0] &&
            !(portable::actorfx::current && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current));
#ifdef __SWITCH__
        auto* stats=skinned?portable::profile::ActorStats():nullptr;
        const auto started=stats?portable::profile::Now():0.0;
#endif
            actorcost::Timer preparation(measure,costs.skinNs);
        if(skinned){
            self.skinRows_.clear();
#ifdef __SWITCH__
            if(self.effectViewport_[0] && self.device_ && IsMainColorPass(*self.device_) &&
               !ScopedAtomicLightmap::current_.sky && !ScopedAtomicAmbient::Active()){
                const auto* source=ScopedNativeSkin::Current(*atomic);
                if(source && RigidEffectOutside(*source,self.viewProjection_,self.effectViewport_[0],self.effectViewport_[1]))
                    return;
            }
#endif
            if(gpu && !ScopedAtomicAmbient::Active()){
                if(const auto* source=ScopedNativeSkin::Current(*atomic);
                   source && PrepareNativeSkin(*source,self.skinRows_)){
                    self.replacedUvComponents_+=source->storage.repairedUvs;
                    preparation.stop();
#ifdef __SWITCH__
                    if(stats){
                        const auto ms=portable::profile::Now()-started;
                        ++stats->nativeInputs;stats->nativeMs+=ms;
                        portable::profile::actor_skin_ms+=ms;
                    }
#endif
                    self.DrawMesh(source->storage.mesh,nullptr,{},true,nullptr,{},source->storage.bindIdentity);
                    return;
                }
            }
        }
        const auto camera=self.device_?self.device_->observedCamera():std::optional<portable::RenderCamera>{};
        const auto ambient=self.device_?CurrentAmbientLight(*self.device_):std::array<float,4>{};
        const auto* cameraPtr=camera?&*camera:nullptr;
        if(skinned){
            PrepareSkinAtomic(*atomic,self.skinScratch_,cameraPtr,&ambient,gpu?&self.skinRows_:nullptr);
            selected=&self.skinScratch_;
#ifdef __SWITCH__
            if(stats){
                const auto ms=portable::profile::Now()-started;
                stats->fallbackMs+=ms;
                portable::profile::actor_skin_ms+=ms;
            }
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
bool AtomicSubmission::DrawMesh(AtomicMesh& mesh,const void* key,const std::shared_ptr<void>& lease,bool skin,[[maybe_unused]] CachedMesh* cached,
                                std::span<const std::array<float,4>> prepared,std::uint64_t bindIdentity){
    if(skin && prepared.empty())prepared=skinRows_;
    const auto& lightState=ScopedAtomicLightmap::current_;
    auto& costs=actorcost::sample;
    const bool measure=actorcost::active && skin && portable::actorfx::current && device_ && costs.enabled;
    if(measure){
        ++costs.draws;costs.vertices+=mesh.vertices.size();costs.triangles+=mesh.indices.size()/3;
        if(!prepared.empty())++costs.packed;
    }
    const float alphaCutoff=lightState.cutoff>=0.f?lightState.cutoff:(skin?0.f:-1.f);
    for(auto& batch:mesh.batches){batch.alphaCutoff=alphaCutoff;batch.blend=lightState.blend;batch.culling=device_ && lightState.culling ? 3-lightState.culling : lightState.culling;batch.sky=lightState.sky;batch.lightTexture=lightState.texture;
        if(batch.environment && lightState.texture)throw std::logic_error("Vulkan environment and lightmap samplers cannot be combined");
        if(batch.environment && batch.sky)throw std::logic_error("Vulkan environment sky is unsupported");
        if(lightState.texture){
            for(unsigned i=0;i<4;++i)batch.color[i]*=lightState.scale[i];}}
    const auto project=[&]{return ProjectAtomic(viewProjection_,mesh.objectToWorld);};
#ifdef __SWITCH__
    auto* run=cached?StaticSceneRun::PreparedFor(this):nullptr;
    // BSP batches normally share the same LTM. Avoid copying the previous
    // product on rigid props, where nearly every transform is different.
    auto mvp=run && !cached->staticProp?run->Project(mesh.objectToWorld,project):
        (skin && currentSkinRun && !prepared.empty()?skinProjection_.Project(mesh.objectToWorld,project):project());
#else
    auto mvp=project();
#endif
    ApplyEffectPixelCenter(mvp,effectViewport_[0],effectViewport_[1]);
#ifdef __SWITCH__
    auto* stats=skin?portable::profile::ActorStats():nullptr;
    if(stats){++stats->skinInputs;stats->gpuInputs+=!prepared.empty();}
#endif
#ifdef PAL4_VULKAN_STATIC_CACHE
    // Scripted cameras can leave most of the world inside the RW bounds.
    // Test the exact submitted MVP, never a shadow or offscreen projection.
    const auto mainTarget=[&]{
#ifdef __SWITCH__
        return run?run->MainTarget():IsMainColorPass(*device_);
#else
        return !SelectedRenderTarget(*device_) && !IsShadowMaskPass(*device_);
#endif
    };
    if(device_ &&
#ifdef __SWITCH__
       (!lease || cached) &&
#endif
       !lightState.sky && mainTarget()){
#ifdef __SWITCH__
        const auto start=stats?portable::profile::Now():0.;
#endif
        const bool gpuSkin=skin && !prepared.empty();
        const auto clipped=[&]{
            if(!gpuSkin)return cached?cached->clip.Outside(mesh.vertices,mvp):AtomicOutsideClip(mesh.vertices,mvp);
            const auto posed=[&](const AtomicVertex& v){return SkinCoveragePosition(v,prepared);};
#ifdef __SWITCH__
            if(currentSkinRun)return currentSkinRun->clip.Outside(mesh.vertices,mvp,posed);
#endif
            return OutsideClip(mesh.vertices,mvp,posed);
        };
        const bool outside=clipped();
#ifdef __SWITCH__
        if(stats)stats->Clip(gpuSkin,outside,portable::profile::Now()-start);
#endif
        if(outside)return false;
    }
#endif
    if(!staticBspDraw && !effectViewport_[0] && !lightState.sky && device_){
        if(auto* dst=raster_.DynamicCasters()){
            using Rows=std::span<const std::array<float,4>>;
            const auto& output=skin?dst->actors:dst->objects;
            const auto mark=output.size();
            ray::gather(*dst,mesh,skin,skin?prepared:Rows{},CastOpaque,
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
                const auto palette=skin?prepared:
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
                return true;
            }
        }
    }
#endif
    if(currentSkinRun){
        if(skin && !(portable::actorfx::current && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current)) &&
           mesh.vertices.size()<=4096 && !mesh.indices.empty() &&
           mesh.indices.size()<=16384 && !effectViewport_[0] && !lightState.sky){
            bool group=reduceDetail_;
#ifdef __SWITCH__
            if(!group && device_ && !prepared.empty() && detailPass_ &&
               SmallProjectedSkin(mvp,detailExtent_.height,120.f) && mainTarget())
                group=true;
#endif
            currentSkinRun->Append(raster_,mesh,mvp,prepared,group,bindIdentity);
            return true;
        }
        currentSkinRun->Flush();
    }
    StaticDrawInfo info;
#ifdef __SWITCH__
    if(cached){
        info.solidVertices=cached->solidVertices;
        info.worldDiffuse=!cached->staticProp;
        info.bufferHint=&cached->bufferHint;
        info.coveredBsp=!cached->staticProp && !effectViewport_[0] && mesh.batches.size()==1 &&
                        cached->coverage.Matches(mesh.batches.front());
    }
    if(cached && cached->staticProp && detailPass_ && !lightState.sky && !effectViewport_[0]){
        const auto& batch=mesh.batches.front();
        const bool mask=batch.blend!=0 && batch.alphaCutoff==0.f && batch.color[3]>=1.f &&
                        !batch.environment && batch.texture;
        if(mask && cached->clip.Valid()){
            auto screen=ProjectSceneLod(cached->clip.Center(),cached->clip.HalfExtent(),mvp,
                                             detailExtent_.width,detailExtent_.height);
            // Thin, unlit foliage can cover the same pixels many times.
            // Resolve a single cutout below 216 px, returning to full edges
            // above 270 px. Keep lightmapped surfaces on the original band.
            if(!batch.lightTexture && batch.culling==0 && cached->solidVertices)screen.pixels*=2./3.;
            cached->choice.Select(screen);
            info.singlePass=cached->choice.singleCoverage;
        }else cached->choice={};
        if(mask && batch.culling==0 && !batch.lightTexture && batch.color[3]==1.f &&
           detailExtent_.width>=640 && detailExtent_.height>=360)
            info.repeatedIndices=cached->card.FoldedIndexCount(mesh,mvp);
    }
#endif
    if(key)raster_.DrawStatic(mesh,mvp,key,lease,info);else raster_.Draw(mesh,mvp);
    return true;
}
}
