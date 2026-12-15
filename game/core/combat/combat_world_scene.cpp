#include "core/combat/combat_world_scene.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_roster.h"
#include "core/scene/world_manager_event_subscriptions.h"
#include "core/scene/world_manager_stage_events.h"
#include <algorithm>
#include <bit>
#include <exception>
#include <iterator>
#include <stdexcept>

namespace pal4::portable {
namespace {
struct Guard {
    bool& flag;
    explicit Guard(bool& value):flag(value){if(flag)throw std::logic_error("Combat world operation reentered");flag=true;}
    ~Guard(){flag=false;}
};
}
struct CombatWorldScene::Impl {
    CombatActorRegistry& registry;pal4::NativeScriptEventRouter& router;ICombatWorldModelServices& services;
    Scene owned_world;const Scene* world{};std::vector<CombatWorldEnvironment> environment;
    std::shared_ptr<ArenaSource> source;
    std::string area;
    std::array<std::uint32_t,4> subscriptions{};
    struct Member {ICombatSceneModel* model;bool ready;};
    std::vector<Member> models;
    const CombatRoster* roster{};
    bool busy{},rendering{},model_operation{},closed{};
    Impl(CombatActorRegistry& r,pal4::NativeScriptEventRouter& e,ICombatWorldModelServices& s):registry(r),router(e),services(s){}
    void Open(CombatWorldScene& owner,std::shared_ptr<ArenaSource> source,
              const std::string& scene,const Scene* leased_world){
        if(!source)throw std::invalid_argument("Combat world requires original resources");
        this->source=source;
        if(scene.empty())throw std::invalid_argument("Combat world requires an area name");
        area=scene;
        if(leased_world){
            if(leased_world->vertices.empty())throw std::invalid_argument("Combat world lease has an empty BSP");
            world=leased_world;
        }else{
            owned_world=source->ReadOriginalWorld("CombatWorld",scene);world=&owned_world;
        }
        const auto directory="gamedata\\PALWorld\\CombatWorld\\"+scene+"\\";
        for(const auto* kind:{"trans","clip","clipNA","water","sky"}){
            if(!source->ReadObjectMember(directory,scene+"_"+kind+".dff"))continue;
            environment.push_back({kind,source->ReadOriginalEnvironment("CombatWorld",scene,kind)});
        }
        try{
            for(std::size_t i=0;i<subscriptions.size();++i){
                const auto& binding=pal4::WorldManagerEventSubscriptions::kBindings[i];
                subscriptions[i]=router.Subscribe(router.Key(binding.name),3,[&owner,i](std::uint32_t payload){owner.Handle(i,payload);});
            }
        }catch(...){Unsubscribe();throw;}
    }
    void RequireMutable() const {
        if(closed || rendering)throw std::logic_error("Combat world is closed or rendering");
    }
    void Unsubscribe() noexcept {for(auto& value:subscriptions){if(value)(void)router.Unsubscribe(value);value=0;}}
};
CombatWorldScene::CombatWorldScene(std::shared_ptr<ArenaSource> source,std::string scene,
    CombatActorRegistry& registry,pal4::NativeScriptEventRouter& router,ICombatWorldModelServices& services)
    :impl_(std::make_unique<Impl>(registry,router,services)){
    impl_->Open(*this,std::move(source),scene,nullptr);
}
CombatWorldScene::CombatWorldScene(std::shared_ptr<ArenaSource> source,std::string scene,
    const Scene& leased_world,CombatActorRegistry& registry,
    pal4::NativeScriptEventRouter& router,ICombatWorldModelServices& services)
    :impl_(std::make_unique<Impl>(registry,router,services)){
    impl_->Open(*this,std::move(source),scene,&leased_world);
}
CombatWorldScene::~CombatWorldScene(){try{Close();}catch(...){std::terminate();}}
const Scene& CombatWorldScene::World() const noexcept{return *impl_->world;}
ArenaSource& CombatWorldScene::Source() const{if(!impl_->source)throw std::logic_error("Combat world source retired");return *impl_->source;}
std::string_view CombatWorldScene::Area() const noexcept{return impl_->area;}
const std::vector<CombatWorldEnvironment>& CombatWorldScene::Environment() const noexcept{return impl_->environment;}
std::size_t CombatWorldScene::ModelCount() const noexcept{return impl_->models.size();}
std::uint32_t CombatWorldScene::SceneJoinSubscription() const{return impl_->subscriptions[2];}
std::uint32_t CombatWorldScene::PlayerSceneJoinSubscription() const{return impl_->subscriptions[0];}
void CombatWorldScene::Activate(ICombatSceneModel& model){
    auto& s=*impl_;s.RequireMutable();Guard operation(s.model_operation);
    const auto view=model.View();
    if(!s.registry.Contains(view.parent))throw std::logic_error("foreign Combat world model");
    const auto kind=s.registry.Kind(view.parent);
    auto* expected=kind==CombatActorKind::monster?&s.registry.Monster(view.parent).ModelBinding().SceneModel():
        &s.registry.Player(view.parent).Cache().CurrentSceneModel();
    if(expected!=&model)
        throw std::logic_error("foreign Combat world model");
    auto found=std::find_if(s.models.begin(),s.models.end(),[&](const auto& member){return member.model==&model;});
    // Leave hides the cached child at the original offstage position but
    // retains its world and GPU membership. Stage entry has already restored
    // its formation position, so a rejoin must not bind the GPU model twice.
    if(found!=s.models.end() && found->ready)return;
    if(found==s.models.end()){
        s.models.push_back({&model,false});found=std::prev(s.models.end());
    }
    found->ready=false;
    s.services.Activate(view,*s.world);
    found->ready=true;
}
void CombatWorldScene::Deactivate(ICombatSceneModel& model){
    auto& s=*impl_;s.RequireMutable();Guard operation(s.model_operation);
    const auto found=std::find_if(s.models.begin(),s.models.end(),[&](const auto& member){return member.model==&model;});
    if(found==s.models.end())throw std::logic_error("Combat world model membership is missing");
    s.services.Deactivate(model.View(),*s.world);s.models.erase(found);
}
bool CombatWorldScene::Contains(const ICombatSceneModel& model) const noexcept{
    return std::any_of(impl_->models.begin(),impl_->models.end(),[&](const auto& member){return member.model==&model;});
}
void CombatWorldScene::RequireMutation(const ICombatSceneModel& model) const{
    const auto& s=*impl_;s.RequireMutable();
    if(s.model_operation || !Contains(model))throw std::logic_error("Combat world model mutation is unavailable");
}
void CombatWorldScene::Handle(std::size_t index,std::uint32_t payload){
    auto& s=*impl_;s.RequireMutable();if(s.model_operation)throw std::logic_error("Combat world model operation is active");Guard guard(s.busy);
    struct Services {
        CombatWorldScene& owner;Impl& s;std::uint32_t payload;bool player;
        std::uint32_t EventActor(){
            if(!payload)return 0;
            const auto kind=s.registry.Kind(payload);
            if(player && kind!=CombatActorKind::player)throw std::invalid_argument("foreign Player scene event");
            if(!player && kind!=CombatActorKind::monster)throw std::invalid_argument("foreign Monster scene event");
            return payload;
        }
        ICombatSceneModel* Model(std::uint32_t actor){
            if(player){auto& cache=s.registry.Player(actor).Cache();return cache.Active()?&cache.CurrentSceneModel():nullptr;}
            auto& binding=s.registry.Monster(actor).ModelBinding();return binding.Attached()?&binding.SceneModel():nullptr;
        }
        void Activate(ICombatSceneModel* model){model->EnterScene(owner);}
        void Position(ICombatSceneModel* model,const std::array<std::uint32_t,3>& value,std::uint32_t mode){
            if(mode)throw std::invalid_argument("Combat scene position mode");
            model->SetPosition({std::bit_cast<float>(value[0]),std::bit_cast<float>(value[1]),std::bit_cast<float>(value[2])});
        }
    } services{*this,s,payload,index<2};
    const auto& binding=pal4::WorldManagerEventSubscriptions::kBindings[index];
    if(binding.callback==pal4::WorldManagerEventSubscriptions::kJoinCallback)pal4::WorldManagerStageEvents::JoinResolved(services);
    else pal4::WorldManagerStageEvents::LeaveResolved(services);
}
void CombatWorldScene::VisitModels(const std::function<void(const CombatBoundModelView&)>& visitor){
    auto& s=*impl_;s.RequireMutable();if(s.busy || s.model_operation || !visitor)throw std::logic_error("Combat world visitor unavailable");
    Guard guard(s.rendering);
    if(std::any_of(s.models.begin(),s.models.end(),[](const auto& member){return !member.ready;}))
        throw std::logic_error("Combat world activation is incomplete");
    for(const auto& member:s.models)visitor(member.model->View());
}
void CombatWorldScene::BindRoster(const CombatRoster& roster){
    auto& s=*impl_;s.RequireMutable();
    if(s.roster || !s.models.empty())throw std::logic_error("Combat world roster already bound or models active");
    s.roster=&roster;
}
void CombatWorldScene::VisitRosterModels(const std::function<void(ICombatSceneModel&,const CombatBoundModelView&)>& visitor){
    auto& s=*impl_;s.RequireMutable();if(s.busy || s.model_operation || !visitor || !s.roster)
        throw std::logic_error("Combat world first-roster visitor unavailable");
    Guard guard(s.rendering);
    if(std::any_of(s.models.begin(),s.models.end(),[](const auto& member){return !member.ready;}))
        throw std::logic_error("Combat world activation is incomplete");
    std::vector<std::pair<ICombatSceneModel*,CombatBoundModelView>> ordered;
    ordered.reserve(s.models.size());
    const auto visit=[&](std::uint32_t actor){
        for(const auto& member:s.models){auto view=member.model->View();if(view.parent!=actor)continue;
            if(std::any_of(ordered.begin(),ordered.end(),[&](const auto& entry){return entry.first==member.model;}))
                throw std::logic_error("Combat world roster has duplicate actor");
            ordered.emplace_back(member.model,view);}
    };
    for(const auto& player:s.roster->Players())visit(player.actor);
    for(std::size_t i=0;i<s.roster->Monsters().size();++i)visit(s.roster->MonsterActor(i));
    if(ordered.size()!=s.models.size())throw std::logic_error("Combat world contains foreign or duplicate roster models");
    for(const auto& [model,view]:ordered)visitor(*model,view);
}
void CombatWorldScene::Close(){
    auto& s=*impl_;if(s.closed)return;
    s.RequireMutable();if(s.model_operation)throw std::logic_error("Combat world model operation is active");Guard guard(s.busy);
    while(!s.models.empty())s.models.back().model->DetachScene();
    s.Unsubscribe();s.closed=true;
}
}
