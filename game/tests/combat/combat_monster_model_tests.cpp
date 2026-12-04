#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace { void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);} }
struct Events final : ICombatLiveStatEvents {
    std::vector<std::string> calls;
    void MirrorCurrentStat4(std::int32_t) override { calls.push_back("mirror"); }
    void HealthStateChanged(std::int32_t,std::int32_t) override { calls.push_back("health"); }
    void BecameAlive() override { calls.push_back("alive"); }
    void CurrentStatChanged(std::uint32_t index,std::int32_t,std::int32_t) override { calls.push_back("stat"+std::to_string(index)); }
};
struct JoinServices final : ICombatMonsterJoinServices {
    Events& events;
    explicit JoinServices(Events& e):events(e) {}
    void RefreshModel() override { events.calls.push_back("refresh"); }
    std::uint32_t JoinStage() override { events.calls.push_back("stage"); return 1; }
    std::uint32_t JoinScene() override { events.calls.push_back("scene"); return 42; }
};
struct RemovalEvents final : ICombatSkillRemovalEvents {
    std::vector<std::int32_t> ids;
    void SkillRemoved(const CombatOwnedSkill& skill) override { ids.push_back(skill.id); }
};
struct FailingRemoval final : ICombatSkillRemovalEvents {
    void SkillRemoved(const CombatOwnedSkill&) override { throw std::runtime_error("removal callback"); }
};
struct Lifecycle final:ICombatModelLifecycle {
    bool CombatInactive() const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&) override{}
    void DisableCamera(Actor&,ActorPlayback&) override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t) override{}
};
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path root(argv[1]);
        const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(root));
        auto source=std::make_shared<ArenaSource>(root);
        Lifecycle lifecycle;CombatModelPool pool(source,lifecycle);CombatActorRegistry registry;
        Events events;
        JoinServices join(events);
        RemovalEvents removal;
        CombatSkillCollection collection;
        collection.Adopt({17057,1,false}); collection.Adopt({17020,2,true});
        FailingRemoval failure;
        bool removed_failure=false;try{collection.Cleanup(failure);}catch(const std::runtime_error&){removed_failure=true;}
        Check(removed_failure && !collection.Empty(),"cleanup exception did not preserve remaining skill");
        collection.Cleanup(removal);
        Check(collection.Empty() && removal.ids==std::vector<std::int32_t>{17020},"cleanup retry mismatch");
        for(const auto [id,hp]:{std::pair{2500,70u},std::pair{2501,30u}}){
            CombatMonsterModel model(data,id,2);
            const auto token=registry.Register(model);model.BindModel(registry,token,pool);
            bool unrefreshed=false;try{(void)model.Model();}catch(const std::logic_error&){unrefreshed=true;}
            Check(unrefreshed,"unrefreshed model was accessible");
            model.ModelBinding().Refresh();
            Check(model.Id()==id && model.Slot()==2,"monster identity mismatch");
            Check(model.PassiveSkillIds().empty(),"M01 unexpected permanent passive");
            Check(model.FormationPosition()==std::array<float,3>{161.f,0.f,-91.f},"monster formation mismatch");
            const auto* base=model.BaseProperties().Find("CA_MAX_HP");
            const auto* initial=model.InitialProperties().Find("CA_MAX_HP");
            Check(base && initial && std::get<std::uint32_t>(*base)==hp && *initial==*base,"monster base HP mismatch");
            auto& stats=model.BindStats(events);
            Check(model.ActorState().base[82]==2u && model.ActorState().current[82]==2u,"monster initial stage slot was not mirrored");
            Check(model.SetMirroredStageSlot(6u)==6u && model.Slot()==6u && !model.FormationPosition(),"monster stage retirement slot mismatch");
            Check(model.ActorState().base[82]==6u && model.ActorState().current[82]==6u && model.CurrentPropertyWord(82u)==6u,"monster stage slot was not mirrored");
            (void)model.SetMirroredStageSlot(2u);
            Check(model.FormationPosition()==std::array<float,3>{161.f,0.f,-91.f},"monster formation was not restored");
            Check(stats.Stat(0)==static_cast<std::int32_t>(hp),"monster maximum HP conversion mismatch");
            Check(stats.CurrentStat(7)==0,"unexpected source HP");
            bool not_ready=false;try{(void)model.JoinStageAndScene(join);}catch(const std::logic_error&){not_ready=true;}
            Check(not_ready,"join before rebuild accepted");
            Check(model.Skills().Empty(),"new monster skill collection not empty");
            model.CleanupSkills(removal);
            Check(model.RebuildStats()==3,"rebuild health state mismatch");
            events.calls.clear();
            Check(model.JoinStageAndScene(join)==42,"join return mismatch");
            Check(stats.CurrentStat(7)==static_cast<std::int32_t>(hp),"join HP mismatch");
            Check(stats.CurrentStat(9)==stats.Stat(2),"join MP mismatch");
            Check(events.calls.size()>=4 && events.calls[0]=="health" && events.calls[1]=="alive" && events.calls[2]=="stat7", "join health event order mismatch");
            const auto refresh=std::find(events.calls.begin(),events.calls.end(),"refresh");
            Check(refresh!=events.calls.end() && events.calls.end()-refresh==3 &&
                  refresh[1]=="stage" && refresh[2]=="scene","join event order mismatch");
            Check(model.Damage().AddCurrent(7,-1)==static_cast<std::int32_t>(hp-1),"monster HP damage failed");
            (void)model.Damage().SetCurrent(8,17);
            (void)model.Damage().SetCurrent(9,11);
            (void)model.RebuildStats();
            Check(stats.CurrentStat(7)==static_cast<std::int32_t>(hp-1) && stats.CurrentStat(8)==17 && stats.CurrentStat(9)==11,"rebuild did not preserve current values");
            events.calls.clear();
            stats.WriteCurrentRaw(0u,3000u);
            stats.WriteCurrentRaw(1u,2u);
            stats.WriteCurrentRaw(2u,81u);
            model.ClearCurrentLootSlot(0u);
            model.ClearCurrentLootSlot(1u);
            Check(model.CurrentStat(0u)==0 && model.CurrentStat(1u)==0 && model.CurrentStat(2u)==81,
                  "item steal must clear only the item slots");
            model.ClearCurrentLootSlot(2u);
            model.ClearCurrentLootSlot(2u);
            Check(model.CurrentStat(2u)==0 && model.CurrentStat(7u)==static_cast<std::int32_t>(hp-1) &&
                  events.calls==std::vector<std::string>{"stat0","stat1","stat2"},
                  "loot consumption must emit changed slots once without changing HP");
            model.Skills().Adopt({17057,1,false});
            model.Skills().Adopt({17020,2,true});
            bool unsupported=false;try{(void)model.RebuildStats();}catch(const std::logic_error&){unsupported=true;}
            Check(unsupported,"nonempty skill execution accepted");
            model.CleanupSkills(removal);
            Check(removal.ids.size()>=2 && removal.ids[removal.ids.size()-2]==17057 && removal.ids.back()==17020 && model.Skills().Empty(),"owned skill cleanup failed");
            const auto* resource=model.BaseProperties().Find("MA_MODEL");
            Check(resource && std::get<std::string>(*resource)==(id==2500?"402":"401"),"monster resource name mismatch");
            Check(!model.Model().mesh.vertices.empty() && !model.Model().mesh.textures.empty(),"original monster model or texture missing");
            std::vector<Vertex> vertices;model.Playback().Sample(vertices);
            Check(!vertices.empty(),"monster bind pose is empty");
            Check(model.Playback().Select("Z01"),"original test idle animation is unavailable");
            model.Playback().Advance(.1f);
            std::vector<Matrix> frames;model.Playback().SampleFrames(frames);
            model.Playback().Sample(vertices);
            Check(model.Playback().Time()==.1f && frames.size()==model.Model().frames.size(),
                  "original monster animation resource did not advance");
            model.ModelBinding().Detach();registry.Unregister(token);
        }
        CombatMonsterModel deferred(data,2500,6);
        Check(!deferred.FormationPosition(),"deferred slot has a fixed position");
        bool rejected=false;try{CombatMonsterModel invalid(data,2500,7);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected,"invalid slot accepted");
        rejected=false;try{CombatMonsterModel invalid(data,-1,0);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected,"unknown ID accepted");
        auto unsupported=data;
        unsupported.monsters.at(2500).fields.at("MA_TEXTURE")=std::string("override");
        rejected=false;try{CombatMonsterModel invalid(unsupported,2500,0);}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"unsupported texture override accepted");
        std::cout<<"M01 Combat monster resource and source properties passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
