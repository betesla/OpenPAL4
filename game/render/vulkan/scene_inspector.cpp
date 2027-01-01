#include "scene_inspector_internal.h"
#include "atomic_mesh.h"
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_dff_source.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace pal4 {
namespace {
using namespace portable;
struct Patch { std::string owner; std::array<float,3> rgb; };
struct View {
    SceneSnapshot data;
    View* parent{};
    std::map<std::string,std::size_t,std::less<>> ids;
};
struct Inspector {
    bool enabled{},pick{};
    std::uint64_t serial{};
    View* active{};
    HeldSceneSnapshot last;
    std::map<std::string,Patch,std::less<>> patches;
    std::string shader="game/render/vulkan/atomic_basic.frag";
    const vulkan::inspection::Source* bound{};
};
thread_local Inspector inspector;
void BetweenViews(){
    if(inspector.active)throw std::logic_error("scene settings are frozen during a view family");
}
std::string Canonical(std::string path){
    for(auto& c:path){
        if(c=='\\')c='/';
        if(c>='A' && c<='Z')c=char(c-'A'+'a');
    }
    return path;
}
// 18 bits of nonzero, view-local index, six check bits. A mixed edge is
// explicitly not a stable key: only a decoded material's slot can be saved.
unsigned CheckBits(std::size_t index,std::uint64_t serial){
    auto x=std::uint32_t(index)^std::uint32_t(serial*0x9e3779b9u);
    x=(x^(x>>16))*0x7feb352du;
    return (x^(x>>15))&63u;
}
}
namespace portable {
void EnableSceneInspection(bool enable){
    BetweenViews();
    if(!enable){
        const auto serial=inspector.serial;
        inspector=Inspector{};
        inspector.serial=serial;
    }
    inspector.enabled=enable;
}
bool SceneInspectionEnabled() noexcept{return inspector.enabled;}
bool SceneViewActive() noexcept{return inspector.active!=nullptr;}
void SetScenePickPass(bool pick){BetweenViews();inspector.pick=pick;}
void SetSceneShaderSource(std::string source){
    BetweenViews();
    if(source.empty())throw std::invalid_argument("missing scene shader source");
    inspector.shader=std::move(source);
}
HeldSceneSnapshot LastSceneSnapshot(){return inspector.last;}
bool StageScenePatch(std::string owner,std::string slot,std::array<float,3> rgb){
    if(inspector.active || !inspector.last || owner.empty() || slot.empty())return false;
    for(float c:rgb)if(!std::isfinite(c) || c<0.f || c>16.f)return false;
    if(std::none_of(inspector.last->materials.begin(),inspector.last->materials.end(),
        [&](const auto& m){return m.slot==slot;}))return false;
    const auto existing=inspector.patches.find(slot);
    if(existing!=inspector.patches.end() && existing->second.owner!=owner)return false;
    inspector.patches.insert_or_assign(std::move(slot),Patch{std::move(owner),rgb});
    return true;
}
bool UndoScenePatch(const std::string& owner){
    if(inspector.active)return false;
    return std::erase_if(inspector.patches,[&](const auto& entry){return entry.second.owner==owner;})!=0;
}
const SceneMaterial* PickScenePixel(const SceneSnapshot& scene,std::uint8_t r,std::uint8_t g,std::uint8_t b) noexcept {
    const auto id=unsigned(r)+(unsigned(g)<<8)+((unsigned(b)&3u)<<16);
    if(!scene.pick || !id || id>scene.materials.size() || (unsigned(b)>>2)!=CheckBits(id,scene.serial))return nullptr;
    return &scene.materials[id-1];
}
struct SceneViewScope::Impl : View {};
SceneViewScope::SceneViewScope(std::string scene,std::string view){
    if(!inspector.enabled)return;
    if(scene.empty() || view.empty())throw std::invalid_argument("missing scene or view name");
    auto* parent=inspector.active;
    if(parent && (parent->parent || parent->data.view==view))throw std::logic_error("recursive scene view");
    impl_=std::make_unique<Impl>();
    auto& frame=impl_->data;
    frame.scene=Canonical(std::move(scene));
    frame.view=std::move(view);
    frame.depth=parent?1u:0u;
    frame.serial=++inspector.serial;
    frame.pick=inspector.pick;
    impl_->parent=parent;
    inspector.active=impl_.get();
}
SceneViewScope::~SceneViewScope(){if(impl_)inspector.active=impl_->parent;}
HeldSceneSnapshot SceneViewScope::Publish(){
    if(!impl_)return {};
    if(inspector.active!=impl_.get())throw std::logic_error("scene views must close in reverse order");
    auto snapshot=std::make_shared<const SceneSnapshot>(std::move(impl_->data));
    inspector.active=impl_->parent;
    impl_.reset();
    if(!inspector.active)inspector.last=snapshot;
    return snapshot;
}
}

namespace vulkan::inspection {
Sources Describe(const portable::Scene& scene){
    if(!inspector.enabled || (!scene.dff_source && !scene.bsp_source))return {};
    Sources sources(scene.draws.size());
    std::vector<std::string> names(scene.textures.size());
    if(scene.dff_source){
        const auto& dff=*scene.dff_source;
        if(dff.original_member.empty())return {}; // anonymous clumps cannot support persistent overrides
        for(const auto& texture:dff.textures)names.at(texture.texture)=texture.name;
        for(std::size_t i=0;i<dff.draws.size();++i){
            const auto& draw=dff.draws[i];
            auto& s=sources.at(i);
            s.member=Canonical(dff.original_member);
            s.node="atomic/"+std::to_string(draw.atomic);
            s.slot=std::to_string(draw.material_slot);
        }
    }else{
        const auto& bsp=*scene.bsp_source;
        names=bsp.texture_names;
        for(std::size_t i=0;i<bsp.sectors.size();++i){
            const auto& sector=bsp.sectors[i];
            // The reader emits groups on first occurrence in the sector,
            // not in numeric slot order. Keep the original material window.
            std::set<std::uint16_t> seen;
            for(const auto& triangle:sector.triangles){
                if(!seen.insert(triangle.material).second)continue;
                if(seen.size()>sector.drawCount)throw std::logic_error("BSP material group overflow");
                auto& s=sources.at(sector.firstDraw+seen.size()-1);
                s.node="sector/"+std::to_string(i);
                s.slot=std::to_string(sector.materialWindowBase+triangle.material);
            }
            if(seen.size()!=sector.drawCount)throw std::logic_error("BSP material groups differ from source");
        }
    }
    for(std::size_t i=0;i<sources.size();++i){
        const auto& draw=scene.draws[i];
        auto& s=sources[i];
        if(draw.diffuse>=0)s.texture=names.at(draw.diffuse);
        if(draw.lightmap>=0 && std::size_t(draw.lightmap)<names.size())s.lightmap=names[draw.lightmap];
        if(draw.first>scene.vertices.size() || draw.count>scene.vertices.size()-draw.first)
            throw std::invalid_argument("scene inspection geometry range");
        auto geometry=std::make_shared<portable::SceneGeometry>();
        const auto first=scene.vertices.begin()+draw.first;
        geometry->triangles.assign(first,first+draw.count);
        if(draw.count)for(unsigned axis=0;axis<3;++axis){
            auto& lo=geometry->minimum[axis];auto& hi=geometry->maximum[axis];
            lo=hi=first->position[axis];
            for(const auto& v:geometry->triangles){
                lo=std::min(lo,v.position[axis]);hi=std::max(hi,v.position[axis]);
            }
        }
        s.geometry=std::move(geometry);
    }
    return sources;
}
Bind::Bind(const Sources& sources,std::size_t index) noexcept:previous_(inspector.bound){
    inspector.bound=index<sources.size()?&sources[index]:nullptr;
}
Bind::~Bind(){inspector.bound=previous_;}
bool Bound() noexcept{return inspector.bound && inspector.active;}
std::optional<std::array<float,3>> Capture(const AtomicBatch& batch,const std::array<float,16>& objectToWorld,
        const std::array<float,16>& mvp,const std::optional<portable::RenderCamera>& camera,
        const portable::RenderFogRuntimeState& fog,unsigned width,unsigned height,
        bool srgb,std::array<float,4>& color,portable::SceneMaterial** captured){
    auto& view=*inspector.active;
    auto& frame=view.data;
    const auto& source=*inspector.bound;
    if(frame.materials.empty()){
        frame.width=width;frame.height=height;frame.camera=camera;frame.fog=fog;
    }
    std::string member=source.member;
    if(member.empty())member="gamedata/palworld/"+frame.scene+"/"+frame.scene.substr(frame.scene.rfind('/')+1)+".bsp";
    const auto object=member+"#"+source.node;
    const auto slot=object+"/material/"+source.slot;
    const auto patch=inspector.patches.find(slot);
    if(patch!=inspector.patches.end())for(unsigned i=0;i<3;++i)color[i]*=patch->second.rgb[i];
    const auto [it,added]=view.ids.emplace(slot,frame.materials.size()+1);
    if(added){
        portable::SceneMaterial m;
        m.object=object;m.slot=slot;m.texture=source.texture;m.lightmap=source.lightmap;
        m.source=std::move(member);m.shader=inspector.shader;
        m.geometry=source.geometry;m.objectToWorld=objectToWorld;m.mvp=mvp;m.color=color;
        m.cutoff=batch.alphaCutoff;m.blend=batch.blend;m.culling=batch.culling;m.sky=batch.sky;
        if(patch!=inspector.patches.end())m.owner=patch->second.owner;
        frame.materials.push_back(std::move(m));
    }
    // Borrow only until the next capture; the next draw may append.
    if(captured)*captured=&frame.materials[it->second-1];
    if(!frame.pick)return {};
    const auto id=it->second;
    if(id>=262144)throw std::overflow_error("too many scene pick slots");
    const auto channel=[srgb](std::size_t value){
        const auto c=float(value&255u)/255.f;
        if(!srgb)return c;
        return c<=0.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);
    };
    return std::array<float,3>{channel(id),channel(id>>8),channel((id>>16)|(CheckBits(id,frame.serial)<<2))};
}
}
}
