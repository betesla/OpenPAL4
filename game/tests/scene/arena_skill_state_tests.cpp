#include "core/scene/arena_skill_state.h"
#include "core/characters/monster_behavior_manager.h"
#include <bit>
#include "core/session/game_services.h"
#include <iostream>
#include <map>
#include <set>
#include <vector>
#include <sstream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Signposts final:ArenaSignpostBackend {
    std::uint32_t next{1};std::set<std::uint32_t> actors,attached,effects;std::vector<std::uint32_t> colors;
    unsigned loads{},stops{},destroyed{},snare_loads{},updates{},sounds{};std::vector<bool> discoveries;bool fail_snare{};float elapsed{};std::array<float,3> position{};float yaw{};
    std::vector<bool> ore;std::string last_sound,last_effect;
    std::optional<ArenaSignpostPlayer> Player(unsigned index)override{if(index>3)return {};return ArenaSignpostPlayer{{1.f,2.f,3.f},45.f};}
    std::uint32_t CreateActor()override{auto id=next++;actors.insert(id);return id;}
    void LoadActor(std::uint32_t id,unsigned index)override{Check(actors.contains(id) && index>=1 && index<=10,"bad signpost resource");++loads;}
    void LoadSnare(std::uint32_t id,std::uint32_t serial)override{Check(actors.contains(id) && serial==snare_loads,"bad trap serial");if(fail_snare)throw std::runtime_error("fixture trap load failure");++snare_loads;}
    void SetAnimationRestart(std::uint32_t id,std::uint32_t flag)override{Check(actors.contains(id) && flag==0,"bad trap restart flag");}
    void AdvanceActor(std::uint32_t id,float dt)override{Check(actors.contains(id),"foreign trap update");++updates;elapsed+=dt;}
    void PlaySkillSound(std::string_view name)override{last_sound=name;++sounds;}
    void UpdateTreasureDiscovery(bool enabled)override{discoveries.push_back(enabled);}
    void UpdateOreDiscovery(bool enabled)override{ore.push_back(enabled);}
    void SetPosition(std::uint32_t id,const std::array<float,3>& p)override{Check(actors.contains(id),"foreign signpost position");position=p;}
    void SetRotation(std::uint32_t id,float y)override{Check(actors.contains(id),"foreign signpost rotation");yaw=y;}
    void Attach(std::uint32_t id)override{Check(actors.contains(id),"foreign signpost attach");attached.insert(id);}
    void Detach(std::uint32_t id)override{Check(actors.contains(id),"foreign signpost detach");attached.erase(id);}
    void SetColor(std::uint32_t id,std::uint32_t color)override{Check(actors.contains(id),"foreign signpost color");colors.push_back(color);}
    void DestroyActor(std::uint32_t id)override{Check(actors.erase(id)==1,"foreign signpost destroy");attached.erase(id);++destroyed;}
    ArenaSignpostEffect CreateEffect(std::string_view name,const std::array<float,3>& p)override{Check(name=="M_001" || name=="Signpost" || name=="Enthrall","wrong skill effect");last_effect=name;Check(p==std::array<float,3>{1.f,2.f,3.f},"wrong effect position");auto id=next++;effects.insert(id);return {id,7u};}
    bool EffectActive(ArenaSignpostEffect e)override{return e.owner==7u && effects.contains(e.id);}
    void StopEffect(ArenaSignpostEffect e)override{Check(e.owner==7u && effects.erase(e.id)==1,"foreign signpost effect");++stops;}
};
template<class F> void Reject(F action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}Check(failed,"missing arena skill service was accepted");}
}
int main(){
    try{
        std::ostringstream trace;GameServices services(trace);
        const ScriptCall call{180,0,{}};const ScriptRequest request{{1,1},call};
        Reject([&]{(void)services.Invoke(request);});
        ArenaSkillState owner;unsigned cleanups{},restores{};
        const ScriptRequest restore{{1,2},{181,0,{}}};
        Reject([&]{(void)services.Invoke(restore);});
        services.show_signpost=[&]{(void)owner.ShowSignpost();++restores;};
        Check(!services.Invoke(restore).suspend && restores==1,"signpost restore must use the real empty second array");
        services.hide_skill_object=[&]{(void)owner.HideSkillObject();++cleanups;};
        Check(!services.Invoke(request).suspend && cleanups==1,
            "giHideGASkillObject did not clean through its arena manager");
        Check(!services.Invoke(request).suspend && cleanups==2,
            "repeated arena skill cleanup failed");
        ScriptGlobals globals{};ScriptStack scripts(globals);
        scripts.Compile("restore","void Run(){giHideGASkillObject();giShowSignpost();giShowSignpost();global_mvar=10400;}");
        Check(scripts.Push("restore","void Run()",services).has_value() && scripts.Tick(0)==ScriptState::finished,
              "actual script hide/restore route failed");
        Check(cleanups==3 && restores==3 && globals[0]==10400,"script restore bypassed actual service owner");
        const ScriptRequest malformed{{1,3},{181,0,{std::int32_t(1)}}};
        Reject([&]{(void)services.Invoke(malformed);});
        Signposts backend;ArenaSkillState signposts;signposts.BindSignpostBackend(backend);
        for(unsigned i=0;i<11;++i)Check(signposts.PlaceSignpost(0)==1u,"signpost placement failed");
        Check(backend.loads==11 && backend.actors.size()==11 && backend.attached.size()==11 &&
              backend.position==std::array<float,3>{1.f,2.f,3.f} && backend.yaw==45.f,"signpost player snapshot or capacity failed");
        signposts.UpdateSignpostFade(0.5f);
        Check(!backend.colors.empty() && backend.colors.back()==0x80808080u && backend.destroyed==0,"oldest signpost fade midpoint differs");
        signposts.UpdateSignpostFade(0.5f);
        Check(backend.destroyed==1 && backend.actors.size()==10 && backend.attached.size()==10,"oldest signpost did not retire");
        (void)signposts.HideSkillObject();Check(backend.attached.empty(),"hide did not detach retained signposts");
        (void)signposts.ShowSignpost();Check(backend.attached.size()==10,"restore did not reattach retained signposts");
        signposts.ResetForScene();Check(backend.actors.empty() && backend.attached.empty() && backend.destroyed==11,"scene reset did not retire markers");
        Reject([&]{(void)signposts.UsePlayerSkill(4);});
        Check(signposts.UsePlayerSkill(0)==1u && backend.snare_loads==1 && backend.sounds==1 && backend.last_sound=="WF032.wav" && backend.attached.size()==1,"Tianhe trap creation failed");
        unsigned visits{};(void)signposts.VisitObjects([&](auto& trigger,auto){++visits;Check(trigger.active==1 && trigger.kind==0 && trigger.position==std::array<float,3>{1.f,2.f,3.f},"trap record mismatch");return 1u;});
        Check(visits==1,"trap record was not visible to monster consumer");
        signposts.UpdateSceneSkills(9.f);Check(backend.updates==1 && backend.actors.size()==1,"trap expired before ten seconds");
        signposts.UpdateSceneSkills(1.f);Check(backend.actors.empty(),"trap fade did not consume the same update delta at ten seconds");
        Check(signposts.UsePlayerSkill(0)==1u,"second trap creation failed");
        (void)signposts.VisitObjects([&](auto& trigger,auto){trigger.active=0;return 1u;});
        signposts.UpdateSceneSkills(0.25f);Check(backend.actors.size()==1,"consumed trap did not enter fade");
        signposts.UpdateSceneSkills(0.75f);Check(backend.actors.empty() && backend.sounds==2,"consumed trap failed to retire");
        Check(signposts.UsePlayerSkill(1)==1u && backend.discoveries==std::vector<bool>{true} && backend.sounds==3 && backend.last_sound=="WF033.wav","treasure discovery did not start");
        visits=0;(void)signposts.VisitObjects([&](auto& trigger,auto record){++visits;Check(trigger.active==1 && trigger.kind==1 && !signposts.ActorForRecord(record),"treasure record mismatch");return 1u;});
        Check(visits==1,"treasure record missing");
        signposts.UpdateSceneSkills(9.f);Check(backend.discoveries==std::vector<bool>{true},"treasure discovery ended early");
        signposts.UpdateSceneSkills(1.f);Check(backend.discoveries==std::vector<bool>({true,false}),"treasure discovery did not expire");
        Check(signposts.UsePlayerSkill(1)==1u,"second treasure action failed");
        (void)signposts.HideSkillObject();Check(backend.discoveries==std::vector<bool>({true,false,true}),"script hide changed original discovery callback semantics");
        const auto stops=backend.stops;
        Check(signposts.UsePlayerSkill(2)==1u && backend.last_effect=="Enthrall" && backend.last_sound=="WF034.wav" &&
              backend.effects.size()==1 && backend.actors.empty(),"Mengli incense effect did not start");
        pal4::MonsterBehaviorManagerState monster{};
        pal4::MonsterDistanceTriggerRuntimeStub distance;
        monster.words[0xb0/4]=std::bit_cast<std::uint32_t>(2.f);
        monster.words[0xb4/4]=std::bit_cast<std::uint32_t>(3.f);
        visits=0;(void)signposts.VisitObjects([&](auto& trigger,auto record){
            ++visits;
            Check(trigger.kind==2 && trigger.active==1 && !signposts.ActorForRecord(record),"incense record mismatch");
            for(float x:{152.f,151.f}){
                monster.words[0xac/4]=std::bit_cast<std::uint32_t>(x);
                (void)pal4::MonsterDistanceTrigger::Process(trigger,record,monster,0x10000u,distance);
                Check(monster.words[0x730/4]==(x==151.f?2u:0u) && trigger.active==1,"incense distance or consumption mismatch");
            }
            return 1u;
        });
        Check(visits==1 && std::bit_cast<float>(monster.words[0x734/4])==10.f,"incense did not reach monster");
        signposts.UpdateSceneSkills(9.f);Check(backend.effects.size()==1,"incense stopped early");
        signposts.UpdateSceneSkills(1.f);Check(backend.effects.empty() && backend.stops==stops+1,"incense did not expire");
        Check(signposts.UsePlayerSkill(2)==1u,"second incense failed");
        (void)signposts.HideSkillObject();Check(backend.effects.empty() && backend.stops==stops+2,"scene hide retained incense");
        Check(signposts.UsePlayerSkill(3)==1u && backend.last_sound=="WF035.wav" && backend.ore==std::vector<bool>{true},"Ziying ore discovery did not start");
        signposts.UpdateSceneSkills(10.f);
        Check(backend.ore==std::vector<bool>({true,false}) && backend.effects.empty(),"ore discovery did not expire");
        backend.fail_snare=true;Reject([&]{(void)signposts.UsePlayerSkill(0);});
        Check(backend.actors.empty() && backend.attached.empty(),"failed trap load retained actor");
        signposts.ResetForScene();signposts.Close();
        owner.Close();
        owner.Close();
        Reject([&]{(void)owner.HideSkillObject();});
        Reject([&]{(void)owner.ShowSignpost();});
        std::cout<<"arena hide/restore script routes use the shared real empty manager and reject retired owners\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
