#include "core/scene/native_scene_hud_skill.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "core/characters/native_player_hud_stats_data.h"
#include "core/characters/native_player_script_property_runtime.h"
#include "core/characters/player_manager_slot.h"
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class F>void Reject(F f,const char* why){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected,why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
}
int main(int argc,char** argv)try{
    Check(argc==2,"provide original game directory");
    pal4::NativeGameDatabase database;Check(database.Load(argv[1]),"actual GameDB load");
    const auto source=database.FindTableTextById("GameString",0x6cu);Check(source.has_value(),"actual resource warning record");
    const auto expected=pal4::ConvertGameTextToUtf8(*source);Check(expected&& !expected->empty(),"actual warning conversion");
    pal4::PlayerManagerObjectState players{};
    pal4::NativePlayerHudStatsData stats(players);
    const auto script=[&](unsigned i){return Address(&players.slots[i])+pal4::PlayerManagerSlot::kScriptOffset;};
    for(unsigned i=0;i<4;++i){
        players.Word((i*0xb14u+0x654u)/4u)=pal4::PlayerManagerSlot::kScriptVtable;
        // Action identities deliberately differ from selected slot identities.
        players.Word((i*0xb14u+0xa48u)/4u)=3u-i;
    }
    unsigned acted=0,marked=0,hints=0,selected=0,expected_action=0;int expected_balance=0;
    bool fail_action=false,reenter=false;
    pal4::NativeSceneHudSkillAction* borrowed=nullptr;
    pal4::NativeSceneHudSkillServices services;
    services.arena_skills=0x1234u; // Explicit component fixture; no arena action claimed.
    services.action=[&](unsigned action){
        Check(action==expected_action,"action identity must come from +A48, not selected slot");
        Check(stats.PlayerStat(script(selected),8u)==expected_balance,"real debit must precede arena callback");
        ++acted;
        if(reenter)Reject([&]{(void)borrowed->Activate();},"recursive activation must reject before a second debit");
        if(fail_action)throw std::runtime_error("explicit action fixture failure");
    };
    services.marker=[&](unsigned action){Check(action==expected_action,"original marker action identity");++marked;};
    services.hint=[&](std::string_view text,float x,float y,float duration,unsigned parent,std::uint8_t flag){
        Check(text==*expected && x==.5f && y==std::bit_cast<float>(0x3e19999au) && duration==2.f && !parent && flag==1u,"actual database warning and original hint arguments");
        ++hints;
    };
    auto missing=services;missing.action={};
    Reject([&]{pal4::NativeSceneHudSkillAction invalid(players,database,missing);},"incomplete game services must not expose activation");
    pal4::NativeSceneHudSkillAction controller(players,database,services);borrowed=&controller;
    for(selected=0;selected<4;++selected){
        players.Word(0x2c50u/4u)=selected;expected_action=3u-selected;
        const int cost=std::array<int,4>{15,5,20,5}[expected_action];
        for(int balance:{cost-1,cost,cost+1}){
            (void)pal4::NativePlayerScriptPropertyRuntime::Set(script(selected),0x44u,8u,balance);
            const auto before=acted,prior_hints=hints;expected_balance=balance>=cost?balance-cost:balance;
            Check(controller.Activate()==1u,"original action handled result");
            Check(stats.PlayerStat(script(selected),8u)==expected_balance,"real persistent resource balance");
            Check(acted==before+(balance>=cost) && hints==prior_hints+(balance<cost),"actual permission branch");
        }
        const auto before=stats.PlayerStat(script(selected),8u);
        Check(controller.PlaceMarker()==1u && stats.PlayerStat(script(selected),8u)==before,"marker must not debit resource");
    }
    Check(acted==8u&&hints==4u&&marked==4u,"all four original action costs and thresholds");
    players.Word(0x2c50u/4u)=4u;
    Reject([&]{(void)controller.Activate();},"invalid selected owner must reject before property access");
    selected=0;expected_action=3u;players.Word(0x2c50u/4u)=selected;
    (void)pal4::NativePlayerScriptPropertyRuntime::Set(script(selected),0x44u,8u,100u);
    reenter=true;expected_balance=95;Check(controller.Activate()==1u,"action remains usable after validation failure");reenter=false;
    fail_action=true;expected_balance=90;
    Reject([&]{(void)controller.Activate();},"downstream action error must propagate");
    Check(stats.PlayerStat(script(selected),8u)==90,"original debit is not silently rolled back after action error");
    fail_action=false;expected_balance=85;Check(controller.Activate()==1u,"dispatch guard releases after downstream error");
    std::cout<<"HUD skill component passed: persistent SP/all four costs/thresholds, actual GameString, selected action identity, marker, reentry and error lifetime. Arena effects and UI flow are not exercised.\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
