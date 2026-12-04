#pragma once
#include "core/combat/native_combat_event_output.h"
#include "core/scripting/native_script_event_router.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/control_page_view.h"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace pal4::test {
inline void VerifyNativeCombatEventOutput(NativeCeguiUiSession& ui,std::uintptr_t window,const std::function<void()>& render){
    const auto check=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};
    NativeScriptEventRouter router;
    const auto view=ui.UiPresentation()->CreateCombatEventOutput();
    NativeCombatEventOutput output(router,view);
    check(!output.Visible()&&!view->Snapshot().document_open&&!output.SubscriptionCount(),"output construction stays closed");
    const auto menu=ui.UiPresentation()->Visible();ui.UiPresentation()->SetVisible(false);
    output.Toggle();check(output.Visible()&&output.SubscriptionCount()==2&&router.SubscriptionCount()==2,"output show owns two subscriptions");
    render();
    const auto emit=[&](const char* key,std::string_view text,unsigned level){
        const std::string owned(text);const std::array event{reinterpret_cast<unsigned>(owned.c_str()),level};
        (void)router.Dispatch(key,reinterpret_cast<unsigned>(event.data()));
    };
    emit("routerEvent_event_handled","filtered",1);
    check(!output.EntryCount(),"output original level0 threshold");
    emit("routerEvent_event_handled","first",0);
    emit("routerEvent_event_unhandled",std::string("\x81\xff",2),0);
    check(output.EntryCount()==2&&view->Snapshot().controls.at("EditEventOutput").text==std::string("first\n\xc2\x81\xc3\xbf\n"),"output source unsigned-byte expansion");
    for(unsigned i=0;i<22;++i)emit("routerEvent_event_handled","item"+std::to_string(i),0);
    check(output.EntryCount()==20&&view->Snapshot().controls.at("EditEventOutput").text->starts_with("item2\n"),"output retains original latest20");
    // Actual ordinary wheel input, including signed direction, must scroll the
    // rendered multiline control rather than only preserving controller text.
    for(unsigned i=0;i<20;++i)emit("routerEvent_event_handled","long"+std::to_string(i)+std::string(10,'\n'),0);
    render();
    const auto text=view->Rectangle("EditEventOutput");
    POINT wheel{LONG(text[0]+text[2]/2),LONG(text[1]+text[3]/2)};
    check(ClientToScreen(reinterpret_cast<HWND>(window),&wheel),"output wheel screen coordinates");
    const auto wheel_at=[&](int delta){
        check(ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),WM_MOUSEWHEEL,MAKEWPARAM(0,short(delta)),MAKELPARAM(wheel.x,wheel.y)),"output ordinary wheel consumed");render();
    };
    const auto top=view->FormattedTextSnapshot("EditEventOutput");
    std::cout<<"Native output multiline geometry: visible="<<top.visible<<" content="<<top.content_height<<" viewport="<<top.viewport_height<<" maximum="<<top.maximum<<" scroll="<<top.scroll<<std::endl;
    check(top.visible&&top.maximum>60&&top.scroll==0,"output long source reports actual rendered overflow");
    wheel_at(-WHEEL_DELTA);const auto down=view->FormattedTextSnapshot("EditEventOutput");
    check(down.scroll>top.scroll&&down.scroll<=down.maximum,"output wheel down reveals later lines");
    wheel_at(WHEEL_DELTA);check(view->FormattedTextSnapshot("EditEventOutput").scroll==0,"output wheel up returns to first line");
    const auto frame_before=view->Rectangle("WinCombatEventOutput");
    const auto pointer=[&](unsigned message,int x,int y){(void)ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y));};
    const int title_x=int(frame_before[0]+frame_before[2]/2),title_y=int(frame_before[1]+10);
    pointer(WM_MOUSEMOVE,title_x,title_y);pointer(WM_LBUTTONDOWN,title_x,title_y);
    pointer(WM_MOUSEMOVE,title_x+60,title_y+40);pointer(WM_LBUTTONUP,title_x+60,title_y+40);
    const auto moved=view->Rectangle("WinCombatEventOutput");
    check(std::abs(moved[0]-frame_before[0]-60)<.1f&&std::abs(moved[1]-frame_before[1]-40)<.1f,"source titlebar drag matches original DLL60/40 displacement");
    pointer(WM_LBUTTONDOWN,title_x+60,title_y+40);pointer(WM_MOUSEMOVE,title_x+80,title_y+50);
    const auto cancelled=view->Rectangle("WinCombatEventOutput");
    // The real host forwards cancellation directly to the presentation;
    // ProcessMouseMessage intentionally accepts only mouse message IDs.
    (void)ui.UiPresentation()->ProcessMessage(window,WM_CANCELMODE,0,0);
    pointer(WM_MOUSEMOVE,title_x+130,title_y+100);pointer(WM_LBUTTONUP,title_x+130,title_y+100);
    const auto after_cancel=view->Rectangle("WinCombatEventOutput");
    std::cout<<"Native output frame cancel: before="<<cancelled[0]<<','<<cancelled[1]<<" after="<<after_cancel[0]<<','<<after_cancel[1]<<" visible="<<output.Visible()<<" entries="<<output.EntryCount()<<" subscriptions="<<output.SubscriptionCount()<<std::endl;
    check(after_cancel==cancelled&&output.Visible()&&output.EntryCount()==20&&output.SubscriptionCount()==2,"cancelled frame drag retains achieved position and message ownership");
    output.Hide();check(!output.SubscriptionCount()&&!router.SubscriptionCount()&&!view->Snapshot().document_open,"output hide releases subscriptions/document");
    view->SetTextScroll("EditEventOutput",100);check(!view->FormattedTextSnapshot("EditEventOutput").visible&&!view->Snapshot().document_open,"closed multiline scroll observation never reopens document");
    emit("routerEvent_event_handled","hidden",0);check(output.EntryCount()==20,"hidden output does not capture events");
    output.Toggle();check(output.EntryCount()==20&&output.SubscriptionCount()==2,"output reopen preserves history without duplicate subscriptions");
    check(view->Rectangle("WinCombatEventOutput")==cancelled,"frame position survives document close/reopen");
    check(view->FormattedTextSnapshot("EditEventOutput").scroll==0,"output reopened document starts at first line");
    const auto click=[&](int x,int y){for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})
        check(ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y)),"output ordinary combo pointer");output.RethrowError();};
    const auto entry=view->ChoiceRectangles("ComboEventLv").at(0);
    click(int(entry[0]+entry[2]/2),int(entry[1]+entry[3]/2));
    render(); // RmlUi lays out its native select popup during rendering.
    const auto option=view->ChoiceRectangles("ComboEventLv").at(2);
    click(int(option[0]+option[2]/2),int(option[1]+option[3]/2));
    check(output.Level()==1&&!output.EntryCount(),"output choice synchronously clears entries");
    emit("routerEvent_event_handled","standard",1);emit("routerEvent_event_handled","too verbose",2);
    check(output.EntryCount()==1&&view->Snapshot().controls.at("EditEventOutput").text=="standard\n","output selected threshold uses original core");
    output.Hide();output.Toggle();check(output.Level()==1&&output.EntryCount()==1,"output selection and text survive reopen");
    output.Close();check(!router.SubscriptionCount()&&!view->Snapshot().document_open,"output final ownership balanced");
    ui.UiPresentation()->SetVisible(menu);
    std::cout<<"Native Combat event output: original core threshold/latest20/byte expansion, actual router subscriptions, native combo selection/clear, ordinary multiline wheel down/up, source titlebar drag/cancel, closed observation, hide/reopen and cleanup pass (component reports, not natural report producer)\n";
}
}
