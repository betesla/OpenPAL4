#include "core/combat/combat_ai_catalog.h"
#include "core/resources/original_database.h"
#include "core/session/game_data_resource_names.h"
#include "core/session/game_data_value_record.h"
#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
template<std::size_t N> std::vector<std::array<std::uint32_t,N>> Load(const OriginalTable& table){
    std::array<std::size_t,N> columns{};
    for(std::size_t i=0;i<N;++i){
        std::string key;
        if constexpr(N==14u)key=i?std::string(GameDataResourceNames::NameAt(0x8ee710u+16u*(i-1u)).value()):"AI_TYPE";
        else if(i<4u)key=std::array{"ID","AI_TYPE","TEAM_STATE","ENEMY_STATE"}[i];
        else key=std::string(GameDataResourceNames::NameAt(0x8ee640u+16u*(i-4u)).value());
        const auto it=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& f){return f.name==key;});
        if(it==table.fields.end())throw std::runtime_error("missing Combat AI field "+key);
        columns[i]=static_cast<std::size_t>(it-table.fields.begin());
    }
    std::vector<std::array<std::uint32_t,N>> result;std::map<std::uint32_t,std::size_t> positions;
    for(const auto& row:table.rows){
        if(row.size()!=table.fields.size())throw std::runtime_error("Combat AI row width mismatch");
        std::array<std::uint32_t,N> words{};
        for(std::size_t i=0;i<N;++i){
            const auto& value=row.at(columns[i]);const bool integer=N==14u?i==0u:i<4u;
            if(integer){const auto* v=std::get_if<std::uint32_t>(&value);if(!v)throw std::runtime_error("Combat AI integer field type");words[i]=*v;}
            else {const auto* v=std::get_if<float>(&value);if(!v)throw std::runtime_error("Combat AI float field type");words[i]=std::bit_cast<std::uint32_t>(*v);}
        }
        if constexpr(N==17u){
            class View final:public IGameDataValueRecordRuntime {
                std::array<std::uint32_t,17>& words_;
            public: explicit View(std::array<std::uint32_t,17>& w):words_(w){}
                std::uint32_t ReadWord(std::uint32_t a)override{return words_.at(a/4u);}
                void WriteWord(std::uint32_t a,std::uint32_t v)override{words_.at(a/4u)=v;}
            } view(words);
            if(!GameDataValueRecord::CheckValues(0u,view))throw std::runtime_error("invalid Combat AI property values");
        }
        const auto [it,inserted]=positions.emplace(words[0],result.size());
        if(inserted)result.push_back(words);else result[it->second]=words;
    }
    return result;
}
}
CombatAiCatalog::CombatAiCatalog(const OriginalDatabaseCatalogs& db)
    :configs_(Load<14>(db.combat_tables.at("AiConfig"))),properties_(Load<17>(db.combat_tables.at("AiProperty"))){}
}
