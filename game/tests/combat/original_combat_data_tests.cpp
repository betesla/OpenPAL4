#include "core/combat/original_combat_data.h"
#include "core/scene/arena_source.h"
#include <filesystem>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const auto db=ReadOriginalDatabasePackage(std::filesystem::path(argv[1]));
        const auto& monsters=db.combat_tables.at("Monster");
        const auto& skills=db.combat_tables.at("Skill");
        std::cout<<"raw Monster: fields="<<monsters.fields.size()<<" rows="<<monsters.rows.size()
                 <<"; Skill: fields="<<skills.fields.size()<<" rows="<<skills.rows.size()<<'\n';
        ArenaSource source{std::filesystem::path(argv[1])};
        const auto bytes=source.ReadSceneMember("M01\\1\\mstInfo.mst");
        Check(bytes.has_value(),"missing M01 MST");
        std::istringstream input(std::string(bytes->begin(),bytes->end()));
        const auto scene=ReadSceneMonsters(input);
        std::set<std::int32_t> encounter_ids;
        for(const auto& monster:scene)for(const auto id:monster.values)
            if(id)encounter_ids.insert(static_cast<std::int32_t>(id));
        Check(!encounter_ids.empty(),"M01 has no encounter IDs");
        std::cout<<"raw M01 MST encounter IDs:";
        for(const auto id:encounter_ids)std::cout<<' '<<id;
        std::cout<<'\n';
        std::size_t id_column=monsters.fields.size();
        for(std::size_t i=0;i<monsters.fields.size();++i)
            if(monsters.fields[i].name=="MONSTER_ID")id_column=i;
        Check(id_column<monsters.fields.size(),"missing raw Monster ID column");
        for(const auto& row:monsters.rows){
            const auto id=static_cast<std::int32_t>(std::get<std::uint32_t>(row.at(id_column)));
            if(!encounter_ids.contains(id))continue;
            std::cout<<"raw Monster "<<id<<":";
            for(std::size_t i=0;i<row.size();++i){
                std::cout<<' '<<monsters.fields[i].name<<'=';
                std::visit([](const auto& value){std::cout<<value;},row[i]);
            }
            std::cout<<'\n';
        }
        const auto data=ReadOriginalCombatData(db);
        Check(data.monsters.size()==monsters.rows.size(),"Monster count mismatch");
        Check(data.skills.size()==skills.rows.size(),"Skill count mismatch");
        for(const auto id:encounter_ids){
            const auto& monster=data.monsters.at(id);
            Check(monster.Find("MONSTER_ID") && std::get<std::uint32_t>(*monster.Find("MONSTER_ID"))==static_cast<unsigned>(id),"Monster ID mismatch");
            for(const auto* key:{"MA_NAME","MA_MODEL","MA_TEXTURE","MONSTER_MAGIC_1"})
                Check(monster.Find(key),"missing original Monster field");
            for(const auto& row:monsters.rows){
                if(std::get<std::uint32_t>(row.at(id_column))!=static_cast<unsigned>(id))continue;
                for(std::size_t i=0;i<row.size();++i)
                    Check(monster.Find(monsters.fields[i].name) && *monster.Find(monsters.fields[i].name)==row[i],"Monster raw field changed");
            }
            std::cout<<"Monster "<<id<<" model="<<std::get<std::string>(*monster.Find("MA_MODEL"))<<'\n';
        }
        Check(data.skills.contains(17020),"missing original Skill 17020");
        Check(std::get<std::uint32_t>(*data.stunt.at(15001).Find("ATTACHED_SKILL"))==17057,"M01 Stunt link mismatch");
        Check(std::get<std::uint32_t>(*data.skills.at(17057).Find("EXIST_TIME"))==0,"M01 Skill duration mismatch");
        for (const auto id:encounter_ids) Check(MonsterPassiveSkills(data,data.monsters.at(id)).empty(),"M01 unexpected passive");
        auto fixture=data;
        fixture.skills.at(17057).fields.at("EXIST_TIME")=0xffffffffu;
        Check(MonsterPassiveSkills(fixture,fixture.monsters.at(2501))==std::vector<std::int32_t>{17057},"permanent passive selection mismatch");
        fixture.magic[15001]=fixture.stunt.at(15001);
        fixture.stunt.at(15001).fields.at("ATTACHED_SKILL")=999999u;
        Check(MonsterPassiveSkills(fixture,fixture.monsters.at(2501)).empty(),"Stunt priority mismatch");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
