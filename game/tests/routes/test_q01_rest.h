#pragma once

#include "core/characters/player.h"
#include <array>
#include <iomanip>
#include <ostream>
#include <string_view>

namespace pal4::sdl_game {
struct TestQ01Rest {
    struct Vital {
        bool active{};
        int hp{},mp{};
        unsigned max_hp{},max_mp{};
        bool operator==(const Vital&) const =default;
    };
    using Roster=std::array<Vital,4>;
    static Roster Read(const portable::PlayerRoster& players) {
        Roster result{};
        for(std::size_t i=0;i<result.size();++i){
            const auto& slot=players.Slots()[i];const auto& p=slot.progress;
            result[i]={slot.inventory_enabled,p.hp,p.mp,p.effective.core[0],p.effective.core[2]};
        }
        return result;
    }
    static void WriteRoster(std::ostream& out,const Roster& roster){
        out<<'[';
        for(std::size_t i=0;i<roster.size();++i){
            if(i)out<<',';
            const auto& v=roster[i];
            out<<"{\"active\":"<<std::boolalpha<<v.active<<",\"hp\":"<<v.hp<<",\"mp\":"<<v.mp
               <<",\"max_hp\":"<<v.max_hp<<",\"max_mp\":"<<v.max_mp<<'}';
        }
        out<<']';
    }
    bool RecoveredAsExpected() const {
        bool active=false,hp_missing=false,mp_missing=false,all_active_full=true;
        for(std::size_t i=0;i<before.size();++i){
            auto expected=before[i];
            if(expected.active){
                active=true;
                hp_missing|=expected.hp<static_cast<int>(expected.max_hp);
                mp_missing|=expected.mp<static_cast<int>(expected.max_mp);
                all_active_full&=expected.hp==static_cast<int>(expected.max_hp) && expected.mp==static_cast<int>(expected.max_mp);
                if(choice==0){
                    expected.hp=static_cast<int>(expected.max_hp);
                    expected.mp=static_cast<int>(expected.max_mp);
                }
            }
            if(expected!=after[i])return false;
        }
        const bool verified_initial=fresh_full_roster?active && all_active_full:hp_missing && mp_missing;
        return verified_initial && hint_seen==(choice==0);
    }
    void Write(std::ostream& out) const {
        out<<std::boolalpha<<"{\"selection\":"<<choice<<",\"observed_selection\":"<<observed_choice
           <<",\"world\":"<<std::quoted(world)<<",\"scene\":"<<std::quoted(scene)<<",\"event\":"<<std::quoted(event)
           <<",\"fresh_full_roster\":"<<fresh_full_roster
           <<",\"fresh_outdoor_observed\":"<<fresh_outdoor_observed
           <<",\"fresh_house_reentered\":"<<fresh_house_reentered
           <<",\"position\":["<<position[0]<<','<<position[1]<<','<<position[2]<<']'
           <<",\"space_sent\":"<<space_sent<<",\"choice_sent\":"<<choice_sent
           <<",\"script_seen\":"<<script_seen<<",\"locked_seen\":"<<locked_seen
           <<",\"control_restored\":"<<restored<<",\"recovery_hint_seen\":"<<hint_seen<<",\"outer_script_seen\":"<<outer_seen<<",\"default_no_verified\":"<<default_no_verified<<",\"diagnostic_half_vitals\":"<<diagnostic_half_vitals
           <<",\"passed\":"<<passed<<",\"boundary\":"<<std::quoted(boundary)<<",\"before\":";
        WriteRoster(out,before);out<<",\"after\":";WriteRoster(out,after);out<<"}\n";
    }
    int choice{},observed_choice{-1};
    bool fresh_full_roster{},fresh_outdoor_observed{},fresh_house_reentered{};
    bool route_arrived{},space_sent{},choice_sent{},script_seen{},locked_seen{},hint_seen{},restored{},passed{};
    bool outer_seen{},default_no_verified{},diagnostic_half_vitals{};
    Roster before{},after{};
    std::array<float,3> position{};
    std::string_view world="Q01",scene="N01",event="ev_Q01_N01_3";
    std::string_view boundary="incomplete";
};
}
