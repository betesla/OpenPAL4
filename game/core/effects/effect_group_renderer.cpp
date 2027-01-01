#include "core/effects/effect_group_renderer.h"
#include "core/effects/particle_draw.h"
#include "core/effects/battle_look.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_rump_shadow.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_thunder.h"
#include "core/effects/render_backend.h"
#include <algorithm>
#include <set>
#include <string>
#include <stdexcept>

namespace pal4::portable {
namespace {void Require(bool v,const char* m){if(!v)throw std::logic_error(m);}}
namespace {
const char* ObjectClass(const EffectSequence& sequence,std::size_t index){
    if(sequence.Camera(index))return "CameraObject";
    if(sequence.Clump(index))return "ClumpObject";
    if(sequence.Particle(index))return "RtkPrtStdAtomicObject";
    if(sequence.Cylinder(index))return "CylinderObject";
    if(sequence.Thunder(index))return "ThunderObject";
    if(sequence.Strip(index))return "StripObject";
    if(sequence.DynamicStrip(index))return "DynamicStripObject";
    if(sequence.Billboard(index))return "BillBordObject";
    if(sequence.SequenceAnim(index))return "SequnceAnimObject";
    if(sequence.Nested(index))return "EffectObject";
    if(sequence.Sound(index))return "Sound3DObject";
    if(sequence.IsDummy(index))return "Dummy";
    return "unknown";
}
std::string UnboundVisual(const EffectDialog& dialog,const EffectSequence& sequence,
                          std::size_t index){
    const auto runtime_id=dialog.RuntimeId();
    return "effect group visual is not bound: dialog_identity="+
        std::to_string(dialog.RuntimeIdentity())+" dialog_id="+
        (runtime_id?std::to_string(*runtime_id):std::string("<none>"))+
        " object_index="+std::to_string(index)+" object_id='"+
        std::string(sequence.ObjectName(index))+"' class='"+
        ObjectClass(sequence,index)+"'";
}
}
namespace {
enum class Layer { background, beams, geometry, foreground, overlay, child };

// Preserve document order inside each layer. The particle flag (byte 9)
// and the billboard/strip flag (byte 8) have opposite meanings.
Layer DrawLayer(const EffectSequence& sequence,std::size_t i){
    if(const auto* particle=sequence.Particle(i))
        return particle->RenderBeforeClump()?Layer::background:Layer::foreground;
    // Early lights must shine through a translucent shell, not fail its
    // depth test afterwards. Late flares go over the foreground particles.
    if(const auto* billboard=sequence.Billboard(i))
        return billboard->RenderLast()?Layer::overlay:Layer::background;
    if(const auto* strip=sequence.Strip(i))
        return strip->RenderLast()?Layer::overlay:Layer::background;
    if(sequence.Cylinder(i))return Layer::beams;
    return sequence.Nested(i)?Layer::child:Layer::geometry;
}
}
struct EffectGroupRenderer::Impl {
    struct Resource {Scene mesh;std::unique_ptr<EffectRenderer> renderer;std::unique_ptr<ActorRenderer> actor;Layer layer{};};
    struct Command {EffectRenderer* renderer{};ActorRenderer* actor{};std::vector<Vertex> vertices;std::vector<pal4::portable::Draw> draws;EffectMatrix transform;EffectRenderState state;std::vector<DrawAppearance> appearance;std::uint32_t color{};std::vector<Matrix> frames;Layer layer{Layer::geometry};std::vector<ParticleInstance> instances;};
    RenderBackend& backend;const EffectPlayback* playback{};std::map<std::uint64_t,std::vector<Resource>> resources;std::vector<Command> commands;
    explicit Impl(RenderBackend& b):backend(b){}

    // A child light must precede both a translucent shell's depth write
    // and the parent's smoke. Beams follow the early sprites but still
    // precede geometry. Preserve submission order inside each pass.
    void OrderLights(std::size_t start){
        auto first=commands.begin()+start;
        for(const auto layer:{Layer::background,Layer::beams}){
            const auto inPass=[=](const Command& c){return c.layer==layer;};
            first=std::find_if_not(first,commands.end(),inPass);
            if(std::any_of(first,commands.end(),inPass))
                first=std::stable_partition(first,commands.end(),inPass);
        }
    }

