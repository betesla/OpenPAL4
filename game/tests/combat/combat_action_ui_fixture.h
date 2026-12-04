#pragma once
#include "chapter_combat_ui.h"
#include "chapter_ui_session.h"
#include "ui/game/combat_action_console_window_input.h"
#include "CEGUI.h"
#include <stdexcept>

struct CombatActionFixtureServices final:ChapterUiInputServices {
    std::uint32_t CurrentModeObject()override{return 0;}
    std::uint32_t QueryMode(std::uint32_t)override{return 0;}
    std::uint32_t BinkPlayer()override{return 0;}
    bool BinkIsPlaying(std::uint32_t)override{return false;}
    void CloseVideo(std::uint32_t)override{throw std::logic_error("unexpected video");}
    void CaptureScreenshot()override{throw std::logic_error("unexpected screenshot");}
    bool IsTimerFrameVisible(std::uint32_t)override{return false;}
    void DispatchTimerEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected timer");}
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected frame");}
    std::uint32_t CreateDocument()override{throw std::logic_error("unexpected document");}
    std::uint32_t FindAttribute(std::uint32_t,std::string_view)override{throw std::logic_error("unexpected attribute");}
    void SetAttributeInt(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void AddAttributeInt(std::uint32_t,std::string_view,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void ChangeGameState(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected state");}
    void DestroyDocument(std::uint32_t)override{throw std::logic_error("unexpected document");}
};
struct CombatActionFixtureInput final:pal4::ICombatActionConsoleWindowInputRuntime {
    ChapterUiFrameManager& manager;ChapterUiSession& session;ChapterCombatUi& ui;
    CombatActionFixtureInput(ChapterUiFrameManager& m,ChapterUiSession& s,ChapterCombatUi& u):manager(m),session(s),ui(u){}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>=ChapterCombatUi::ActionConsoleAddress() && a<ChapterCombatUi::ActionConsoleAddress()+0x1e8u)return ui.ReadActionInputWord(a);
        return manager.Memory().ReadDword(a);
    }
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected input write");}
    void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("unexpected input write");}
    bool IsVisible(std::uint32_t a,bool)override{if(a!=0x70000u)throw std::logic_error("unexpected input panel");return ui.Window(ChapterCombatUi::Page::Action,"StaticControlPanel").isVisible(false);}
    bool IsDisabled(std::uint32_t,bool)override{throw std::logic_error("unexpected input button");}
    void RequestRedraw(std::uint32_t)override{throw std::logic_error("unexpected input redraw");}
    void MouseAtCenter(std::uint32_t a)override{ui.PressActionInputButton(a);}
    std::uint32_t CombatSystem()override{throw std::logic_error("unexpected input system");}
    void StartCombat(std::uint32_t)override{throw std::logic_error("unexpected cancel");}
    void ConfirmCombat(std::uint32_t)override{throw std::logic_error("unexpected confirm");}
    std::uint32_t CurrentTarget(std::uint32_t)override{throw std::logic_error("unexpected target");}
    std::uint32_t AcquireTargetIterator(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    std::uint32_t ActorManager()override{throw std::logic_error("unexpected manager");}
    std::uint32_t AcquireActorIterator(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    bool IteratorAtEnd(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    std::uint32_t IteratorCurrent(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    void IteratorNext(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    void ReleaseIterator(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    bool IsValidTarget(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected target");}
    std::int32_t ActorOrder(std::uint32_t)override{throw std::logic_error("unexpected target");}
    void SelectTarget(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected target");}
    void ForwardInputEvent(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected input event");}
    void ForwardActorEvent(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected actor event");}
    std::uint8_t ForwardNavigation(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected navigation");}
};
