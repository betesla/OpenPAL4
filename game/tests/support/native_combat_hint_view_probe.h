#pragma once
#include "core/combat/native_combat_hints.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include <cstdio>
#include "core/session/native_game_timer_queue.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
namespace pal4::test {
// Independent timer/manager fixture, not a battle or a gameplay substitute.
inline void VerifyNativeCombatHintViews(NativeCeguiUiSession& ui,const NativeGameDatabase& db){
    const auto check=[](bool ok,const char* m){if(!ok)throw std::runtime_error(m);};
    check(ui.UiPresentation()!=nullptr,"Combat hints require modern platform");
    std::cerr<<"Hint component: start\n";
    NativeCombatHints* active{};
    NativeGameTimerQueue timers([&](unsigned owner,unsigned method){check(active&&active->HandleTimer(owner,method),"hint source timer callback");});
    (void)timers.Construct();std::array<unsigned,105> manager{};manager[104]=timers.Address();
    const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    const auto window_manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto present=detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z");
    const auto x=detail::Export<float (__thiscall*)(const void*)>(module,"?getXPosition@Window@CEGUI@@QBEMXZ");
    const auto y=detail::Export<float (__thiscall*)(const void*)>(module,"?getYPosition@Window@CEGUI@@QBEMXZ");
    const auto w=detail::Export<float (__thiscall*)(const void*)>(module,"?getWidth@Window@CEGUI@@QBEMXZ");
    const auto h=detail::Export<float (__thiscall*)(const void*)>(module,"?getHeight@Window@CEGUI@@QBEMXZ");
    const auto dll_present=[&](unsigned i){const auto name=i<2u?std::string(i?"Combathint2Window/StaticPanel":"CombathintWindow/ImgFrame"):"CombatEndingLevelUpHint"+std::to_string(i-2)+"ImgFrame";detail::NativeString n(module,name);return present(window_manager,n.Data());};
    const auto base=db.FindTableTextById("GameString",202u),extra=db.FindTableTextById("GameString",184u);
    check(base&&extra,"original level hint source formats");
    std::array<char,4096> text_buffer{};
    auto n=std::snprintf(text_buffer.data(),text_buffer.size(),std::string(*base).c_str(),"Tianhe",7);check(n>0&&n<int(text_buffer.size()),"source level notice format");
    std::string notice(text_buffer.data(),n);
    n=std::snprintf(text_buffer.data(),text_buffer.size(),std::string(*extra).c_str(),"Stunt");check(n>0&&n<int(text_buffer.size()),"source learned notice format");notice+="<br/>";notice.append(text_buffer.data(),n);
    const auto expected=ConvertGameTextToUtf8(notice);check(expected.has_value(),"source hint UTF8 conversion");
    std::cerr<<"Hint component source text: "<<*expected<<'\n';
    const std::array<float,2> point{.4f,.35f};
    std::array<std::array<float,4>,6> original{};
    std::array<unsigned,4> levels{};
    const auto populate=[&](NativeCombatHints& hints){
        std::cerr<<"Hint component: ensure notice\n";(void)hints.Ensure(1);std::cerr<<"Hint component: ensure cast\n";(void)hints.Ensure(2);
        for(unsigned i=0;i<4;++i){std::cerr<<"Hint component: level "<<i<<"\n";const auto a=hints.ReserveLevelUp(i);levels[i]=a;hints.ConstructLevelUp(a,"CombatEndingLevelUpHint"+std::to_string(i));std::cerr<<"Hint component: level constructed "<<i<<"\n";hints.ShowLevelUp(a,notice,point,3.f);std::cerr<<"Hint component: level shown "<<i<<"\n";}
        hints.ShowNotice(notice,point,3.f);hints.ShowCombatText("Cast",point,3.f);
    };
    {
        NativeCombatHints legacy(ui,timers,reinterpret_cast<unsigned>(manager.data()));active=&legacy;std::cerr<<"Hint component: original populate\n";populate(legacy);std::cerr<<"Hint component: original populated\n";
        for(unsigned i=0;i<6;++i){check(dll_present(i),"original hint oracle creates real DLL layout");const auto root=reinterpret_cast<void*>(i<2?legacy.Root(i+1):legacy.LevelUpRoot(i-2));original[i]={x(root)*800,y(root)*600,w(root)*800,h(root)*600};}
        std::cerr<<"Hint component: original close\n";legacy.Close();timers.Update(std::numeric_limits<float>::min());check(!timers.EventCount(),"oracle timers retire");
    }
    NativeCombatHints modern(ui,timers,reinterpret_cast<unsigned>(manager.data()),[&](unsigned i){return ui.UiPresentation()->CreateCombatHint(i);});active=&modern;std::cerr<<"Hint component: modern populate\n";populate(modern);std::cerr<<"Hint component: modern populated\n";
    std::array<std::shared_ptr<portable::ControlPageView>,6> retained;
    unsigned geometry{};
    for(unsigned i=0;i<6;++i){
        retained[i]=modern.Presentation(i);check(retained[i]&&retained[i]->Presented()&&!dll_present(i),"modern hint creates no DLL layout");
        check((i<2?modern.Root(i+1):modern.LevelUpRoot(i-2))==0,"modern hint exposes no DLL root");
        const auto rect=retained[i]->Rectangle(i==1?"StaticPanel":"ImgFrame");
        for(unsigned j=0;j<4;++j){if(std::fabs(rect[j]-original[i][j])>.02f){std::cerr<<"Hint geometry index="<<i<<" component="<<j<<" original="<<original[i][j]<<" modern="<<rect[j]<<'\n';throw std::runtime_error("hint source geometry differs");}++geometry;}
        check(retained[i]->Snapshot().controls.at(i==1?"StaticText":"EditMessage").text==std::optional<std::string>(i==1?std::string("Cast"):*expected),"hint source text preserved");
    }
    check(timers.EventCount()==6,"six independently named source clocks");
    modern.ShowNotice(notice,point,4.f);timers.Update(std::numeric_limits<float>::min());check(timers.EventCount()==6,"replace only notice clock");
    timers.Update(3.f);for(unsigned i=0;i<6;++i)check(modern.Visible(i),"original strict duration threshold");
    timers.Update(.001f);check(modern.Visible(0),"refreshed notice remains visible");for(unsigned i=1;i<6;++i)check(!modern.Visible(i)&&!retained[i]->Snapshot().document_open,"independent natural expiry closes document");
    timers.Update(1.1f);timers.Update(.001f);check(!modern.Visible(0)&&!timers.EventCount(),"all source timers retire");
    // Source level hints survive sibling order changes with flag0, close with1.
    modern.ShowLevelUp(levels[0],notice,point,3.f);
    modern.ShowLevelUp(levels[1],notice,point,3.f);
    modern.SetLevelUpFlag(levels[0],1);
    modern.ShowCombatText("Cast",point,3.f);
    check(!modern.Visible(2)&&modern.Visible(3)&&modern.Visible(1),"source flag1 closes on sibling order, flag0 and new hint survive");
    modern.Close();timers.Update(std::numeric_limits<float>::min());
    for(const auto& view:retained){check(!view->Presented()&&!view->Snapshot().document_open,"all hint owners release documents");view->OrderChanged();}
    (void)modern.Ensure(1);const auto fresh=modern.Presentation(0);check(fresh&&fresh!=retained[0],"new hint lifetime receives fresh view despite retained old owner");
    modern.ShowNotice(notice,point,3.f);const auto rect=fresh->Rectangle("ImgFrame");for(unsigned j=0;j<4;++j)check(std::fabs(rect[j]-original[0][j])<.02f,"reopen starts with source geometry");
    modern.Close();timers.Update(std::numeric_limits<float>::min());check(!timers.EventCount(),"reopen cleanup cancels timer");
    std::cout<<"Native Combat hint views: instances=6 geometry="<<geometry<<" no_DLL_layouts=1 source_timers=1 strict_expiry=1 fresh_reopen=1 actual_battle=0\n";
}
}
