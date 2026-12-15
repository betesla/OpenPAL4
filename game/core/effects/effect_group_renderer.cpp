#include "core/effects/effect_group_renderer.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_rump_shadow.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_thunder.h"
#include "core/effects/render_backend.h"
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
struct EffectGroupRenderer::Impl {
    struct Resource {Scene mesh;std::unique_ptr<EffectRenderer> renderer;std::unique_ptr<ActorRenderer> actor;};
    struct Command {EffectRenderer* renderer{};ActorRenderer* actor{};std::vector<Vertex> vertices;std::vector<pal4::portable::Draw> draws;EffectMatrix transform;EffectRenderState state;std::vector<DrawAppearance> appearance;std::uint32_t color{};std::vector<Matrix> frames;};
    RenderBackend& backend;const EffectPlayback* playback{};std::map<std::uint64_t,std::vector<Resource>> resources;std::vector<Command> commands;
    explicit Impl(RenderBackend& b):backend(b){}
    void Add(Resource& r,const EffectMatrix& transform,const EffectRenderState& state,std::vector<DrawAppearance> appearance={}){
        commands.push_back({r.renderer.get(),nullptr,r.mesh.vertices,r.mesh.draws,transform,state,std::move(appearance),0});
    }
    void AddActor(Resource& r,const EffectMatrix& transform,std::uint32_t color,const std::vector<Matrix>& frames){commands.push_back({nullptr,r.actor.get(),{},{},transform,{}, {},color,frames});}
};
EffectGroupRenderer::EffectGroupRenderer(RenderBackend& b):impl_(std::make_unique<Impl>(b)){}
EffectGroupRenderer::~EffectGroupRenderer()=default;
void EffectGroupRenderer::BindPlayback(const EffectPlayback& playback){Require(!impl_->playback||impl_->playback==&playback,"effect geometry queue belongs to another group");impl_->playback=&playback;}
void EffectGroupRenderer::Prepare(const EffectPlayback& playback,const Matrix& view_projection,
                                  const std::array<float,3>& camera,EffectParticleLook look){
    BindPlayback(playback);auto& p=*impl_;Require(p.commands.empty(),"effect geometry queue must be consumed or cleared before prepare");std::set<std::uint64_t> visited;
    try{
        std::function<void(const EffectDialog&)> visit=[&](const EffectDialog& dialog){
            const auto identity=dialog.RuntimeIdentity();visited.insert(identity);const auto& sequence=dialog.Sequence();
            auto& resources=p.resources[identity];if(resources.empty())resources.resize(sequence.ObjectCount());
            Require(resources.size()==sequence.ObjectCount(),"effect dialog resource count changed during its lifetime");
            for(std::size_t i=0;i<sequence.ObjectCount();++i){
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
                    else if(const auto* particle=sequence.Particle(i))r.mesh=particle->IsCollection()?particle->CollectionTemplate().Mesh():CreateParticleScene(*particle);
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
                    if(!particle->Visible())continue;
                    Require(particle->SourceBlend()==5&&(particle->DestinationBlend()==2||particle->DestinationBlend()==6),"effect particle blend is not bound");
                    state.destination=particle->DestinationBlend()==2?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;
                    state.particle_look=look;
                    if(particle->IsCollection()){
                        for(const auto* visual:particle->CollectionVisuals()){
                            const auto color=visual->CollectionColor();if(!color[3])continue;std::array<float,4> rgba{};for(unsigned c=0;c<4;++c)rgba[c]=float(color[c])/255.f;
                            p.Add(r,visual->Transform(),state,{{true,rgba}});
                        }
                    }else{UpdateParticleScene(r.mesh,*particle,view_projection);p.Add(r,IdentityEffectMatrix(),state);}
                }else if(const auto* billboard=sequence.Billboard(i)){
                    if(billboard->Visible())p.Add(r,billboard->Transform(),billboard->RenderState(),billboard->Appearance());
                }else if(const auto* anim=sequence.SequenceAnim(i)){
                    if(anim->Visible()){r.mesh.vertices=anim->Mesh().vertices;p.Add(r,anim->Transform(),anim->RenderState(),anim->Appearance());}
                }else if(const auto* strip=sequence.Strip(i)){
                    if(strip->Visible()){r.mesh.vertices=strip->Mesh().vertices;p.Add(r,strip->Transform(),strip->RenderState(),strip->Appearance());}
                }else if(const auto* strip=sequence.DynamicStrip(i)){
                    if(strip->Visible()){r.mesh=strip->Mesh();p.Add(r,IdentityEffectMatrix(),strip->RenderState());}
                }else if(const auto* thunder=sequence.Thunder(i)){
                    if(thunder->Visible()){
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
        };
        playback.Visit([&](unsigned,const EffectDialog& dialog){visit(dialog);});
        for(auto i=p.resources.begin();i!=p.resources.end();)if(!visited.contains(i->first))i=p.resources.erase(i);else ++i;
    }catch(...){p.commands.clear();throw;}
}
std::uint32_t EffectGroupRenderer::Draw(){auto& p=*impl_;struct Clear {Impl& p;~Clear(){p.commands.clear();}} clear{p};std::uint32_t triangles{};for(const auto& c:p.commands){if(c.actor){c.actor->SetInstanceMatrix(c.transform);c.actor->SetMaterialColor(c.color);if(!c.frames.empty())c.actor->SetFrames(c.frames);c.actor->Render();triangles+=static_cast<std::uint32_t>(c.actor->stats().triangles);}else triangles+=c.renderer->Render(c.vertices,c.draws,c.transform,c.state,c.appearance);}return triangles;}
void EffectGroupRenderer::ClearQueued()noexcept{impl_->commands.clear();}
bool EffectGroupRenderer::EmptyResources()const noexcept{return impl_->resources.empty();}
std::size_t EffectGroupRenderer::QueuedCount()const noexcept{return impl_->commands.size();}
EffectGroupRenderer::Snapshot EffectGroupRenderer::Capture()const{Require(impl_->commands.empty(),"cannot capture pending effect geometry");Snapshot result;for(const auto& [id,resources]:impl_->resources){auto& out=result[id];for(const auto& r:resources){Require(!r.actor,"ClumpObject effect resource checkpoint is not bound");out.push_back({r.mesh,bool(r.renderer)});}}return result;}
void EffectGroupRenderer::Restore(const Snapshot& snapshot){Require(impl_->commands.empty()&&impl_->resources.empty(),"effect resources must be empty before restore");std::map<std::uint64_t,std::vector<Impl::Resource>> restored;for(const auto& [id,resources]:snapshot){auto& out=restored[id];for(const auto& entry:resources){Impl::Resource r;r.mesh=entry.mesh;if(entry.uploaded){r.renderer=impl_->backend.createEffect();r.renderer->Build(r.mesh.textures);}out.push_back(std::move(r));}}impl_->resources=std::move(restored);}
}
