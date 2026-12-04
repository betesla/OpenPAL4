#include "combat_role_click.h"
#include "ui_event_tree.h"
#include "ui_frame_manager.h"
#include "core/combat/combat_role_state_callbacks.h"
#include <stdexcept>

std::uint8_t DispatchChapterCombatRoleClick(ChapterUiFrameManager& frames){
    class Runtime final:public pal4::ICombatRoleStateCallbackRuntime {
        ChapterUiFrameManager& frames_;
    public:
        explicit Runtime(ChapterUiFrameManager& frames):frames_(frames){}
        std::uint32_t ReadWord(std::uint32_t)override{throw std::logic_error("unexpected Role click read");}
        std::uint32_t UiFrameManager()override{return frames_.Address();}
        void DispatchUiEvent(std::uint32_t tree,std::uint32_t key,const std::array<std::uint32_t,2>& payload)override{
            if(tree!=frames_.Address()+260u || key!=pal4::CombatRoleStateCallbacks::kUiEventKeyAddress)
                throw std::invalid_argument("foreign Role click event");
            (void)frames_.Events().Dispatch("switch_combat_event_output",payload);
        }
        std::uint32_t ScriptEventRouter()override{throw std::logic_error("unexpected Role click router");}
        void DispatchScriptEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Role click script event");}
    } runtime(frames);
    return pal4::CombatRoleStateCallbacks::OnMouseClick(0u,runtime);
}
