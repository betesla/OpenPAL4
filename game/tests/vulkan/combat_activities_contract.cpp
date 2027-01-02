#include "../../ui/rmlui/rmlui_combat_activities.h"
#include "ui_frame_manager.h"
#include <stdexcept>

namespace {
void Check(bool value){if(!value)throw std::runtime_error("Combat activity stack contract");}
struct Services final:ChapterUiInputServices {
    unsigned screenshot{},close{},mode{};bool movie{};
    std::uint32_t CurrentModeObject()override{return mode?1:0;}
    std::uint32_t QueryMode(std::uint32_t)override{return mode;}
    std::uint32_t BinkPlayer()override{return 100;}
    bool BinkIsPlaying(std::uint32_t p)override{Check(p==104);return movie;}
    void CloseVideo(std::uint32_t p)override{Check(p==100);++close;movie=false;}
    void CaptureScreenshot()override{++screenshot;}
    bool IsTimerFrameVisible(std::uint32_t)override{return false;}
    void DispatchTimerEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected timer shortcut");}
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected frame");}
    std::uint32_t CreateDocument()override{throw std::logic_error("unexpected document");}
    std::uint32_t FindAttribute(std::uint32_t,std::string_view)override{throw std::logic_error("unexpected attribute");}
    void SetAttributeInt(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void AddAttributeInt(std::uint32_t,std::string_view,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void ChangeGameState(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected state");}
    void DestroyDocument(std::uint32_t)override{throw std::logic_error("unexpected document");}
};
}

int main(){
    Services input;
    pal4::sdl_game::RmlCombatActivities activities(input);
    auto& frames=activities.Manager();
    unsigned main{},action{},ending{},timer{};
    activities.Bind({[&](auto key){main=key;return true;},
                     [&](auto key){action=key;return true;},{},
                     [&](auto key){ending=key;return true;}});
    activities.Sync({true,false,true,false});
    Check(!activities.DispatchKey(28) && !main);
    activities.EnableFrameManager();
    Check(frames.Memory().ReadByte(frames.Address()+545u)==1u);
    Check(activities.DispatchKey(28) && main==28 && !action && !ending);
    activities.Sync({true,true,true,false});
    for(const unsigned key:{19u,59u,60u,61u})
        Check(activities.DispatchKey(key) && main==key && !action);
    for(const unsigned key:{2u,3u,4u,5u,6u,7u,28u,1u,62u})
        Check(activities.DispatchKey(key) && action==key && main==61u);
    action=0;
    activities.Sync({true,true,true,true});
    Check(activities.DispatchKey(19) && ending==19 && main==61 && !action);
    Check(activities.DispatchKey(1) && ending==1 && !action);
    activities.Sync({false,true,false,true});
    Check(activities.DispatchKey(2) && ending==2);
    activities.Sync({false,true,false,false});
    Check(activities.DispatchKey(59) && action==59 && main==61);
    Check(activities.DispatchKey(3) && action==3);
    frames.Timer().Schedule("combat-ui",.1f,[&]{++timer;});
    activities.Advance(.2f);
    Check(timer==1);
    activities.Unbind();
    Check(!frames.Active() && !activities.DispatchKey(28));
    activities.Bind({[&](auto key){main=key;return true;},
                     [&](auto key){action=key;return true;},{},
                     [&](auto key){ending=key;return true;}});
    activities.Sync({true,false,false,false});
    Check(activities.DispatchKey(4) && main==4);
    activities.Unbind();
}
