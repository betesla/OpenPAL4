#pragma once
#include "core/combat/native_combat_ending_elements.h"
#include "ui/game/native_control_page_binding.h"
#include "ui/game/native_ui_presentation.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../rmlui/native_source_layout_absence.h"
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
namespace pal4::test {
// Isolated elements/geometry/input fixture. No battle result or rewards are
// produced here; natural victory must pass in a separate game-flow receipt.
inline void VerifyNativeCombatEndingView(NativeCeguiUiSession& ui,const std::filesystem::path& game_root,std::uintptr_t window){
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    check(ui.UiPresentation()!=nullptr,"Ending view requires modern platform");
    check(ui.LoadOriginalCombatLayout(game_root,NativeCombatLayout::Ending),"explicit Ending legacy oracle load");
    check(ui.SetCombatLayoutVisible(NativeCombatLayout::Ending,false),"Ending fixture uses the frame owner's hidden/detached lifecycle");
    const auto root=ui.CombatLayoutRoot(NativeCombatLayout::Ending);
    std::array<unsigned,180> legacy{},image{};legacy[9]=root;
    std::map<std::string,std::array<float,4>> original_rectangles;
    std::array<unsigned,2> money_format{};
    portable::DialogAssets assets([&ui](auto member){return ui.ReadUiResource(member);});
    {NativeCombatEndingElements oracle(ui,legacy);check(oracle.Subscribed()&&!oracle.PresentationSubscribed(),"Ending standalone oracle remains original DLL");
        check(!ui.RetireCombatEndingLayout(),"live Ending oracle protected");
        const auto module=GetModuleHandleW(L"CEGUIBase.dll");
        const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        for(const auto& c:assets.ControlTree("CombatEndingWindow")){
            detail::NativeString name(module,"CombatEndingWindow/"+c.name);
            const auto w=reinterpret_cast<unsigned>(detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data()));
            const auto p=NativeCeguiWindowPointerEvents(module).AbsolutePosition(w);original_rectangles[c.name]={p.x,p.y,*reinterpret_cast<const float*>(w+268u),*reinterpret_cast<const float*>(w+272u)};
        }
        money_format={detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getHorizontalFormatting@StaticText@CEGUI@@QBE?AW4HorzFormatting@12@XZ")(reinterpret_cast<void*>(legacy[23])),detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getVerticalFormatting@StaticText@CEGUI@@QBE?AW4VertFormatting@12@XZ")(reinterpret_cast<void*>(legacy[23]))};
        oracle.Close();}
    check(ui.RetireCombatEndingLayout(),"retire closed Ending oracle");
    const auto view=ui.UiPresentation()->CreateCombatEnding();
    auto binding=std::make_shared<NativeControlPageBinding>("CombatEndingWindow/",view,[&ui](auto member){return ui.ReadUiResource(member);});
    NativeCombatEndingElements owner(ui,image,binding);
    check(owner.ControlCount()==62&&!owner.Subscribed()&&owner.PresentationSubscribed()&&!owner.TemporaryAllocations(),"Ending modern62 controls, zero DLL input and one view press transport");
    unsigned metrics{};
    for(unsigned row=0;row<4;++row)for(unsigned offset:{164u,168u,172u,176u,180u,184u}){
        const auto index=(76u*row+offset)/4;const auto old=std::bit_cast<float>(legacy[index]),now=std::bit_cast<float>(image[index]);
        if(std::fabs(old-now)>0.00001f){std::cerr<<"Ending geometry row="<<row<<" offset="<<offset<<" original="<<old<<" modern="<<now<<'\n';throw std::runtime_error("Ending original cached geometry/anchor differs");}++metrics;
    }
    const bool menu=ui.UiPresentation()->Visible();ui.UiPresentation()->SetVisible(false);view->SetPresented(true);view->Update(0);
    check(ui.CombatLayoutVisible(NativeCombatLayout::Ending)&&!ui.CombatLayoutRoot(NativeCombatLayout::Ending),"Ending ordinary visibility and absent legacy root");
    check(!ui.RetireCombatEndingLayout(),"live source Ending owner protected");
    check(rmlui::test::SourceLayoutAbsent(ui,"CombatEndingWindow"),"Ending source DLL controls remain");
    for(const auto& [name,expected]:original_rectangles){const auto actual=view->Rectangle(name);for(unsigned i=0;i<4;++i)if(std::abs(actual[i]-expected[i])>.03f){std::cerr<<"Ending source geometry "<<name<<" "<<i<<" expected "<<expected[i]<<" actual "<<actual[i]<<'\n';throw std::runtime_error("Ending full source geometry mismatch");}}
    check(original_rectangles.size()==71,"all71 Ending source rectangles");
    bool duplicate_rejected{};try{NativeCombatEndingElements duplicate(ui,image,binding);}catch(const std::logic_error&){duplicate_rejected=true;}
    check(duplicate_rejected&&view->Presented(),"duplicate Ending owner preserves live view");
    const auto source_root=image[9];const auto state=view->Snapshot();check(state.controls.at("StaticMoney").text_format==money_format,"original Ending horizontal-only change preserves vertical formatting");check(state.controls.at("StaticScoreMark").text_format==std::array<unsigned,2>{2,2}&&state.controls.at("EditPropLeft").clipped==false,"Ending source formatting/clipping crosses value boundary");
    check(state.controls.at("StaticScoreMark").text_colours==std::array<unsigned,4>{0xfffbffd8u,0xfffbffd8u,0xfffbffd8u,0xfffbffd8u}&&state.controls.at("StaticMoney").text_colours==state.controls.at("StaticScoreMark").text_colours,"Ending uniform source XML TextColours survive runtime state styling");
    unsigned calls{};owner.BindMouseHandler([&](unsigned event){check(*reinterpret_cast<const unsigned*>(event+8u)==source_root&&*reinterpret_cast<const unsigned*>(event+28u)==0,"Ending source left-down payload");++calls;return true;});
    const auto point=MAKELPARAM(400,580);const auto message=[&](unsigned m){check(ui.UiPresentation()->ProcessMessage(window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point),"Ending native platform owns mouse input");owner.RethrowMouseError();};
    message(WM_MOUSEMOVE);message(WM_LBUTTONDOWN);check(calls==1,"Ending original callback occurs synchronously on mouse down");message(WM_LBUTTONUP);check(calls==1,"Ending release does not duplicate down callback");
    owner.BindMouseHandler([](unsigned)->bool{throw std::runtime_error("controlled Ending view press");});
    (void)ui.UiPresentation()->ProcessMessage(window,WM_LBUTTONDOWN,MK_LBUTTON,point);bool propagated{};try{owner.RethrowMouseError();}catch(const std::runtime_error& e){propagated=std::string_view(e.what())=="controlled Ending view press";}check(propagated,"Ending first callback exception surfaces on host boundary");message(WM_LBUTTONUP);
    owner.BindMouseHandler([&](unsigned){++calls;view->SetPresented(false);return true;});message(WM_LBUTTONDOWN);check(calls==2&&!view->Snapshot().document_open,"Ending press can close view synchronously");message(WM_LBUTTONUP);check(calls==2,"Ending release after close remains consumed");
    owner.Close();check(!owner.PresentationSubscribed()&&!owner.ControlCount()&&!view->Snapshot().document_open,"Ending value input/control/document ownership retires");
    {NativeCombatEndingElements reopen(ui,image,binding);reopen.BindMouseHandler([&](unsigned){++calls;return true;});view->SetPresented(true);message(WM_MOUSEMOVE);message(WM_LBUTTONDOWN);message(WM_LBUTTONUP);reopen.RethrowMouseError();check(calls==3,"Ending same cached root rebinds without duplicate input");
        reopen.BindMouseHandler([&](unsigned){++calls;view->SetPresented(false);return true;});message(WM_LBUTTONDOWN);check(calls==4,"Ending fixture models a closing press with lost release");
        check(!ui.UiPresentation()->ProcessMessage(window,WM_LBUTTONDOWN,MK_LBUTTON,point)&&!ui.UiPresentation()->ProcessMessage(window,WM_LBUTTONUP,0,point),"fresh unrelated click retires stale Ending capture instead of swallowing its release");reopen.Close();}
    ui.UiPresentation()->SetVisible(menu);
    std::cout<<"Native Combat Ending source boundary: 71 DLL controls absent; 71 source rectangles compared; money formatting preserved\n";
    std::cout<<"Native Combat Ending view: controls=62 metrics="<<metrics<<" zero_DLL_input=1 synchronous_down=1 exceptions=1 close_release=1 rebind=1 actual_battle=0\n";
}
}
