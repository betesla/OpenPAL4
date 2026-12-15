#pragma once
#include "native_smoke_observation.h"
#include "core/characters/native_role_state_window.h"
#include "core/characters/native_player_hud_stats_data.h"
#include "ui/game/role_state_window_members.h"
#include "native_role_legacy_boundary.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
namespace pal4::rmlui::test {
inline void ObserveRoleState(NativeSmokeObservation& o,NativeRoleStateWindow& role,PlayerManagerObjectState& players,NativeCeguiUiSession& ui){
    const auto view=o.presentation?o.presentation->RoleState():nullptr;if(!view||!view->Presented())return;
    const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
    const auto state=role.FrameAddress();
    o.role_observed=true;o.role_legacy_absent=!role.LegacyRootAddress()&&RoleLegacyLayoutAbsent(ui);o.role_legacy_visible=false;
    o.role_active=word(state+596);const auto property=word(state+592);o.role_scene_policy=property?word(property+0x34):2;
    NativePlayerHudStatsData stats(players);
    o.role_original_rectangles=RoleSourceRectangles();
    const auto snapshot=view->Snapshot();unsigned count{};bool actual=true;
    const auto text=[&](const std::string& name){const auto c=snapshot.controls.find(name);return c==snapshot.controls.end()?std::string{}:c->second.text.value_or("");};
    for(unsigned i=0;i<4;++i){const auto member=state+RoleStateWindowMembers::Offset(i);const auto suffix=std::to_string(i+1);
        o.role_players[i]=word(member);o.role_selections[i]=word(member+4);
        if(!snapshot.controls.at("RolePanel"+suffix).visible.value_or(false))continue;++count;
        const auto player=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(o.role_players[i]));const auto script=player+0x654;
        actual=actual&&word(player+0xb08)!=0&&word(script+167*4)==i&&word(script+83*4)==i&&
            snapshot.controls.at("RoleLevel"+suffix).level==stats.PlayerStat(script,4)&&
            text("jing"+suffix)==std::to_string(stats.PlayerStat(script,7))+"/"+std::to_string(stats.PlayerMaxStat(script,0))&&
            text("shen"+suffix)==std::to_string(stats.PlayerStat(script,9))+"/"+std::to_string(stats.PlayerMaxStat(script,2))&&
            text("qi"+suffix)==std::to_string(stats.PlayerStat(script,8))+"/100";
        for(unsigned bar=0;bar<3;++bar){const auto name=std::string(bar==0?"ImgHp":bar==1?"ImgMp":"ImgRage")+suffix;
            const auto maximum=bar==0?stats.PlayerMaxStat(script,0):bar==1?stats.PlayerMaxStat(script,2):100;
            const auto current=stats.PlayerStat(script,bar==0?7:bar==1?9:8);
            const auto baseline=*reinterpret_cast<const float*>(member+104+bar*4);
            const auto raw=bar==2?float(double(current)*0.009999999776482582*baseline):float(double(float(current))/double(float(maximum))*baseline);
            const auto expected=std::floor(raw*(view->SourceWidth(name)/baseline)+.5f);
            o.role_original_rectangles.at(name)[2]=expected;
            actual=actual&&snapshot.controls.at(name).width&&std::abs(*snapshot.controls.at(name).width-expected)<.0001f;}
    }
    o.role_actual_stats=actual&&count==PlayerManagerObject::GetActivePlayerCount(players)&&count>0;
}
}
