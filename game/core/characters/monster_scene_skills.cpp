#include "core/characters/monster_scene_skills.h"
#include "core/math/game_vector_math.h"
#include <stdexcept>

namespace pal4::portable {
MonsterSceneSkills::MonsterSceneSkills(MonsterSceneRuntime& scene,ArenaSkillState& skills)
    :scene_(scene),skills_(skills){}
void MonsterSceneSkills::Visit(std::uint32_t manager){
    if(current_ || !scene_.ActorsBound() || scene_.Failed())
        throw std::logic_error("monster skill visit requires a live non-reentrant scene");
    for(std::size_t i=0;i<scene_.ActorCount();++i)
        if(scene_.Actor(i).ManagerToken()==manager)current_=&scene_.Actor(i);
    if(!current_)throw std::invalid_argument("monster skill visit manager is not owned");
    struct Guard{MonsterSceneActor*& slot;~Guard(){slot=nullptr;}} guard{current_};
    (void)skills_.VisitObjects([&](auto& record,std::uint32_t address){
        return pal4::MonsterDistanceTrigger::Process(record,address,current_->State(),manager,*this);
    });
}
double MonsterSceneSkills::Distance(const std::array<float,3>& delta){
    static const auto math=[]{pal4::GameMathTables tables;(void)tables.CalculateSquareRootTable();return tables;}();
    return pal4::GameVectorMath::ApproximateMagnitude(delta,math);
}
void MonsterSceneSkills::NotifyAt564(std::uint32_t address){
    if(!current_ || address!=current_->ManagerToken()+0x564u)
        throw std::invalid_argument("monster skill movement owner mismatch");
    current_->Motion().Stop();
}
std::string MonsterSceneSkills::AnimationName(std::uint32_t address){
    if(!current_ || address!=current_->ManagerToken()+0x170u)
        throw std::invalid_argument("monster skill animation owner mismatch");
    return std::string(scene_.Monsters().Action(current_->Handle()));
}
bool MonsterSceneSkills::NameEqualsIgnoreCase(std::string_view a,std::string_view b){
    const auto lower=[](unsigned char value){return value>='A' && value<='Z'?value+('a'-'A'):value;};
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;
    return true;
}
bool MonsterSceneSkills::SelectAnimation(std::uint32_t address,std::string_view name){
    if(!current_ || address!=current_->ManagerToken()+0x170u)
        throw std::invalid_argument("monster skill animation owner mismatch");
    return scene_.Monsters().SelectAction(current_->Handle(),name);
}
}
