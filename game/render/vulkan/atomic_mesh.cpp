#include "render/actor_cost.h"
#include "core/mods/actorfx_context.h"
#include "atomic_mesh.h"
#include "native_skin_template.h"
#include "render/actor_pose.h"
#include "effect_pixel_center.h"
#include "skin_palette.h"
#include <bit>
#include <atomic>
#include <cstring>
#include <rw.h>
#include <limits>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#ifdef __SWITCH__
#include "core/base/frame_profile.h"
#include <switch.h>
#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#endif

namespace pal4::vulkan {
#ifdef __SWITCH__
namespace {
// One worker for the life of the process. The submitted closure only refers
// to frozen CPU buffers owned by the synchronous caller, which always waits.
class SkinWorker {
    std::mutex mutex_;std::condition_variable condition_;
    std::thread thread_;std::function<void()> job_;std::exception_ptr error_;
    bool ready_{},usable_{},pending_{},done_{},stop_{};
public:
    SkinWorker() noexcept {
        try {
            u64 allowed=0,mainMask=0;s32 preferred=0;
            if(R_FAILED(svcGetInfo(&allowed,InfoType_CoreMask,CUR_PROCESS_HANDLE,0)) ||
               R_FAILED(svcGetThreadCoreMask(&preferred,&mainMask,CUR_THREAD_HANDLE)))return;
            const auto available=allowed & ~mainMask & 0xffffffffull;
            if(!available)return;
            unsigned core=0;while((available & (1ull<<core))==0)++core;
            thread_=std::thread([this,core]{
                const bool ok=R_SUCCEEDED(svcSetThreadCoreMask(CUR_THREAD_HANDLE,static_cast<s32>(core),1u<<core));
                std::unique_lock lock(mutex_);usable_=ok;ready_=true;condition_.notify_all();
                if(!ok)return;
                for(;;){condition_.wait(lock,[this]{return pending_||stop_;});if(stop_)return;
                    auto work=std::move(job_);lock.unlock();std::exception_ptr error;
                    try{work();}catch(...){error=std::current_exception();}
                    lock.lock();error_=error;pending_=false;done_=true;condition_.notify_all();}
            });
            std::unique_lock lock(mutex_);condition_.wait(lock,[this]{return ready_;});
        }catch(...){usable_=false;}
    }
    ~SkinWorker(){if(thread_.joinable()){{std::lock_guard lock(mutex_);stop_=true;condition_.notify_all();}thread_.join();}}
    bool Submit(std::function<void()> job){std::lock_guard lock(mutex_);if(!usable_ || pending_)return false;job_=std::move(job);error_={};done_=false;pending_=true;condition_.notify_one();return true;}
    std::exception_ptr Wait(){std::unique_lock lock(mutex_);condition_.wait(lock,[this]{return done_;});return error_;}
};
enum class SkinDispatch { serial, splitLargeMeshes, wholeMesh };
SkinDispatch GetSkinDispatch(){
    static const auto dispatch=[]{
        const char* value=std::getenv("PAL4_VULKAN_SKIN_WORKER");
        if(!value)return SkinDispatch::serial;
        const std::string_view mode(value);
        if(mode=="all")return SkinDispatch::wholeMesh;
        if(mode=="1")return SkinDispatch::splitLargeMeshes;
        return SkinDispatch::serial;
    }();
    return dispatch;
}
thread_local SkinWorkStats skinWork;
}
SkinWorkStats SkinWorkForFrame(std::uint64_t frame){return skinWork.frame==frame?skinWork:SkinWorkStats{};}
#endif
std::uint64_t PrepareFiniteUvs(AtomicMesh& mesh) {
    std::uint64_t count{};
    for(auto& vertex:mesh.vertices)for(auto* coords:{&vertex.uv,&vertex.lightUv})
        for(auto& component:*coords)if(!std::isfinite(component)){component=0.f;++count;}
    return count;
}
static std::array<float,16> FrameTransform(rw::Frame& frame) {
    const auto* transform=frame.getLTM();
    if (!transform) throw std::invalid_argument("Vulkan atomic has no frame transform");
    return {transform->right.x,transform->right.y,transform->right.z,0,
                          transform->up.x,transform->up.y,transform->up.z,0,
                          transform->at.x,transform->at.y,transform->at.z,0,
                          transform->pos.x,transform->pos.y,transform->pos.z,1};
}
static void SetFrameTransform(rw::Frame& frame,AtomicMesh& output) {
    output.objectToWorld=FrameTransform(frame);
}
#ifdef __SWITCH__
bool RigidEffectOutside(const ScopedNativeSkin& source,const std::array<float,16>& vp,
                        std::uint32_t width,std::uint32_t height){
    auto& atomic=source.atomic;
    auto* geometry=atomic.geometry;
    auto* h=rw::Skin::getHierarchy(&atomic);
    if(!geometry || geometry->numMorphTargets!=1 || !geometry->morphTargets ||
       !geometry->morphTargets[0].vertices || !atomic.getFrame() || !h || !h->matrices ||
       !(h->flags&rw::HAnimHierarchy::LOCALSPACEMATRICES) || h->numNodes!=1 ||
       !geometry->meshHeader || !geometry->meshHeader->numMeshes)return false;
    auto* skin=rw::Skin::get(geometry);
    if(!skin || skin->numBones!=1 || !skin->weights || !skin->indices || !skin->inverseMatrices)return false;
    auto& bounds=source.storage.effectBounds;
    if(!bounds.Checked()){
        bounds.Build(geometry->numVertices,[&](int i,std::array<float,3>& position){
            const auto* weights=skin->weights+4u*i;
            if(skin->indices[4u*i]!=0 || weights[0]!=1.f || weights[1]!=0.f ||
               weights[2]!=0.f || weights[3]!=0.f)return false;
            const auto& p=geometry->morphTargets[0].vertices[i];position={p.x,p.y,p.z};
            return true;
        });
        return false; // validate the first draw with the normal decoder
    }
    auto* meshes=geometry->meshHeader->getMeshes();
    for(unsigned i=0;i<geometry->meshHeader->numMeshes;++i)
        if(!meshes[i].material || rw::MatFX::getEffects(meshes[i].material)!=rw::MatFX::NOTHING)return false;
    rw::Matrix bind=*reinterpret_cast<const rw::Matrix*>(skin->inverseMatrices),m{};
    bind.flags=0;
    rw::Matrix::mult(&m,&bind,h->matrices);
    auto mvp=ProjectAtomic(vp,FrameTransform(*atomic.getFrame()));
    ApplyEffectPixelCenter(mvp,width,height);
    return bounds.Outside({m.right.x,m.right.y,m.right.z,m.up.x,m.up.y,m.up.z,
        m.at.x,m.at.y,m.at.z,m.pos.x,m.pos.y,m.pos.z},mvp);
}
#endif
static void CopyStaticAtomicInto(rw::Atomic& atomic,AtomicMesh& output) {
    const auto* geometry=atomic.geometry;
    auto* frame=atomic.getFrame();
    if (!geometry || !frame || !geometry->morphTargets || geometry->numMorphTargets<1 ||
        geometry->numVertices<=0 || !geometry->morphTargets[0].vertices || !geometry->meshHeader)
        throw std::invalid_argument("Vulkan atomic requires CPU vertices, meshes and a frame");
    if (geometry->flags & rw::Geometry::NATIVE)
        throw std::invalid_argument("Vulkan atomic does not yet support native-instanced geometry");
    output.vertices.clear();output.indices.clear();output.batches.clear();
    SetFrameTransform(*frame,output);
    output.vertices.reserve(static_cast<std::size_t>(geometry->numVertices));
    for (rw::int32 i=0;i<geometry->numVertices;++i) {
        const auto& p=geometry->morphTargets[0].vertices[i];
        AtomicVertex v{{p.x,p.y,p.z},{0,0},{1,1,1,1}};
        if (geometry->numTexCoordSets>0 && geometry->texCoords[0]) {
            const auto& uv=geometry->texCoords[0][i]; v.uv={uv.u,uv.v};
        }
        if (geometry->numTexCoordSets>1 && geometry->texCoords[1]) {
            const auto& uv=geometry->texCoords[1][i]; v.lightUv={uv.u,uv.v};
        }
        if (geometry->colors) {
            const auto& c=geometry->colors[i]; v.color={c.red/255.f,c.green/255.f,c.blue/255.f,c.alpha/255.f};
        }
        output.vertices.push_back(v);
    }
    const auto* header=geometry->meshHeader;
    const auto* meshes=geometry->meshHeader->getMeshes();
    for (rw::uint32 m=0;m<header->numMeshes;++m) {
        const auto& mesh=meshes[m];
        if (mesh.numIndices && !mesh.indices) throw std::invalid_argument("Vulkan atomic mesh indices missing");
        if (!mesh.material) throw std::invalid_argument("Vulkan atomic mesh material missing");
        if (output.indices.size()>std::numeric_limits<std::uint32_t>::max()) throw std::overflow_error("Vulkan atomic index limit");
        AtomicBatch batch{}; batch.firstIndex=static_cast<std::uint32_t>(output.indices.size()); batch.texture=mesh.material->texture;
        const auto& c=mesh.material->color; batch.color={c.red/255.f,c.green/255.f,c.blue/255.f,c.alpha/255.f};
        const auto append=[&](std::uint32_t index) {
            if (index>=output.vertices.size()) throw std::invalid_argument("Vulkan atomic index out of range");
            output.indices.push_back(index);
        };
        if (header->flags & rw::MeshHeader::TRISTRIP) {
            for (rw::uint32 i=2;i<mesh.numIndices;++i) {
                const auto a=mesh.indices[i-2],b=mesh.indices[i-1],cIndex=mesh.indices[i];
                if (a==b || b==cIndex || a==cIndex) continue;
                if (i&1u) {append(b);append(a);} else {append(a);append(b);}
                append(cIndex);
            }
        } else {
            if (mesh.numIndices%3) throw std::invalid_argument("Vulkan atomic triangle list is incomplete");
            if(mesh.numIndices){
                const auto end=mesh.indices+mesh.numIndices;
                if(*std::max_element(mesh.indices,end)>=output.vertices.size())
                    throw std::invalid_argument("Vulkan atomic index out of range");
                output.indices.insert(output.indices.end(),mesh.indices,end);
            }
        }
        const auto size=output.indices.size()-batch.firstIndex;
        if (size>std::numeric_limits<std::uint32_t>::max()) throw std::overflow_error("Vulkan atomic batch limit");
        batch.indexCount=static_cast<std::uint32_t>(size); output.batches.push_back(batch);
    }
}
AtomicMesh CopyStaticAtomic(rw::Atomic& atomic) {
    AtomicMesh output;CopyStaticAtomicInto(atomic,output);return output;
}
static void ApplyEnvironment(rw::Atomic& atomic,AtomicMesh& output,std::size_t i,
    const portable::RenderCamera* camera,const std::array<float,4>* ambient,
    const std::vector<std::array<float,3>>* posedNormals=nullptr){
    auto* material=atomic.geometry->meshHeader->getMeshes()[i].material;
    auto* effect=rw::MatFX::get(material);auto* texture=effect->getEnvTexture();
    const auto coefficient=effect->getEnvCoefficient();
    if(!texture || coefficient==0.f)return;
    if(effect->getEnvFrame())throw std::logic_error("Vulkan environment map frame is unsupported");
    if(!camera || !ambient || !atomic.geometry->morphTargets[0].normals)
        throw std::logic_error("Vulkan environment map requires camera, ambient and normals");
    if((atomic.geometry->flags & (rw::Geometry::PRELIT|rw::Geometry::LIGHT)) !=
       (rw::Geometry::PRELIT|rw::Geometry::LIGHT) || !atomic.geometry->colors)
        throw std::logic_error("Vulkan environment map requires original lit prelight geometry");
    if(!std::isfinite(coefficient))throw std::logic_error("invalid Vulkan environment coefficient");
    if(!std::isfinite(material->surfaceProps.ambient))throw std::logic_error("invalid Vulkan environment ambient material");
    auto& batch=output.batches[i];batch.environment=true;batch.environmentTexture=texture;
    batch.environmentFramebufferAlpha=effect->getEnvFBAlpha()!=0;
    const auto* transform=atomic.getFrame()->getLTM();
    const std::array<float,3> tint=rw::MatFX::envMapUseMatColor?std::array<float,3>{batch.color[0],batch.color[1],batch.color[2]}:
        std::array<float,3>{rw::MatFX::envMapColor.red/255.f,rw::MatFX::envMapColor.green/255.f,rw::MatFX::envMapColor.blue/255.f};
    for(std::uint32_t j=0;j<batch.indexCount;++j){
        auto& index=output.indices[batch.firstIndex+j];
        if(output.vertices.size()>=std::numeric_limits<std::uint32_t>::max())throw std::overflow_error("MatFX environment vertex limit");
        const auto raw=atomic.geometry->morphTargets[0].normals[index];
        const auto normal=posedNormals?posedNormals->at(index):std::array<float,3>{raw.x,raw.y,raw.z};
        const float n[3]={transform->right.x*normal[0]+transform->up.x*normal[1]+transform->at.x*normal[2],
            transform->right.y*normal[0]+transform->up.y*normal[1]+transform->at.y*normal[2],
            transform->right.z*normal[0]+transform->up.z*normal[1]+transform->at.z*normal[2]};
        auto vertex=output.vertices.at(index);
        const auto dot=[&](const auto& a){return n[0]*a[0]+n[1]*a[1]+n[2]*a[2];};
        vertex.lightUv={.5f+(rw::MatFX::envMapFlipU?-.5f:.5f)*dot(camera->right),.5f-.5f*dot(camera->up)};
        for(unsigned c=0;c<3;++c){
            const float lit=std::clamp(vertex.color[c]+(*ambient)[c]*material->surfaceProps.ambient,0.f,1.f);
            vertex.environmentColor[c]=(rw::MatFX::envMapApplyLight?lit:1.f)*tint[c]*coefficient;
            vertex.color[c]=lit;
        }
        index=static_cast<std::uint32_t>(output.vertices.size());output.vertices.push_back(vertex);
    }
}
AtomicMesh CopyUvMatFxAtomic(rw::Atomic& atomic,bool applyMaterialUv,
                             const portable::RenderCamera* camera,const std::array<float,4>* ambient) {
    auto output=CopyStaticAtomic(atomic);auto* header=atomic.geometry->meshHeader;
    const auto* meshes=header->getMeshes();
    for(rw::uint32 i=0;i<header->numMeshes;++i){
        if(!output.batches[i].indexCount)continue;
        auto* material=meshes[i].material;const auto kind=rw::MatFX::getEffects(material);
        if(kind==rw::MatFX::NOTHING)continue;
        if(kind==rw::MatFX::ENVMAP){
            ApplyEnvironment(atomic,output,i,camera,ambient);
            continue;
        }
        if(kind!=rw::MatFX::UVTRANSFORM)throw std::logic_error("unsupported Vulkan MatFX material type "+std::to_string(kind));
        rw::Matrix* base{};rw::MatFX::get(material)->getUVTransformMatrices(&base,nullptr);
        if(!applyMaterialUv || !base)continue;
        auto& batch=output.batches[i];
        for(std::uint32_t j=0;j<batch.indexCount;++j){
            auto& index=output.indices[batch.firstIndex+j];
            if(output.vertices.size()>=std::numeric_limits<std::uint32_t>::max())throw std::overflow_error("MatFX UV vertex limit");
            auto vertex=output.vertices.at(index);const auto u=vertex.uv[0],v=vertex.uv[1];
            vertex.uv={base->right.x*u+base->up.x*v+base->pos.x,base->right.y*u+base->up.y*v+base->pos.y};
            index=static_cast<std::uint32_t>(output.vertices.size());output.vertices.push_back(vertex);
        }
    }
    return output;
}
void CopySkinnedAtomic(rw::Atomic& atomic,AtomicMesh& output,const portable::RenderCamera* camera,const std::array<float,4>* ambient) {
    PrepareSkinAtomic(atomic,output,camera,ambient,nullptr);
}
static void AppendBoneRows(SkinRows& rows,const rw::Matrix& m){
    rows.push_back({m.right.x,m.up.x,m.at.x,m.pos.x});
    rows.push_back({m.right.y,m.up.y,m.at.y,m.pos.y});
    rows.push_back({m.right.z,m.up.z,m.at.z,m.pos.z});
}
bool PrepareNativeSkin(const ScopedNativeSkin& source,SkinRows& rows){
    auto& atomic=source.atomic;
    const auto* geometry=atomic.geometry;
    auto* hierarchy=rw::Skin::getHierarchy(&atomic);
    if(!geometry || !geometry->meshHeader || !atomic.getFrame() || !hierarchy ||
       !(hierarchy->flags&rw::HAnimHierarchy::LOCALSPACEMATRICES) || !hierarchy->matrices ||
       source.bones.empty() || geometry->numVertices>4096)return false;
    auto* skin=rw::Skin::get(atomic.geometry);
    if(!skin || !skin->inverseMatrices || skin->numBones!=hierarchy->numNodes || skin->numBones>256)return false;
    auto* header=geometry->meshHeader;
    const auto* meshes=header->getMeshes();
    for(unsigned i=0;i<header->numMeshes;++i){
        if(!meshes[i].material || !meshes[i].numIndices ||
           rw::MatFX::getEffects(meshes[i].material)!=rw::MatFX::NOTHING)return false;
    }
    auto& cache=source.storage;
    auto& mesh=cache.mesh;
    if(mesh.vertices.empty()){
        AtomicMesh prepared;
        PrepareSkinAtomic(atomic,prepared,nullptr,nullptr,&rows);
        if(rows.empty() || rows.size()!=source.bones.size()*3)return false;
        // lightUv holds packed integers, including legal NaN bit patterns.
        cache.repairedUvs=0;
        for(auto& v:prepared.vertices)for(auto& uv:v.uv)
            if(!std::isfinite(uv)){uv=0.f;++cache.repairedUvs;}
        mesh=std::move(prepared);
#ifdef __SWITCH__
        static std::atomic<std::uint64_t> identity{1};
        cache.bindIdentity=identity.fetch_add(1,std::memory_order_relaxed);
#endif
        return true;
    }
    if(mesh.batches.size()!=header->numMeshes)return false;
    SetFrameTransform(*atomic.getFrame(),mesh);
    for(unsigned i=0;i<header->numMeshes;++i){
        const auto* material=meshes[i].material;
        const auto& c=material->color;
        mesh.batches[i].texture=material->texture;
        mesh.batches[i].color={c.red/255.f,c.green/255.f,c.blue/255.f,c.alpha/255.f};
    }
    if(source.prepared.size()==source.bones.size()*3){
        rows.assign(source.prepared.begin(),source.prepared.end());
        return true;
    }
    rows.clear();
    const auto* inverseBind=reinterpret_cast<const rw::Matrix*>(skin->inverseMatrices);
    for(auto bone:source.bones){
        if(bone>=skin->numBones)return false;
        rw::Matrix bind=inverseBind[bone],m{};bind.flags=0;
        rw::Matrix::mult(&m,&bind,&hierarchy->matrices[bone]);
        AppendBoneRows(rows,m);
    }
    return true;
}
void PrepareSkinAtomic(rw::Atomic& atomic,AtomicMesh& output,const portable::RenderCamera* camera,
                       const std::array<float,4>* ambient,SkinRows* rows) {
    if(rows)rows->clear();
    CopyStaticAtomicInto(atomic,output);
    auto* header=atomic.geometry->meshHeader;auto* meshes=header->getMeshes();
    bool environment=false,uvTransform=false;
    for(rw::uint32 i=0;i<header->numMeshes;++i){
        const auto effect=rw::MatFX::getEffects(meshes[i].material);
        if(effect==rw::MatFX::NOTHING)continue;
        if(effect==rw::MatFX::ENVMAP){environment=true;continue;}
        uvTransform=true;
        if(effect!=rw::MatFX::UVTRANSFORM || header->numMeshes!=1)
            throw std::logic_error("Vulkan skin material effect requires a supported single-mesh UV transform");
        rw::Matrix* base{};rw::Matrix* dual{};rw::MatFX::get(meshes[i].material)->getUVTransformMatrices(&base,&dual);
        if(dual)throw std::logic_error("Vulkan skin dual UV transform is not implemented");
        if(base)for(auto& vertex:output.vertices){const auto u=vertex.uv[0],v=vertex.uv[1];
            vertex.uv={base->right.x*u+base->up.x*v+base->pos.x,base->right.y*u+base->up.y*v+base->pos.y};}
    }
    if(environment && uvTransform)throw std::logic_error("Vulkan skin cannot combine environment and UV-transform effects");
    auto* skin=rw::Skin::get(atomic.geometry);auto* hierarchy=rw::Skin::getHierarchy(&atomic);
    if(!skin || !skin->indices || !skin->weights || !skin->inverseMatrices || skin->numBones<=0)
        throw std::invalid_argument("Vulkan skin data is incomplete");
    if(!hierarchy){if(environment)throw std::logic_error("environment-mapped synthetic skin requires a hierarchy");return;} // ordinary path uses identity bones
    if(hierarchy->numNodes!=skin->numBones || !hierarchy->matrices)
        throw std::invalid_argument("Vulkan skin hierarchy does not match bones");
    const auto matrixCount=static_cast<std::size_t>(skin->numBones);
    // PAL4's common palettes (including the verified 256-bone actor) fit in
    // bounded call-local storage. Larger valid hierarchies keep the heap path.
    // Do not share this scratch across nested or concurrent submissions.
    std::array<rw::Matrix,256> localMatrices;
    std::vector<rw::Matrix> overflowMatrices;
    if(matrixCount>localMatrices.size())overflowMatrices.resize(matrixCount);
    rw::Matrix* matrices=overflowMatrices.empty()?localMatrices.data():overflowMatrices.data();
    rw::Matrix inverseAtomic{};
    const bool local=(hierarchy->flags & rw::HAnimHierarchy::LOCALSPACEMATRICES)!=0;
    if(!local)rw::Matrix::invert(&inverseAtomic,atomic.getFrame()->getLTM());
    const auto* inverseBind=reinterpret_cast<const rw::Matrix*>(skin->inverseMatrices);
    const auto evaluate=[&](std::size_t i){
        rw::Matrix bind=inverseBind[i];bind.flags=0;
        if(local)rw::Matrix::mult(&matrices[i],&bind,&hierarchy->matrices[i]);
        else {rw::Matrix relative{};rw::Matrix::mult(&relative,&hierarchy->matrices[i],&inverseAtomic);
              rw::Matrix::mult(&matrices[i],&bind,&relative);}
    };
    const auto* weights=skin->weights;const auto* indices=skin->indices;
    if(rows && !environment && matrixCount<=256 && !output.indices.empty() &&
       output.vertices.size()<=4096 && output.indices.size()<=16384){
        // Each Atomic may use a different inverse bind. Compact only bones
        // referenced by live influences; never alias palettes by skeleton ID.
        const auto appendBone=[&](std::size_t bone){
            evaluate(bone);
            AppendBoneRows(*rows,matrices[bone]);
        };
        // Synthetic rigid parts have four zero index bytes per vertex. Keep
        // the actual weights (including signed zero); other encodings still
        // use the full influence validation below.
        if(matrixCount==1 && weights[0]!=0.f){
            std::uint32_t indexBits=0;
            for(std::size_t v=0;v<output.vertices.size();++v){
                std::uint32_t packed;
                std::memcpy(&packed,indices+4*v,sizeof(packed));
                indexBits|=packed;
                auto& vertex=output.vertices[v];
                vertex.lightUv={};
                std::copy_n(weights+4*v,4,vertex.environmentColor.begin());
            }
            if(!indexBits){
                appendBone(0);
                return;
            }
        }
        std::array<std::uint16_t,256> remap{};
        for(std::size_t v=0;v<output.vertices.size();++v){
            auto& vertex=output.vertices[v];
            std::uint32_t packed[2]{};
            for(unsigned j=0;j<4;++j){
                const auto slot=4*v+j;
                vertex.environmentColor[j]=weights[slot];
                if(weights[slot]==0)continue;
                const auto bone=indices[slot];
                if(bone>=matrixCount)throw std::invalid_argument("Vulkan skin bone index out of range");
                if(!remap[bone]){
                    appendBone(bone);
                    remap[bone]=static_cast<std::uint16_t>(rows->size()/3);
                }
                packed[j/2]|=std::uint32_t(remap[bone]-1)<<(16*(j%2));
            }
            vertex.lightUv={std::bit_cast<float>(packed[0]),std::bit_cast<float>(packed[1])};
        }
        // The CPU reference produces (0,0,0) for all-zero weights.
        if(rows->empty())rows->resize(3);
        return;
    }
    VisitSkinPalette(matrixCount,output.vertices.size(),skin->indices,skin->weights,evaluate);
    if(portable::actorfx::current && portable::actorfx::apply && portable::actorfx::want && portable::actorfx::want(*portable::actorfx::current) && !environment && matrixCount<=256 &&
       header->numMeshes==1 && meshes[0].material && meshes[0].material->texture &&
       (!portable::actorfx::candidate || portable::actorfx::candidate(*portable::actorfx::current,
            meshes[0].material->texture->name,output.vertices.size()))){
        // Features may reference bones that influence no vertex of this
        // particular panel. Evaluate these against the exact submitted pose,
        // not a zero-weight slot left over from a previous animation frame.
        // Keep each mesh's own inverse bind; the normal fallback above/below
        // continues to use precisely its original hierarchy and palette.
        const auto* pose=local ? actorpose::Binding::forAtomic(&atomic) : nullptr;
        if(!pose || pose->covers(matrixCount)){
            SkinRows complete;complete.reserve(matrixCount*3);
            if(pose){
                if(actorcost::active && actorcost::sample.enabled)++actorcost::sample.fullPoses;
                for(std::size_t i=0;i<matrixCount;++i){
                    const auto& a=pose->at(i);
                    rw::Matrix current{};
                    current.right={a[0],a[1],a[2]};current.up={a[4],a[5],a[6]};
                    current.at={a[8],a[9],a[10]};current.pos={a[12],a[13],a[14]};
                    rw::Matrix bind=inverseBind[i],value{};bind.flags=0;
                    rw::Matrix::mult(&value,&bind,&current);
                    AppendBoneRows(complete,value);
                }
            }else{
                if(matrixCount>=8 && output.vertices.size()<=matrixCount)
                    for(std::size_t i=0;i<matrixCount;++i)evaluate(i);
                for(std::size_t i=0;i<matrixCount;++i)AppendBoneRows(complete,matrices[i]);
            }
            std::vector<std::array<float,3>> positions(output.vertices.size());
            if(portable::actorfx::apply(*portable::actorfx::current,meshes[0].material->texture->name,complete,positions)){
                for(std::size_t i=0;i<positions.size();++i)output.vertices[i].position=positions[i];
                return;
            }
        }
    }
    if(environment){
        if(matrixCount!=1 || !atomic.geometry->morphTargets[0].normals)
            throw std::logic_error("environment mapping requires one-bone rigid skin with normals");
        std::vector<std::array<float,3>> normals(output.vertices.size());const auto& m=matrices[0];
        for(std::size_t vertex=0;vertex<output.vertices.size();++vertex){
            if(indices[vertex*4]!=0 || weights[vertex*4]!=1.f || weights[vertex*4+1]!=0.f ||
               weights[vertex*4+2]!=0.f || weights[vertex*4+3]!=0.f)
                throw std::logic_error("environment mapping rejects non-rigid skin weights");
            auto& p=output.vertices[vertex].position;const auto source=p;
            p={m.right.x*source[0]+m.up.x*source[1]+m.at.x*source[2]+m.pos.x,
               m.right.y*source[0]+m.up.y*source[1]+m.at.y*source[2]+m.pos.y,
               m.right.z*source[0]+m.up.z*source[1]+m.at.z*source[2]+m.pos.z};
            const auto n=atomic.geometry->morphTargets[0].normals[vertex];
            normals[vertex]={m.right.x*n.x+m.up.x*n.y+m.at.x*n.z,
                m.right.y*n.x+m.up.y*n.y+m.at.y*n.z,m.right.z*n.x+m.up.z*n.y+m.at.z*n.z};
        }
        for(rw::uint32 i=0;i<header->numMeshes;++i)
            if(rw::MatFX::getEffects(meshes[i].material)==rw::MatFX::ENVMAP && output.batches[i].indexCount)
                ApplyEnvironment(atomic,output,i,camera,ambient,&normals);
        return;
    }
    const auto process=[&](std::size_t first,std::size_t end){for(std::size_t vertex=first;vertex<end;++vertex){
        const auto p=output.vertices[vertex].position;std::array<float,3> position{};
        for(unsigned j=0;j<4;++j){const auto slot=vertex*4+j;const float weight=weights[slot];if(weight==0)continue;
            const auto bone=indices[slot];if(bone>=matrixCount)throw std::invalid_argument("Vulkan skin bone index out of range");
            const auto& m=matrices[bone];position[0]+=weight*(m.right.x*p[0]+m.up.x*p[1]+m.at.x*p[2]+m.pos.x);
            position[1]+=weight*(m.right.y*p[0]+m.up.y*p[1]+m.at.y*p[2]+m.pos.y);
            position[2]+=weight*(m.right.z*p[0]+m.up.z*p[1]+m.at.z*p[2]+m.pos.z);
        }output.vertices[vertex].position=position;
    }};
#ifdef __SWITCH__
    const auto count=output.vertices.size();
    const bool measured=portable::profile::active;
    if(measured){
        const auto frame=portable::profile::current.id;
        if(skinWork.frame!=frame){skinWork={};skinWork.frame=frame;}
        ++skinWork.meshes;
        skinWork.vertices+=count;
        if(count>skinWork.largestMesh)skinWork.largestMesh=count;
    }
    portable::profile::Scope bucket(count<512?"skin.vertices.lt512":count<2048?"skin.vertices.512_2047":count<8192?"skin.vertices.2048_8191":"skin.vertices.ge8192");
    const auto dispatch=GetSkinDispatch();
    const bool wholeMesh=dispatch==SkinDispatch::wholeMesh;
    if((wholeMesh && count!=0) || (dispatch==SkinDispatch::splitLargeMeshes && count>=2048)){
        // A malformed bone must follow the old sequential partial-output and
        // exception order; do not launch any work for that input.
        bool valid=true;
        for(std::size_t i=0;i<count*4 && valid;++i)if(weights[i]!=0 && indices[i]>=matrixCount)valid=false;
        if(!valid){process(0,count);return;}
        static SkinWorker worker;const auto split=wholeMesh?std::size_t{0}:count/2;
        if(worker.Submit([&]{process(split,count);})){
            std::exception_ptr mainError;try{process(0,split);}catch(...){mainError=std::current_exception();}
            const double start=measured?portable::profile::Now():0;
            auto workerError=worker.Wait();
            if(measured){skinWork.waitMs+=portable::profile::Now()-start;++skinWork.workerMeshes;skinWork.workerVertices+=count-split;}
            if(mainError)std::rethrow_exception(mainError);
            if(workerError)std::rethrow_exception(workerError);
            return;
        }
    }
#endif
    process(0,output.vertices.size());
}
void CopySkinnedAtomic(rw::Atomic& atomic,AtomicMesh& output){CopySkinnedAtomic(atomic,output,nullptr,nullptr);}
AtomicMesh CopySkinnedAtomic(rw::Atomic& atomic) {
    AtomicMesh output;CopySkinnedAtomic(atomic,output);return output;
}
}
