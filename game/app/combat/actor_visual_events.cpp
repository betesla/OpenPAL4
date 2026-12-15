#include "actor_visual_events.h"
#include "combat_actor_overlay.h"
#include "ui/game/combat_console_number_events.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_actor_renderables.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_start_owner.h"
#include "core/effects/render_device.h"
#include <bit>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace pal4;
using namespace pal4::portable;
struct ChapterCombatActorVisualEvents::Impl final:ICombatConsoleNumberRuntime {
    static constexpr std::uint32_t actor_base=0x80000000u,stride=0x1000u;
    ChapterCombatSystemOwner& system;CombatStartOwner& start;ChapterCombatStatsActors* stats;
    CombatMonsterStateEvents& monster_events;NativeScriptEventRouter& router;
    CombatPlayerStateEvents* player_events{};
    CombatCameraProvider& camera;RenderDevice& device;UiTransform transform;
    std::unique_ptr<pal4::sdl_game::ICombatActorOverlay> visuals;CombatActorRenderables queues;
    std::vector<std::uint32_t> subscriptions;std::uint32_t current_actor{},current_record{};
    bool closed{},busy{};
    Impl(ChapterCombatSystemOwner& s,CombatStartOwner& a,ChapterCombatStatsActors* st,
        CombatMonsterStateEvents& me,NativeScriptEventRouter& r,CombatCameraProvider& c,
        RenderDevice& d,std::unique_ptr<pal4::sdl_game::ICombatActorOverlay> overlay,UiTransform x,bool subscribe)
        :system(s),start(a),stats(st),monster_events(me),router(r),camera(c),device(d),transform(std::move(x)),
         visuals(std::move(overlay)),queues(s.Memory(),a.Registry(),a.Roster(),RequireOverlay(visuals).Activities()){
        if(!transform)throw std::invalid_argument("Combat actor visuals require the live UI coordinate transform");
        if(!subscribe)return;
        subscriptions.reserve(3);
        try{
            subscriptions.push_back(router.Subscribe(router.Key("ae_attack_missed"),2,[this](std::uint32_t t){if(stats && stats->OwnsCurrentPayload(t))Miss(t);}));
            subscriptions.push_back(router.Subscribe(router.Key("ae_react_attack"),2,[this](std::uint32_t t){if(stats && stats->OwnsCurrentPayload(t))Counter(t);}));
            subscriptions.push_back(router.Subscribe(router.Key("me_attr_int_ext_changed"),2,[this](std::uint32_t t){if(monster_events.OwnsCurrentPayload(t))Number(monster_events.Record(t));}));
        }catch(...){for(auto id:subscriptions)(void)router.Unsubscribe(id);throw;}
    }
    static pal4::sdl_game::ICombatActorOverlay& RequireOverlay(const std::unique_ptr<pal4::sdl_game::ICombatActorOverlay>& value){
        if(!value)throw std::invalid_argument("Combat actor visuals require a live overlay");
        return *value;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    std::uint32_t Address(std::uint32_t actor){
        (void)start.Registry().Kind(actor);if(!actor || actor>(std::numeric_limits<std::uint32_t>::max()-actor_base-1192u)/stride)throw std::overflow_error("Combat visual actor identity");
        return actor_base+actor*stride;
    }
    std::uint32_t Actor(std::uint32_t address){
        if(address<actor_base || (address-actor_base)%stride)throw std::invalid_argument("foreign Combat visual actor");
        const auto actor=(address-actor_base)/stride;(void)start.Registry().Kind(actor);return actor;
    }
    template<class F> void Dispatch(std::uint32_t actor,F&& fn){
        if(closed || busy)throw std::logic_error("Combat actor visual event reentered or closed");
        queues.SynchronizeRoster();auto lease=start.Registry().Retain(actor);const auto record=system.Memory().Allocate(16u);
        busy=true;current_actor=actor;current_record=record;
        struct Guard{Impl& p;~Guard(){(void)p.system.Memory().Free(p.current_record);p.current_record=0;p.current_actor=0;p.busy=false;}} guard{*this};
        fn(record);
    }
    void Miss(std::uint32_t token){const auto actor=stats->Target(token);Dispatch(actor,[&](auto record){WriteWord(record+4u,Address(actor));(void)CombatConsoleImageEvents::CreateMissImage(record,*this);});}
    void Counter(std::uint32_t token){const auto actor=stats->Actor(token);Dispatch(actor,[&](auto record){(void)CombatConsoleImageEvents::CreateCounterImage(record,*this);});}
    void Number(const CombatStatEventRecord& event){Dispatch(event.actor,[&](auto record){
        WriteWord(record+4u,event.index);WriteWord(record+8u,std::bit_cast<std::uint32_t>(event.previous));WriteWord(record+12u,std::bit_cast<std::uint32_t>(event.requested));
        (void)CombatConsoleNumberEvents::Display(record,*this);
    });}
    void Unsubscribe(){if(busy)throw std::logic_error("Combat actor visual event dispatch active");
        while(!subscriptions.empty()){
            if(!router.Unsubscribe(subscriptions.back()))throw std::logic_error("Combat actor visual subscription missing");
            subscriptions.pop_back();
        }
    }
    void Close(){if(closed)return;Unsubscribe();queues.Close();closed=true;}
    IUiTextImageOverlayRuntime& O(){return visuals->Overlay();}
    std::uint8_t ReadByte(std::uint32_t a)override{return O().ReadByte(a);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(current_actor && a==Address(current_actor)+804u)return start.Registry().Kind(current_actor)==CombatActorKind::player?1u:2u;
        return O().ReadWord(a);
    }
    void WriteByte(std::uint32_t a,std::uint8_t v)override{O().WriteByte(a,v);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{O().WriteWord(a,v);}
    std::uint32_t Allocate(std::uint32_t n)override{return system.Memory().Allocate(n);}
    std::uint32_t Free(std::uint32_t a)override{return system.Memory().Free(a);}
    void DeleteAnimation(std::uint32_t a)override{visuals->Activities().DeleteAnimation(a);}
    void AdvanceAnimation(std::uint32_t a,float d)override{visuals->Activities().AdvanceAnimation(a,d);}
    void CallAnimationEvent(std::uint32_t a,std::uint32_t c)override{visuals->Activities().CallAnimationEvent(a,c);}
    std::uint32_t AnimationFinished(std::uint32_t a)override{return visuals->Activities().AnimationFinished(a);}
    void EnsureCombatSystem()override{if(!system.Token())throw std::logic_error("Combat visual system absent");}
    std::uint32_t EnqueueActorAnimation(std::uint32_t actor,std::uint32_t item,bool staggered)override{queues.Add(Actor(actor),item,true,staggered);return 0;}
    std::uint32_t DialogData(std::uint32_t event)override{if(event!=current_record || !current_actor)throw std::invalid_argument("foreign Combat visual event");return Address(current_actor);}
    std::uint32_t ActorScreenPosition(std::uint32_t a,std::uint32_t c,std::array<std::uint32_t,2>& position)override{
        const auto id=Actor(a);if(c!=camera.Current() || camera.SelectedCamera()!=CombatCameraProvider::kCameraToken)
            throw std::invalid_argument("Combat visual projection requires the active CombatCamera");
        auto& registry=start.Registry();std::array<float,2> result;
        if(registry.Kind(id)==CombatActorKind::player){auto& cache=registry.Player(id).Cache();
            if(!cache.Active())result={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
            else {auto p=cache.Current().position;p[1]+=80.f;result=transform(device.projectCameraScreen(p));}}
        else {auto& binding=registry.Monster(id).ModelBinding();
            if(!binding.Attached())result={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
            else {auto p=binding.View().position;p[1]+=80.f;result=transform(device.projectCameraScreen(p));}}
        position={std::bit_cast<std::uint32_t>(result[0]),std::bit_cast<std::uint32_t>(result[1])};return current_record;
    }
    std::uint32_t ActorAttribute(std::uint32_t a,std::uint32_t index)override{const auto id=Actor(a);auto& r=start.Registry();return std::bit_cast<std::uint32_t>(r.Kind(id)==CombatActorKind::player?r.Player(id).CurrentStat(index):r.Monster(id).CurrentStat(index));}
    std::uint32_t CleanupFormattedText(std::string_view)override{return 0;}
    std::uint32_t CameraManager()override{return camera.CameraManager();}
    std::uint32_t FindCamera(std::uint32_t a,std::string_view n)override{return camera.FindCamera(a,n);}
    std::uint32_t InternalCamera(std::uint32_t a)override{return camera.InternalCamera(a);}
    void SetPosition(std::uint32_t a,std::array<float,3> p,std::uint32_t u)override{camera.SetPosition(a,p,u);}
    void SetDistance(std::uint32_t a,float d,std::uint32_t u)override{camera.SetDistance(a,d,u);}
    std::uint32_t SetAngles(std::uint32_t a,std::array<float,3> p,std::uint32_t u)override{return camera.SetAngles(a,p,u);}
    void CopyText(std::uint32_t a,std::string_view v)override{O().CopyText(a,v);}
    void SetTextErrorFlag(std::uint32_t a,std::uint8_t v)override{O().SetTextErrorFlag(a,v);}
    void ReallocateText(std::uint32_t a,std::uint32_t n)override{O().ReallocateText(a,n);}
    std::uint32_t CreateCeguiString(std::u32string_view v)override{return O().CreateCeguiString(v);}
    std::uint32_t GetFont(std::uint32_t a)override{return O().GetFont(a);}
    std::uint32_t GetImage(std::uint32_t a,std::string_view n)override{return O().GetImage(a,n);}
    void DestroyCeguiString(std::uint32_t a)override{O().DestroyCeguiString(a);}
    void CleanupTextBuffer(std::uint32_t a)override{O().CleanupTextBuffer(a);}
    std::uint32_t FreeTextAllocation(std::uint32_t a)override{return O().FreeTextAllocation(a);}
    std::uint32_t RenderWidth()override{return O().RenderWidth();}
    std::uint32_t RenderHeight()override{return O().RenderHeight();}
    std::string ConvertToUtf8(std::uint32_t a)override{return O().ConvertToUtf8(a);}
    float MeasureText(std::uint32_t f,std::string_view s,float x)override{return O().MeasureText(f,s,x);}
    void DrawImage(std::uint32_t i,const UiOverlayRect& a,const UiOverlayRect& b,float x)override{O().DrawImage(i,a,b,x);}
    void DrawOverlayText(std::uint32_t f,std::string_view s,const UiOverlayRect& a,const UiOverlayRect& b,float x,float y)override{O().DrawOverlayText(f,s,a,b,x,y);}
};
ChapterCombatActorVisualEvents::ChapterCombatActorVisualEvents(ChapterCombatSystemOwner& s,CombatStartOwner& a,ChapterCombatStatsActors* st,CombatMonsterStateEvents& me,NativeScriptEventRouter& r,CombatCameraProvider& c,RenderDevice& d,std::unique_ptr<pal4::sdl_game::ICombatActorOverlay> overlay,UiTransform x,bool subscribe):impl_(std::make_unique<Impl>(s,a,st,me,r,c,d,std::move(overlay),std::move(x),subscribe)){}
ChapterCombatActorVisualEvents::~ChapterCombatActorVisualEvents()=default;
void ChapterCombatActorVisualEvents::BindStats(ChapterCombatStatsActors& stats){if(impl_->closed || impl_->busy || impl_->stats)throw std::logic_error("Combat visual stats already bound or unavailable");impl_->stats=&stats;}
void ChapterCombatActorVisualEvents::UnbindStats(ChapterCombatStatsActors& stats){if(impl_->busy || impl_->stats!=&stats)throw std::logic_error("Combat visual stats binding mismatch");impl_->stats=nullptr;}
void ChapterCombatActorVisualEvents::BindPlayerEvents(CombatPlayerStateEvents& events){if(impl_->closed || impl_->busy || impl_->player_events)throw std::logic_error("Combat Player visual events already bound or unavailable");impl_->player_events=&events;}
void ChapterCombatActorVisualEvents::SynchronizeRoster(){impl_->queues.SynchronizeRoster();}
std::size_t ChapterCombatActorVisualEvents::ActivityCount(std::uint32_t actor)const{return impl_->queues.Count(actor);}
void ChapterCombatActorVisualEvents::Update(float d){impl_->queues.Update(d);}
void ChapterCombatActorVisualEvents::UpdatePlayers(float d){impl_->queues.UpdatePlayers(d);}
void ChapterCombatActorVisualEvents::UpdateMonsters(float d){impl_->queues.UpdateMonsters(d);}
pal4::IAnimationEventQueueActivityRuntime& ChapterCombatActorVisualEvents::Activities(){return impl_->visuals->Activities();}
void ChapterCombatActorVisualEvents::Render(){
    auto& p=*impl_;std::string error;
    try{p.visuals->Render([&]{p.queues.Render(p.camera.Current());});}
    catch(...){if(p.visuals->RequiresDeviceResume())(void)p.device.resumeAfterExternalDraw(error);throw;}
    if(p.visuals->RequiresDeviceResume() && !p.device.resumeAfterExternalDraw(error))throw std::runtime_error("Combat actor visual device restore: "+error);
}
void ChapterCombatActorVisualEvents::DispatchConsole(std::uint32_t callback,std::uint32_t payload){
    auto& p=*impl_;
    if(callback==0x540020u && p.stats && p.stats->OwnsCurrentPayload(payload)){p.Miss(payload);return;}
    if(callback==0x5408b0u && p.stats && p.stats->OwnsCurrentPayload(payload)){p.Counter(payload);return;}
    if(callback==0x5404b0u && p.monster_events.OwnsCurrentPayload(payload)){p.Number(p.monster_events.Record(payload));return;}
    if(callback==0x5404b0u && p.player_events && p.player_events->OwnsCurrentPayload(payload)){p.Number(p.player_events->Record(payload));return;}
    std::ostringstream error;
    error << "Combat console visual callback or typed payload is not bound: callback=0x"
          << std::hex << callback << " payload=0x" << payload << std::dec
          << " stats=" << bool(p.stats) << " stats_payload=" << (p.stats && p.stats->OwnsCurrentPayload(payload))
          << " monster_payload=" << p.monster_events.OwnsCurrentPayload(payload)
          << " player_payload=" << (p.player_events && p.player_events->OwnsCurrentPayload(payload));
    throw std::logic_error(error.str());
}
void ChapterCombatActorVisualEvents::ShowImmunity(std::uint32_t actor){
    impl_->Dispatch(actor,[&](auto record){(void)CombatConsoleImageEvents::CreateImmuneImage(record,*impl_);});
}
void ChapterCombatActorVisualEvents::UnsubscribeEvents(){impl_->Unsubscribe();}
void ChapterCombatActorVisualEvents::Close(){impl_->Close();}