    // Keep model runs inside their effect. Alpha-blended clumps write depth:
    // submitting a near ice shard first hides the translucent ones behind it.
    // Never sort through a sprite, an overlay or another playback handle.
    void OrderModels(std::size_t start,const std::array<float,3>& eye){
        const auto distance=[&](const Command& command){
            const auto& m=command.transform;
            const float x=m[12]-eye[0],y=m[13]-eye[1],z=m[14]-eye[2];
            return x*x+y*y+z*z;
        };
        const auto model=[](const Command& command){return command.actor!=nullptr;};
        auto it=commands.begin()+start;
        while(it!=commands.end()){
            const auto first=std::find_if(it,commands.end(),model);
            it=std::find_if_not(first,commands.end(),model);
            if(it-first>1)
                std::stable_sort(first,it,[&](const Command& a,const Command& b){
                    return distance(a)>distance(b);
                });
        }
    }
    void Add(Resource& r,const EffectMatrix& transform,const EffectRenderState& state,std::vector<DrawAppearance> appearance={}){
        commands.push_back({r.renderer.get(),nullptr,r.mesh.vertices,r.mesh.draws,transform,state,std::move(appearance),0,{},r.layer});
    }
    void AddActor(Resource& r,const EffectMatrix& transform,std::uint32_t color,const std::vector<Matrix>& frames){commands.push_back({nullptr,r.actor.get(),{},{},transform,{}, {},color,frames});}
};
EffectGroupRenderer::EffectGroupRenderer(RenderBackend& b):impl_(std::make_unique<Impl>(b)){}
EffectGroupRenderer::~EffectGroupRenderer()=default;
void EffectGroupRenderer::BindPlayback(const EffectPlayback& playback){Require(!impl_->playback||impl_->playback==&playback,"effect geometry queue belongs to another group");impl_->playback=&playback;}
void EffectGroupRenderer::PrepareFromCamera(const EffectPlayback& playback,const RenderCamera& pose,
                                            EffectParticleLook look){
    const auto axes=ParticleCameraAxes(pose);
    PrepareView(playback,axes,pose.eye,look,&pose);
}
void EffectGroupRenderer::Prepare(const EffectPlayback& playback,const Matrix& view_projection,
                                  const std::array<float,3>& camera,EffectParticleLook look){
    PrepareView(playback,view_projection,camera,look,nullptr);
}
void EffectGroupRenderer::PrepareView(const EffectPlayback& playback,const Matrix& view_projection,
                                      const std::array<float,3>& camera,EffectParticleLook look,
                                      const RenderCamera* pose){
    BindPlayback(playback);auto& p=*impl_;Require(p.commands.empty(),"effect geometry queue must be consumed or cleared before prepare");std::set<std::uint64_t> visited;
    try{
        ParticleStyle style;
        std::function<void(const EffectDialog&)> visit=[&](const EffectDialog& dialog){
            const auto identity=dialog.RuntimeIdentity();visited.insert(identity);const auto& sequence=dialog.Sequence();
            auto& resources=p.resources[identity];if(resources.empty())resources.resize(sequence.ObjectCount());
            Require(resources.size()==sequence.ObjectCount(),"effect dialog resource count changed during its lifetime");
            const auto count=sequence.ObjectCount();
            for(std::size_t i=0;i<count;++i)resources[i].layer=DrawLayer(sequence,i);
            std::size_t foreground{},children{};
            for(const auto pass:{Layer::background,Layer::beams,Layer::geometry,Layer::foreground,Layer::overlay,Layer::child}){
              if(pass==Layer::foreground)foreground=p.commands.size();
              if(pass==Layer::child)children=p.commands.size();
              for(std::size_t i=0;i<count;++i){
                if(resources[i].layer!=pass)continue;
                auto& r=resources[i];
                for(std::size_t pool=0;pool<sequence.ShadowCount(i);++pool){
                  const auto* shadow=sequence.ShadowAt(i,pool);
                  for(std::size_t child=0;child<shadow->ChildCount();++child){
                    if(!dialog.ShadowQueued(i,pool*1024u+child))continue;
                    if(const auto* clump=shadow->ClumpChild(child)){
                        if(!clump->Visible() || !dialog.RenderAllowedTransform(clump->Transform(),camera))continue;
                        if(!r.actor){Require(!r.renderer,"ClumpObject shadow has a mesh renderer");r.actor=p.backend.createActor();r.actor->Build(clump->Model());}
                        p.AddActor(r,clump->Transform(),clump->MaterialColor(),clump->Frames());
                        continue;
                    }
                    const auto visual=shadow->Child(child);
                    if(!visual.visible || !dialog.RenderAllowedTransform(visual.transform,camera))continue;
                    if(!r.renderer){Require(!r.actor,"shadow source has an actor renderer");r.mesh=visual.mesh;r.renderer=p.backend.createEffect();r.renderer->Build(r.mesh.textures);}
                    r.mesh=visual.mesh;p.Add(r,visual.transform,visual.state,visual.appearance);
                  }
                }
                if(const auto* nested=sequence.Nested(i)){if(dialog.Queued(i))(void)nested->RenderEnabled();if(const auto* child=nested->Child())visit(*child);continue;}
                if(!dialog.Queued(i)||!sequence.HasObject(i)||sequence.IsDummy(i)||sequence.Sound(i))continue;
                // NativeParticleEffectFactory::Draw dispatches CameraObject
                // vtable slot +76 (byte offset +0x4c) to 0x5a6010, whose live
                // body is `retn 4`; it has no geometry renderer of its own.
                if(sequence.Camera(i))continue;
                if(!dialog.RenderAllowed(i,camera,sequence.Particle(i)?look.distance_radius:1200.f))continue;
                if(!r.renderer&&!r.actor){
                    if(const auto* clump=sequence.Clump(i)){r.actor=p.backend.createActor();r.actor->Build(clump->Model());}
                    else if(const auto* particle=sequence.Particle(i))r.mesh=CreateParticleDrawMesh(*particle);
                    else if(const auto* cylinder=sequence.Cylinder(i))r.mesh=cylinder->Mesh();
                    else if(const auto* thunder=sequence.Thunder(i))r.mesh=thunder->Mesh();
                    else if(const auto* strip=sequence.Strip(i))r.mesh=strip->Mesh();
                    else if(const auto* strip=sequence.DynamicStrip(i))r.mesh=strip->Mesh();
                    else if(const auto* billboard=sequence.Billboard(i))r.mesh=billboard->Mesh();
                    else if(const auto* anim=sequence.SequenceAnim(i))r.mesh=anim->Mesh();
                    else throw std::logic_error(UnboundVisual(dialog,sequence,i));
                    if(!r.actor){r.renderer=p.backend.createEffect();r.renderer->Build(r.mesh.textures);}
                }
                EffectRenderState state;
                if(const auto* clump=sequence.Clump(i)){
                    if(clump->Visible())p.AddActor(r,clump->Transform(),clump->MaterialColor(),clump->Frames());
                }else if(const auto* particle=sequence.Particle(i)){
                    std::size_t offset=0;
                    if(r.renderer->SupportsParticleInstances() &&
                       PrepareParticleInstances(r.mesh,*particle,view_projection,look,
                           [&](auto&& instances,const auto& drawState){
                               if(!style.native()){
                                   style.select(instances,offset,drawState.source==EffectBlendFactor::one);
                                   if(instances.empty())return;
                               }
                               Impl::Command command{};
                               command.renderer=r.renderer.get();
                               command.layer=r.layer;
                               command.state=drawState;
                               command.instances=std::move(instances);
                               p.commands.push_back(std::move(command));
                           }))continue;
                    PrepareParticleDraws(r.mesh,*particle,view_projection,look,
                        [&](const auto& transform,const auto& draw_state,auto appearance){
                            if(!style.native() && !appearance.empty() && !style.keep(offset++))return;
                            p.Add(r,transform,draw_state,{appearance.begin(),appearance.end()});
                            if(style.native())return;
                            auto& packet=p.commands.back();
                            const bool additive=draw_state.source==EffectBlendFactor::one;
                            if(appearance.empty())style.vertices(packet,additive);
                            else for(auto& tint:packet.appearance)
                                for(unsigned k=additive?0:3;k<4;++k)tint.color[k]*=float(style.opacity)*.01f;
                        });
                }else if(const auto* billboard=sequence.Billboard(i)){
                    if(billboard->Visible()){
                        const auto transform=pose?billboard->DrawTransform(*pose):billboard->Transform();
                        p.Add(r,transform,billboard->RenderState(),billboard->Appearance());
                    }
                }else if(const auto* anim=sequence.SequenceAnim(i)){
                    if(anim->Visible()){r.mesh.vertices=anim->Mesh().vertices;p.Add(r,anim->Transform(),anim->RenderState(),anim->Appearance());}
                }else if(const auto* strip=sequence.Strip(i)){
                    if(strip->Visible()){r.mesh.vertices=strip->Mesh().vertices;p.Add(r,strip->Transform(),strip->RenderState(),strip->Appearance());}
                }else if(const auto* strip=sequence.DynamicStrip(i)){
                    if(strip->Visible()){r.mesh=strip->Mesh();p.Add(r,IdentityEffectMatrix(),strip->RenderState());}
                }else if(const auto* thunder=sequence.Thunder(i)){
                    if(thunder->Visible() && !thunder->Mesh().draws.empty()){
                        r.mesh.vertices=thunder->Mesh().vertices;
                        r.mesh.draws=thunder->Mesh().draws;
                        p.Add(r,thunder->Transform(),thunder->RenderState(),thunder->Appearance());
                    }
                }else{
                    const auto& cylinder=*sequence.Cylinder(i);if(!cylinder.Visible())continue;
                    state.destination=cylinder.Additive()?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;
                    p.Add(r,cylinder.Transform(),state,cylinder.Appearance());
                }
              }
            }
            // Child models join the world pass before the parent's foreground
            // particles. Do not move the child's additive strips/sprites with
            // them: those must still composite after the parent's PTank.
            if(children>foreground && p.commands.size()>children){
                auto begin=p.commands.begin()+children;
                const auto isModel=[](const auto& command){return command.actor!=nullptr;};
                if(std::any_of(begin,p.commands.end(),isModel)){
                    const auto firstMesh=std::stable_partition(begin,p.commands.end(),isModel);
                    std::rotate(p.commands.begin()+foreground,begin,firstMesh);
                }
            }
        };
        playback.Visit([&](unsigned,const EffectDialog& dialog){
            // Nested children inherit their live root's look; unrelated effects
            // (including a recycled dialog with no matching lease) stay native.
            if(battleLook && battleLook->playback==&playback && battleLook->style)
                style=battleLook->style(dialog);
            const auto start=p.commands.size();
            visit(dialog);
            p.OrderLights(start);
            p.OrderModels(start,camera);
        });
        for(auto i=p.resources.begin();i!=p.resources.end();)if(!visited.contains(i->first))i=p.resources.erase(i);else ++i;
    }catch(...){p.commands.clear();throw;}
}
std::uint32_t EffectGroupRenderer::Draw(){
    auto& p=*impl_;
    struct Clear {Impl& p;~Clear(){p.commands.clear();}} clear{p};
    std::uint32_t triangles{};
    for(const auto& c:p.commands){
        if(c.actor){
            c.actor->SetInstanceMatrix(c.transform);
            c.actor->SetMaterialColor(c.color);
            if(!c.frames.empty())c.actor->SetFrames(c.frames);
            p.backend.drawEffectClump(*c.actor);
            triangles+=static_cast<std::uint32_t>(c.actor->stats().triangles);
        }else if(!c.instances.empty()){
            triangles+=c.renderer->RenderParticles(c.instances,c.state);
        }else{
            triangles+=c.renderer->Render(c.vertices,c.draws,c.transform,c.state,c.appearance);
        }
    }
    return triangles;
}
void EffectGroupRenderer::ClearQueued()noexcept{impl_->commands.clear();}
bool EffectGroupRenderer::EmptyResources()const noexcept{return impl_->resources.empty();}
std::size_t EffectGroupRenderer::QueuedCount()const noexcept{return impl_->commands.size();}
EffectGroupRenderer::Snapshot EffectGroupRenderer::Capture()const{Require(impl_->commands.empty(),"cannot capture pending effect geometry");Snapshot result;for(const auto& [id,resources]:impl_->resources){auto& out=result[id];for(const auto& r:resources){Require(!r.actor,"ClumpObject effect resource checkpoint is not bound");out.push_back({r.mesh,bool(r.renderer)});}}return result;}
void EffectGroupRenderer::Restore(const Snapshot& snapshot){Require(impl_->commands.empty()&&impl_->resources.empty(),"effect resources must be empty before restore");std::map<std::uint64_t,std::vector<Impl::Resource>> restored;for(const auto& [id,resources]:snapshot){auto& out=restored[id];for(const auto& entry:resources){Impl::Resource r;r.mesh=entry.mesh;if(entry.uploaded){r.renderer=impl_->backend.createEffect();r.renderer->Build(r.mesh.textures);}out.push_back(std::move(r));}}impl_->resources=std::move(restored);}
}
