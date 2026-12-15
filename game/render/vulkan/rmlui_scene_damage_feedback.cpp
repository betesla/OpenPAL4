#include "rmlui_scene_damage_feedback.h"

#include "rmlui_combat_actor_visuals.h"
#include "sdl_player_platform.h"
#include "../../ui/rmlui/rmlui_combat_actor_overlay.h"
#include "core/characters/animation_event_queue.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include "core/session/damage_feedback.h"
#include "core/session/game_session.h"
#include "core/objects/object_memory.h"
#include "core/effects/render_backend.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/game/ui_text_image_animation.h"
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <RmlUi/Core.h>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
namespace {
class SceneDamageFeedback final : public portable::IChapterDamageFeedback,
                                  private portable::IChapterDamageProjection,
                                  private IActorControlDamageFeedbackRuntime,
                                  private IAnimationEventQueueRuntime {
    static constexpr std::uint32_t scene_camera=1u;
    portable::ChapterHost& host;
    SdlPlayerPlatform& platform;
    portable::ObjectMemory memory;
    std::unique_ptr<sdl_game::ICombatActorOverlay> overlay;
    std::array<std::uint32_t,4> queues{};
    std::uint32_t dispatch_camera{};

    void DestroyQueues(){
        for(auto& queue:queues){
            if(!queue)continue;
            if(ReadWord(queue+4u))(void)AnimationEventQueue::Destroy(queue,*this);
            (void)memory.Free(queue);
            queue=0u;
        }
    }
    IUiTextImageOverlayRuntime& Overlay(){return overlay->Overlay();}
    void CheckCamera(std::uint32_t camera) const {
        RequireReady();
        if(camera!=scene_camera)throw std::invalid_argument("foreign Scene feedback camera");
    }
public:
    SceneDamageFeedback(portable::ChapterHost& chapter,SdlPlayerPlatform& player,
                        std::string assets,portable::UiReader reader)
        :host(chapter),platform(player){
        if(host.damage_feedback || host.damage_projection || !reader)
            throw std::invalid_argument("Scene damage feedback requires unbound services and original UI resources");
        auto view=rmlui::CreateDrawOverlayView(platform.UiContext(),std::move(assets),std::move(reader),
            [this](const auto& submit){platform.UiFrames().Draw(submit);});
        overlay=sdl_game::CreateRmlCombatActorOverlay(memory,std::move(view));
        try{
            for(auto& queue:queues){
                queue=memory.Allocate(68u);
                (void)AnimationEventQueue::Construct(queue,0u,*this);
            }
        }catch(...){DestroyQueues();throw;}
        host.damage_projection=this;
        host.damage_feedback=this;
    }
    ~SceneDamageFeedback() override{
        if(host.damage_feedback==this)host.damage_feedback=nullptr;
        if(host.damage_projection==this)host.damage_projection=nullptr;
        DestroyQueues();
    }
    void RequireReady() const override{
        if(!host.game_camera || !host.scene_renderer)
            throw std::logic_error("Scene damage feedback requires the loaded Scene camera");
    }
    IActorControlDamageFeedbackRuntime& Runtime() override{return *this;}
    void Advance(float elapsed) override{
        if(!std::isfinite(elapsed) || elapsed<0.f)throw std::invalid_argument("invalid Scene feedback elapsed time");
        host.players.VisitActive([&](auto slot){(void)AnimationEventQueue::Update(queues.at(slot),elapsed,*this);});
    }
    void RenderScenePlayers(std::uint32_t camera) override{
        if(!camera || dispatch_camera)throw std::invalid_argument("invalid Scene feedback dispatch camera");
        dispatch_camera=camera;
        struct ClearDispatch {std::uint32_t& value;~ClearDispatch(){value=0u;}} clear{dispatch_camera};
        overlay->Render([&]{
            host.players.VisitActive([&](auto slot){(void)AnimationEventQueue::Dispatch(queues.at(slot),camera,*this);});
        });
    }
    void Clear() override{
        for(const auto queue:queues)(void)AnimationEventQueue::Clear(queue,*this);
    }

private:
    std::uint32_t ActiveCamera() const override{RequireReady();return scene_camera;}
    DamageScreenPoint Project(std::uint32_t camera,const DamageWorldPoint& point) override{
        CheckCamera(camera);
        return platform.Backend().device().projectCameraScreen(point);
    }
    DamageScreenPoint ConvertCoordinates(const DamageScreenPoint& point) override{
        const auto pixel=CombatActorRmlCoordinates(platform,point);
        const auto missing=std::numeric_limits<float>::max();
        if(pixel[0]==missing || pixel[1]==missing)return {missing,missing};
        const auto dimensions=platform.UiContext().GetDimensions();
        return pal4::rmlui::UiViewport(dimensions.x,dimensions.y).ToSource(pixel[0],pixel[1]);
    }
    std::uint32_t CameraSubsystem() override{RequireReady();return 1u;}
    std::uint32_t ActiveCamera(std::uint32_t subsystem) override{
        if(subsystem!=1u)throw std::invalid_argument("foreign Scene feedback camera subsystem");
        return ActiveCamera();
    }
    std::uint32_t UiFrameManager() override{RequireReady();return 1u;}
    DamageScreenPoint ConvertCoordinates(std::uint32_t manager,const DamageScreenPoint& point) override{
        if(manager!=1u)throw std::invalid_argument("foreign Scene feedback UI manager");
        return CombatActorRmlCoordinates(platform,point);
    }

    std::uint8_t ReadByte(std::uint32_t a) override{return memory.ReadByte(a);}
    std::uint32_t ReadWord(std::uint32_t a) override{return memory.ReadDword(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v) override{memory.WriteByte(a,v);}
    void WriteWord(std::uint32_t a,std::uint32_t v) override{memory.WriteDword(a,v);}
    std::uint32_t Allocate(std::uint32_t bytes) override{return memory.Allocate(bytes);}
    std::uint32_t Free(std::uint32_t a) override{return memory.Free(a);}
    void DeleteAnimation(std::uint32_t a) override{overlay->Activities().DeleteAnimation(a);}
    void AdvanceAnimation(std::uint32_t a,float delta) override{overlay->Activities().AdvanceAnimation(a,delta);}
    void CallAnimationEvent(std::uint32_t a,std::uint32_t camera) override{
        if(!dispatch_camera || camera!=dispatch_camera)throw std::invalid_argument("foreign Scene animation camera");
        overlay->Activities().CallAnimationEvent(a,camera);
    }
    std::uint32_t AnimationFinished(std::uint32_t a) override{return overlay->Activities().AnimationFinished(a);}

    void InitializeFeedback(std::uint32_t a) override{(void)UiTextImageAnimation::ConstructMotion(a,0u,Overlay());}
    void InitializeFont(std::uint32_t a,std::string_view text,std::string_view font,float scale) override{
        (void)UiTextImageOverlay::SetTextAndFont(a,text,font,std::bit_cast<std::uint32_t>(scale),Overlay());
    }
    void SetPosition(std::uint32_t a,const DamageScreenPoint& point) override{
        (void)UiTextImageOverlay::SetPosition(a,std::bit_cast<std::uint32_t>(point[0]),std::bit_cast<std::uint32_t>(point[1]),Overlay());
    }
    void SetFontProperties(std::uint32_t a,float first,float second) override{
        (void)UiTextImageAnimation::SetTiming(a,std::bit_cast<std::uint32_t>(first),std::bit_cast<std::uint32_t>(second),Overlay());
    }
    void AddFeedback(std::uint32_t source_queue,std::uint8_t owned,std::uint32_t feedback) override{
        if(owned!=1u)throw std::invalid_argument("Scene feedback queue requires owned animations");
        for(std::uint32_t slot=0;slot<queues.size();++slot){
            if(source_queue!=portable::PlayerRoster::ActorIdentityValue(slot)+0xaa8u)continue;
            (void)AnimationEventQueue::Add(queues[slot],owned,feedback,*this);
            return;
        }
        throw std::invalid_argument("foreign Scene feedback queue");
    }
};
}
std::unique_ptr<portable::IChapterDamageFeedback> CreateRmlSceneDamageFeedback(
        portable::ChapterHost& host,SdlPlayerPlatform& player,std::string assets,portable::UiReader reader){
    return std::make_unique<SceneDamageFeedback>(host,player,std::move(assets),std::move(reader));
}
}
