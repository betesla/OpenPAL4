#include "core/extensions/actors/actors.h"
#include "core/extensions/actors/render_policy.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <tuple>

namespace pal4::actors {
namespace {
using Json = nlohmann::json;
thread_local std::weak_ptr<Service> active;
thread_local std::string renderContext="startup";
std::mutex modelGuard;
std::map<std::weak_ptr<const portable::ActorDffSource>,std::string,std::owner_less<>> models;

void Need(bool ok,const char* code) {
    if (!ok) throw std::invalid_argument(code);
}
std::string Key(const Json& item) {
    auto key=item.get<std::string>();
    Need(!key.empty() && key.size()<=96 && key.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.:")==std::string::npos
        && key.find("..")==std::string::npos,"actors.id");
    return key;
}
unsigned Index(const Json& item,unsigned limit) {
    Need(item.is_number_unsigned() && item.get<std::uint64_t>()<limit,"actors.index");
    return item.get<unsigned>();
}
template<class T> void Finite(const T& v) {
    for (auto f:v) Need(std::isfinite(f),"actors.finite");
}
Vector Delta(const Json& item) {
    Need(item.is_array() && item.size()==3,"actors.delta");
    auto v=item.get<Vector>();
    Finite(v);
    for (auto value:v) Need(std::abs(value)<=1000.f,"actors.offset");
    return v;
}
void ValidateRig(const Actor& actor) {
    const auto count=portable::ActorSkinFrameCount(actor);
    Need(count && !actor.mesh.vertices.empty() && actor.influences.size()==actor.mesh.vertices.size(),"actors.mesh");
    for (const auto& p:actor.palettes) Need(p.frame<count,"actors.palette");
    for (const auto& i:actor.influences) {
        Finite(i.weights);
        for (unsigned j=0;j<4;++j)
            Need(!i.weights[j] || i.bones[j]<actor.palettes.size(),"actors.influence");
    }
    if (actor.bind_normals) Need(actor.bind_normals->size()==actor.mesh.vertices.size(),"actors.normalCount");
}
void Normals(const Actor& actor,Batch& result) {
    if (!actor.bind_normals) return;
    std::vector<Matrix> matrices;
    for (const auto& p:actor.palettes)
        matrices.push_back(portable::MultiplyActorMatrices(result.pose[p.frame],p.inverse_bind));
    result.normals.resize(result.vertices.size());
    for (std::size_t i=0;i<result.vertices.size();++i) {
        const auto& source=actor.bind_normals->at(i);
        const auto& weights=actor.influences[i];
        for (unsigned j=0;j<4;++j) {
            if (!weights.weights[j]) continue;
            const auto& m=matrices[weights.bones[j]];
            for (unsigned axis=0;axis<3;++axis)
                result.normals[i][axis]+=weights.weights[j]*(m[axis]*source[0]+m[4+axis]*source[1]+m[8+axis]*source[2]);
        }
    }
}
}

Stack::Stack(const Actor& actor,std::vector<Pose> pose,std::vector<Skin> skin)
    :actor_(actor),pose_(std::move(pose)),skin_(std::move(skin)) {
    ValidateRig(actor);
}
const Batch* Stack::Evaluate(Sample clock,std::span<const Matrix> input) {
    if (last_ && *last_==clock) return valid_ ? &*valid_ : nullptr;
    ++evaluations_;
    last_=clock;
    try {
        Need(input.size()==portable::ActorSkinFrameCount(actor_) && std::isfinite(clock.seconds)
             && std::isfinite(clock.blend),"actors.sample");
        Batch candidate;
        candidate.pose.assign(input.begin(),input.end());
        for (const auto& step:pose_) step(clock,candidate.pose);
        for (const auto& m:candidate.pose) Finite(m);
        portable::SkinActorFrames(actor_,candidate.pose,candidate.vertices);
        Normals(actor_,candidate);
        for (const auto& step:skin_) step(clock,candidate.vertices,candidate.normals);
        for (const auto& v:candidate.vertices) {
            Finite(v.position); Finite(v.color); Finite(v.uv0); Finite(v.uv1);
        }
        for (auto& n:candidate.normals) {
            Finite(n);
            const auto length=std::hypot(n[0],n[1],n[2]);
            Need(std::isfinite(length),"actors.normal");
            if (length>0) for (auto& axis:n) axis/=length;
        }
        valid_=std::move(candidate);
    } catch (const std::exception&) {
        // Never publish a partially written frame. If no valid result exists,
        // the caller keeps the regular animation sample.
    }
    return valid_ ? &*valid_ : nullptr;
}

struct Service::Plan {
    Source source;
    struct Patch {
        std::string model,action;
        unsigned material{},bone{};
        std::map<unsigned,unsigned> channels;
        Vector pose{},skin{},normal{};
        Vector tint{1,1,1};
    };
    std::vector<Patch> patches;
    std::map<std::string,std::pair<std::string,std::string>> group;
    std::map<std::string,std::string> actions;
    std::string rig;
    std::optional<unsigned> leader,observer;
    Route route;
};

Service::Service(Source source) {
    Need(!source.package.empty() && !source.author.empty() && !source.digest.empty() &&
         !source.lock.empty() && source.text.size()<=256*1024,"actors.source");
    auto plan=std::make_shared<Plan>();
    const auto doc=Json::parse(source.text);
    Need(doc.at("format")==1,"actors.format");
    std::set<std::string> ids;
    if (doc.contains("local")) {
        const auto& patches=doc.at("local");
        Need(patches.is_array() && patches.size()<=64,"actors.local");
        for (const auto& patch:patches) {
            Need(ids.insert(Key(patch.at("id"))).second,"actors.duplicate");
            Plan::Patch p;
            p.model=Key(patch.at("model"));
            if (patch.contains("action")) p.action=Key(patch.at("action"));
            if (patch.contains("tint")) {
                p.tint=Delta(patch.at("tint"));
                for (auto c:p.tint) Need(c>=0 && c<=1,"actors.tint");
            }
            if (patch.contains("material")) {
                p.material=Index(patch.at("material"),65536);
                const auto& channels=patch.at("channels");
                Need(channels.is_object(),"actors.channels");
                for (const auto& [key,value]:channels.items()) {
                    const auto channel=std::string_view("rgba").find(key);
                    Need(key.size()==1 && channel<4,"actors.channel");
                    p.channels.emplace(static_cast<unsigned>(channel),Index(value,256));
                }
            }
            if (patch.contains("pose")) {
                p.bone=Index(patch.at("bone"),65536);
                p.pose=Delta(patch.at("pose"));
            }
            if (patch.contains("skin")) p.skin=Delta(patch.at("skin"));
            if (patch.contains("normal")) p.normal=Delta(patch.at("normal"));
            plan->patches.push_back(std::move(p));
        }
    }
    if (doc.contains("group")) {
        const auto& group=doc.at("group");
        plan->rig=Key(group.at("rig"));
        for (const char* scene:{"explore","combat","story"}) {
            const auto& model=group.at(scene);
            plan->group[scene]={Key(model.at("body")),Key(model.at("shadow"))};
        }
        Need(group.at("actions").is_object(),"actors.actions");
        for (const auto& [action,clip]:group.at("actions").items())
            plan->actions.emplace(Key(action),Key(clip));
    }
    if (doc.contains("leader")) plan->leader=Index(doc.at("leader"),4);
    if (doc.contains("observer")) plan->observer=Index(doc.at("observer"),4);
    if (doc.contains("journey")) {
        const auto& trip=doc.at("journey");
        plan->route={Key(trip.at("id")),Key(trip.at("target")),Index(trip.at("progress"),0x80000000u)};
    }
    source.text.clear();
    plan->source=std::move(source);
    plan_=std::move(plan);
}

Outfit::Frame Outfit::SampleScene(const std::string& scene,const std::string& action,float seconds) const {
    const auto& model=scenes.at(scene);
    Frame result;
    portable::SampleActorClipFrames(*model.body,model.clips.at(action).get(),seconds,
                                    portable::AnimationTimeMode::clamp,result.pose);
    portable::SkinActorFrames(*model.body,result.pose,result.body);
    portable::SkinActorFrames(*model.shadow,result.pose,result.shadow);
    return result;
}

bool Service::Bind(const Catalog& catalog,std::span<const std::string> required) {
    if (plan_->group.empty() || required.empty()) return false;
    try {
        auto next=std::make_shared<Outfit>();
        const auto& source=plan_->source;
        next->package=source.package; next->author=source.author; next->digest=source.digest;
        next->lock=source.lock; next->generation=source.generation;
        next->actions=plan_->actions;
        for (const auto& id:required) Need(next->actions.contains(id),"actors.action");
        for (const auto& [scene,names]:plan_->group) {
            const auto& main=catalog.at(names.first);
            const auto& shadow=catalog.at(names.second);
            Need(main.actor && shadow.actor && main.rig==plan_->rig && shadow.rig==plan_->rig,"actors.rig");
            ValidateRig(*main.actor);
            ValidateRig(*shadow.actor);
            Need(!main.actor->borrowed_skin_bind_frames &&
                 portable::ActorSkinFrameCount(*shadow.actor)==main.actor->frames.size(),"actors.shadow");
            Outfit::Model model{main.actor,shadow.actor,{}};
            for (const auto& [action,clip]:next->actions) {
                const auto& clips=main.actor->clips;
                const auto found=std::find_if(clips.begin(),clips.end(),[&](const auto& c){return c.name==clip;});
                Need(found!=clips.end(),"actors.clip");
                auto loaded=main.actor->clip_loader?main.actor->clip_loader(clip):
                    std::shared_ptr<const portable::AnimationClip>(main.actor,&*found);
                Need(loaded && loaded->name==clip,"actors.load");
                const auto& animation=*loaded;
                Need(animation.duration>0 && std::isfinite(animation.duration) && !animation.tracks.empty(),"actors.animation");
                for (const auto& track:animation.tracks) {
                    Need(track.frame<main.actor->frames.size() && !track.keys.empty(),"actors.track");
                    float previous=-1;
                    for (const auto& key:track.keys) {
                        Need(std::isfinite(key.time) && key.time>=0 && key.time>=previous,"actors.key");
                        Finite(key.rotation); Finite(key.translation);
                        previous=key.time;
                    }
                }
                model.clips.emplace(action,std::move(loaded));
            }
            next->scenes.emplace(scene,std::move(model));
        }
        outfit_=std::move(next);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool Service::ApplyMaterial(std::string_view model,Actor& actor) const {
    if (!actor.render_bindings) return false;
    auto& colors=actor.render_bindings->materials;
    bool applied=false;
    for (const auto& patch:plan_->patches) {
        if (patch.model!=model || !patch.action.empty() || patch.material>=colors.size()) continue;
        for (const auto& [channel,value]:patch.channels) {
            colors[patch.material][channel]=static_cast<std::uint8_t>(value);
            applied=true;
        }
    }
    return applied;
}

void RegisterModel(const Actor& actor,std::string_view model) {
    if (!actor.dff_source) return;
    std::lock_guard guard(modelGuard);
    std::erase_if(models,[](const auto& entry){return entry.first.expired();});
    models[actor.dff_source]=model;
}
void SetRenderContext(std::string_view value) { renderContext=value; }
std::string ModelOf(const Actor& actor) {
    if (!actor.dff_source) return {};
    std::lock_guard guard(modelGuard);
    const auto it=models.find(actor.dff_source);
    return it==models.end()?std::string{}:it->second;
}

RenderPolicy Service::Decorate(std::string_view model,std::string_view action,const Actor& actor,
                               std::span<Matrix> snapshot) const {
    RenderPolicy result;
    if (model.empty() || snapshot.size()!=portable::ActorSkinFrameCount(actor)) return result;
    const bool shadow=actor.borrowed_skin_bind_frames.has_value();
    for (const auto& p:plan_->patches) {
        if (p.model!=model || (!p.action.empty() && p.action!=action)) continue;
        if (p.pose==Vector{} && p.skin==Vector{} && p.tint==Vector{1,1,1}) continue;
        if (!result.Enabled()) {
            result.owner=plan_->source.package;
            result.generation=plan_->source.generation;
            result.lock=plan_->source.lock;
            result.model=model;
            result.action=action;
            result.shadow=shadow;
        }
        if (!shadow) for(unsigned i=0;i<3;++i) result.tint[i]*=p.tint[i];
        if (p.pose==Vector{} && p.skin==Vector{}) continue;
        // Frames are clump-local, not bone-local. Move the entire descendants
        // of a translated bone. A shadow borrows the main frame index space.
        for (std::size_t frame=0;frame<snapshot.size();++frame) {
            auto parent=frame;
            if (!shadow) while (parent>p.bone) {
                const auto next=actor.frames[parent].parent;
                if (next<0 || static_cast<std::size_t>(next)>=parent) break;
                parent=static_cast<std::size_t>(next);
            }
            const bool affected=parent==p.bone || (shadow && !p.bone);
            for (unsigned axis=0;axis<3;++axis) {
                const auto delta=p.skin[axis]+(affected?p.pose[axis]:0.f);
                snapshot[frame][12+axis]+=delta;
                result.posed|=delta!=0;
            }
        }
    }
    return result;
}
void RenderPolicy::Apply(std::span<portable::DrawAppearance> styles) const {
    if (tint==Vector{1,1,1}) return;
    for (auto& style:styles) {
        if (!style.visible) continue;
        for (unsigned i=0;i<3;++i) style.color[i]*=tint[i];
        style.modulate_material=true;
    }
}
void RenderPolicy::Submitted(std::size_t atomic,bool prepared) const noexcept {
    try {
        static const auto file=[]()->std::filesystem::path{
#ifdef _WIN32
            if(const auto* trace=_wgetenv(L"PAL4_MOD_ACTOR_TRACE");trace && *trace)return trace;
            if(const auto* dev=_wgetenv(L"PAL4_MOD_DEV");dev && *dev)return std::filesystem::path(dev)/"actor-draw.jsonl";
#else
            if(const auto* trace=std::getenv("PAL4_MOD_ACTOR_TRACE");trace && *trace)return trace;
            if(const auto* dev=std::getenv("PAL4_MOD_DEV");dev && *dev)return std::filesystem::path(dev)/"actor-draw.jsonl";
#endif
            return {};
        }();
        if (file.empty() || model.empty()) return;
        static thread_local std::set<std::tuple<std::string,std::string,std::string,std::string,bool,bool>> seen;
        if (seen.size()>=1024 || !seen.emplace(lock,model,action,renderContext,shadow,prepared).second) return;
        std::ofstream stream(file,std::ios::app);
        stream<<Json{{"event","native.draw"},{"context",renderContext},{"model",model},{"action",action},{"owner",owner},
                     {"lock",lock},{"generation",generation},{"tint",tint},{"posed",posed},
                     {"shadow",shadow},{"atomic",atomic},{"prepared",prepared}}.dump()<<'\n';
    } catch (...) {} // Optional diagnostics never change rendering or presentation.
}

std::unique_ptr<Stack> Service::Playback(std::string_view model,const Actor& actor) const {
    std::vector<Stack::Pose> pose;
    std::vector<Stack::Skin> skin;
    for (const auto& patch:plan_->patches) {
        if (patch.model!=model || !patch.action.empty()) continue;
        if (patch.pose!=Vector{} && patch.bone<portable::ActorSkinFrameCount(actor))
            pose.push_back([bone=patch.bone,offset=patch.pose](const Sample&,std::span<Matrix> frames){
                for (unsigned i=0;i<3;++i) frames[bone][12+i]+=offset[i];
            });
        if (patch.skin!=Vector{} || patch.normal!=Vector{})
            skin.push_back([offset=patch.skin,normal=patch.normal](const Sample&,std::span<Vertex> vertices,
                                                                 std::span<Vector> normals){
                for (auto& vertex:vertices) for (unsigned i=0;i<3;++i) vertex.position[i]+=offset[i];
                for (auto& n:normals) for (unsigned i=0;i<3;++i) n[i]+=normal[i];
            });
    }
    if (pose.empty() && skin.empty()) return {};
    try {return std::make_unique<Stack>(actor,std::move(pose),std::move(skin));}
    catch (const std::invalid_argument&) {return {};}
}

Selection Service::Select(View view,unsigned original,unsigned trigger,unsigned camera,
                          std::span<const unsigned> legal) const {
    auto allowed=[&](std::optional<unsigned> id){
        return id && std::find(legal.begin(),legal.end(),*id)!=legal.end();
    };
    const bool follow=view==View::explore && allowed(plan_->observer);
    return {view==View::explore && allowed(plan_->leader)?*plan_->leader:original,
            trigger,follow?*plan_->observer:camera,follow};
}
Route Service::Travel() const {return plan_->route;}
bool Journey::Begin(std::string token,const Route& route,unsigned progress,bool eligible,bool testTeleport) {
    if (token.empty() || !active_.empty() || completed_.contains(token) || !eligible || testTeleport ||
        route.id.empty() || route.target.empty() || progress<route.requiredProgress) return false;
    target_=route.target; active_=std::move(token); flying_=false;
    return true;
}
bool Journey::Advance(std::string_view token,Event event,const Commit& commit) {
    if (active_.empty() || token!=active_) return false;
    if (event==Event::ready) {flying_=true;return false;}
    if (!commit || (event==Event::arrive && !flying_)) return false;
    // Consume before transfer: the arrival script may synchronously re-enter.
    completed_.insert(active_);
    auto receipt=std::exchange(active_,{});
    auto target=std::exchange(target_,{});
    commit(receipt,target);
    return true;
}
std::shared_ptr<Service> Active() {return active.lock();}
std::shared_ptr<Service> MountSource(std::optional<Source> source) {
    auto lease=source?std::make_shared<Service>(std::move(*source)):nullptr;
    active=lease;
    return lease;
}
} // namespace pal4::actors
