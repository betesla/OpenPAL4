#include "core/session/ui_countdown.h"
#include "core/objects/object_memory.h"
#include "core/scene/minimap_scene_ui_timer.h"
#include "core/scene/minimap_scene_ui_timer_script.h"
#include "core/scripting/script_ui_timer_control.h"
#include "core/scripting/timed_callback_owner.h"
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::portable {
struct ChapterUiCountdown::Impl final : IMinimapCountdownStartRuntime,
                                        IMinimapCountdownClearRuntime,
                                        IScriptUiTimerControlRuntime {
    static constexpr std::uint32_t frame=0x100u,manager=0x1000u;
    static constexpr std::string_view timer_name="SceneTimer";
    ObjectMemory memory;
    std::uint32_t queue_slot=memory.Allocate(4);
    TimedCallbackOwner timers{memory,queue_slot};
    MinimapSceneUiState portrait;
    std::string callback,text;
    std::string_view incoming;
    Expire expire;

    explicit Impl(Expire on_expire):expire(std::move(on_expire)){
        if(!expire)throw std::invalid_argument("missing portrait timeout script owner");
    }
    ~Impl(){timers.Close();(void)memory.Free(queue_slot);}
    void CheckFrame(std::uint32_t owner){if(owner!=frame)throw std::logic_error("foreign portrait countdown frame");}
    void RemoveCountdown(std::uint32_t owner) override{CheckFrame(owner);(void)timers.CancelTimer(timer_name);}
    void ScheduleCountdown(std::uint32_t owner) override{CheckFrame(owner);timers.Repeat(timer_name,1.f,[this]{Tick();});}
    void AssignCallback(std::uint32_t owner) override{CheckFrame(owner);callback=incoming;}
    void ExecuteCountdown(std::uint32_t owner) override{CheckFrame(owner);Tick();}
    void ClearCallbackAndText(std::uint32_t owner) override{CheckFrame(owner);callback.clear();text.clear();}
    void Tick(){
        text=std::to_string(MinimapSceneUiTimerScript::DisplayValue(portrait));
        if(!MinimapSceneUiTimerScript::AdvanceSecond(portrait))return;
        text.clear();
        RemoveCountdown(frame);
        if(!callback.empty())expire(callback);
    }

    std::uint32_t FrameManager() override{return manager;}
    std::uint32_t FindFrame(std::uint32_t owner,std::string_view name) override{return owner==manager && name=="portrait"?frame:0u;}
    void ClearTimerAndText(std::uint32_t owner) override{CheckFrame(owner);MinimapSceneUiTimer::ClearCountdown(portrait,owner,*this);}
    std::uint32_t ReadWord(std::uint32_t address) override{
        if(address==frame+0xe8u)return static_cast<std::uint32_t>(callback.size());
        if(address==manager+0x1a0u)return timers.Address();
        throw std::logic_error("foreign portrait countdown field");
    }
    std::uint32_t RemoveTask(std::uint32_t queue,std::uint32_t id) override{
        if(queue!=timers.Address() || id!=frame+0xd0u)throw std::logic_error("foreign portrait countdown queue");
        return timers.CancelTimer(timer_name);
    }
    void CreateTask(std::uint32_t queue,std::uint32_t id,std::uint32_t period,
                    std::uint32_t context,std::uint32_t execute,std::uint32_t option) override{
        if(queue!=timers.Address() || id!=frame+0xd0u || period!=0x3f800000u ||
           context!=frame || execute!=MinimapSceneUiTimer::kExecuteFunction || option)
            throw std::logic_error("foreign portrait resume task");
        ScheduleCountdown(frame);
    }
};
ChapterUiCountdown::ChapterUiCountdown(Expire expire):impl_(std::make_unique<Impl>(std::move(expire))){}
ChapterUiCountdown::~ChapterUiCountdown()=default;
void ChapterUiCountdown::Start(std::uint32_t seconds,std::string_view callback){
    auto& p=*impl_;
    p.incoming=callback;
    try{MinimapSceneUiTimer::StartCountdown(p.portrait,p.frame,seconds,p);}
    catch(...){p.incoming={};throw;}
    p.incoming={};
}
void ChapterUiCountdown::Clear(){ScriptUiTimerControl::Clear(*impl_);}
std::uint32_t ChapterUiCountdown::Pause(){return ScriptUiTimerControl::Pause(*impl_);}
void ChapterUiCountdown::Resume(){ScriptUiTimerControl::Resume(*impl_);}
void ChapterUiCountdown::Advance(float elapsed){impl_->timers.Update(elapsed);}
std::uint32_t ChapterUiCountdown::Remaining() const noexcept{return impl_->portrait.ReadWord(0xf0u);}
std::string_view ChapterUiCountdown::Text() const noexcept{return impl_->text;}
}
