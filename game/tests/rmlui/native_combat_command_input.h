#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
namespace pal4::rmlui::test {
// Setting2 asks at each encounter. Escape selects the original No/selection2
// callback, which starts normal combat; never change the player's setting or
// dispatch the game callback directly. The caller owns input pacing.
inline bool SelectNormalCombatIfRequested(const NativeSmokeObservation& o) {
    if(o.game_state!=3u||!o.combat_entry_waiting||!o.presentation->ActivePromptOrder())return false;
    QueueSmokeKey(o.window,VK_ESCAPE,1);return true;
}
inline ObservedCombatPlayerAction CombatPlayerAction(const NativeSmokeObservation& o,unsigned actor){
    for(const auto& action:o.combat_player_actions)if(action.actor==actor)return action;
    throw std::runtime_error("command source/target left actual Player roster");
}
inline void CombatPointerClick(HWND window,int x,int y,bool cancel=false){
    const auto point=SmokeSourcePoint(window,float(x),float(y));
    for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){
        if(cancel&&message==WM_LBUTTONUP&&!PostMessageW(window,WM_CANCELMODE,0,0))throw std::runtime_error("combat command pointer cancel");
        if(!PostMessageW(window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point))throw std::runtime_error("combat command ordinary pointer");
    }
}
inline void CombatControlClick(const NativeSmokeObservation& o,portable::ControlPageView& view,const char* name){
    const auto r=view.Rectangle(name);
    // Prefer the interior of shaped icons over the first antialiased edge
    // pixel, which can vanish in a hover frame or after client-pixel rounding.
    const int center_x=int(r[0]+r[2]/2),center_y=int(r[1]+r[3]/2);
    for(int radius=0;radius<int(std::max(r[2],r[3]));++radius)
        for(int y=center_y-radius;y<=center_y+radius;++y)for(int x=center_x-radius;x<=center_x+radius;++x){
            if(std::max(std::abs(x-center_x),std::abs(y-center_y))!=radius || x<=r[0] || x>=r[0]+r[2]-1 || y<=r[1] || y>=r[1]+r[3]-1)continue;
            if(view.HitControl(float(x),float(y))==name){CombatPointerClick(o.window,x,y);return;}
        }
    throw std::runtime_error(std::string("combat command control has no native hit: ")+name);
}
inline void CombatListClick(const NativeSmokeObservation& o,portable::ControlPageView& page,unsigned record,bool cancel){
    const auto rows=page.ListSnapshot("List");
    for(unsigned i=0;i<rows.rows.size();++i)if(rows.rows[i].key==record&&!rows.rows[i].dimmed){
        const auto area=page.Rectangle("List");
        const auto x=int(area[0]+rows.area[2]+20),y=int(area[1]+rows.area[0]+rows.tops.at(i)-rows.scroll+rows.heights.at(i)/2);
        if(page.HitControl(float(x),float(y))!="List")throw std::runtime_error("command row has no native list hit");
        CombatPointerClick(o.window,x,y,cancel);return;
    }
    throw std::runtime_error("command row missing or disabled on reopen");
}
}
