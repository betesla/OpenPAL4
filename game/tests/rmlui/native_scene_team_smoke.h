#pragma once
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>

namespace pal4::rmlui::test {
class NativeSceneTeamSmoke final {
    std::vector<ObservedSceneTeamPlayer> original_,prior_;
    unsigned turns_{},due_{},initial_{};bool started_{},done_{};
    std::string image_;
    static void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
    static std::vector<ObservedSceneTeamPlayer> Sorted(const NativeSmokeObservation& o){
        auto players=o.scene_team;std::stable_sort(players.begin(),players.end(),[](const auto& a,const auto& b){return a.priority<b.priority;});return players;
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        if(done_)return true;
        if(!o.hud_ready||!o.scene||o.game_state!=1||frame<due_)return false;
        const auto players=Sorted(o);
        if(!started_){
            std::ofstream source(output/"scene-team-source.json");source<<"{\"members\":"<<players.size()<<",\"selected\":"<<o.scene_team_selected<<"}";
            Require(players.size()>=2u,"source archive needs two active party members for actual Tab");
            original_=prior_=players;initial_=o.scene_team_selected;
            Require(players.front().action==initial_,"source current leader does not match first priority");
            const auto page=o.presentation->Minimap()->Snapshot();image_=page.controls.at("BtnSkill").button_image_overrides.at(0).value();
            QueueSmokeKey(o.window,VK_TAB,15u);due_=frame+3;started_=true;return false;
        }
        Require(players.size()==prior_.size()&&o.scene_team_selected==prior_[1].action,"ordinary Tab did not select the second original priority");
        Require(o.scene_team_actor==prior_[1].address,"leader transition did not bind real ActorControl");
        for(unsigned i=0;i<players.size();++i){
            const auto& previous=prior_[(i+1u)%prior_.size()];
            Require(players[i].address==previous.address&&players[i].priority==prior_[i].priority,"Tab did not rotate every actual priority exactly once");
        }
        Require(players.front().position[0]==prior_.front().position[0]&&players.front().position[2]==prior_.front().position[2],"new leader did not inherit actual source planar position");
        const auto page=o.presentation->Minimap()->Snapshot();
        Require(page.controls.at("BtnSkill").button_image_overrides.at(0).value()!=image_,"selected character skill skin did not change in the modern view");
        image_=page.controls.at("BtnSkill").button_image_overrides.at(0).value();
        ++turns_;capture(output/("scene-team-"+std::to_string(turns_)+".rgba"));
        if(turns_<players.size()){prior_=players;QueueSmokeKey(o.window,VK_TAB,15u);due_=frame+3;return false;}
        Require(o.scene_team_selected==initial_,"full actual Tab cycle did not restore leader");
        for(unsigned i=0;i<players.size();++i)Require(players[i].address==original_[i].address&&players[i].priority==original_[i].priority,"full cycle did not restore priority mapping");
        std::ofstream report(output/"scene-team.json");report<<"{\"status\":\"passed\",\"ordinary_tab\":true,\"actual_leader_transition\":true,\"actor_control_rebound\":true,\"original_planar_position\":true,\"modern_skill_skin\":true,\"complete_cycle\":true,\"members\":"<<players.size()<<",\"switches\":"<<turns_<<",\"all_party_sizes\":false}";
        Require(bool(report),"team receipt");done_=true;return true;
    }
    void AfterArchive(const NativeSmokeObservation& o,const std::filesystem::path& output){
        const auto players=Sorted(o);Require(done_&&players.size()==original_.size()&&o.scene_team_selected==initial_,"actual Load did not restore team source");
        for(unsigned i=0;i<players.size();++i)Require(players[i].action==original_[i].action&&players[i].priority==original_[i].priority,"actual Load team priorities differ");
        Require(!players.empty()&&o.scene_team_actor==players.front().address,"actual Load did not restore current ActorControl owner");
        std::ofstream report(output/"scene-team-after-load.json");report<<"{\"status\":\"passed\",\"actual_load_restore\":true,\"actor_control_owner\":true}";Require(bool(report),"team after-load receipt");
    }
};
}
