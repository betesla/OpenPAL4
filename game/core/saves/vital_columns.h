#pragma once
#include "core/saves/vital_projection.h"
#include "core/characters/native_player_field_schema.h"
#include "core/characters/player_manager_save.h"
#include <bit>
#include <variant>

namespace pal4::portable::chapter_vitals {
using Party=VitalProjection::Party;
// Use the native serializer's schema and typed fields, not DAT byte offsets.
// The schema determines which scalar is writable. A record cannot supply one.
class Columns {
    std::array<std::array<std::int32_t*,6>,4> ref_{};
public:
    explicit Columns(PlayerManagerSaveState& players){
        const auto schema=NativePlayerFieldSchema::Build();
        // PlayerValue in player_manager_save.cpp: role.words[4], then
        // State().current[1,3,58,77,60]. Verify both schema and representation.
        constexpr std::array offsets{0x9f8u+80u,0x7a8u+4u,0x7a8u+12u,0x7a8u+58u*4u,
                                     0x7a8u+77u*4u,0x7a8u+60u*4u};
        for(unsigned col=0;col<offsets.size();++col){
            auto f=std::find_if(schema.begin(),schema.end(),[&](const auto& entry){
                return entry.slot_offset==offsets[col];
            });
            VitalProjection::check(f!=schema.end() && f->type==1u);
            for(unsigned i=0;i<ref_.size();++i){
                auto& fields=players.roles.at(i).player_fields;
                auto it=std::find_if(fields.begin(),fields.end(),[&](const auto& a){return a.name==f->name;});
                VitalProjection::check(it!=fields.end() && it->type==f->type);
                ref_[i][col]=std::get_if<std::int32_t>(&it->value);
                VitalProjection::check(ref_[i][col]!=nullptr);
            }
        }
    }
    Party read()const{
        Party out;
        for(unsigned i=0;i<out.size();++i){
            auto get=[&](unsigned j){return std::bit_cast<std::uint32_t>(*ref_[i][j]);};
            out[i]={get(0),get(1),get(2),get(3),get(4),get(5)};
        }
        return out;
    }
    void write(const Party& data)const noexcept{
        for(unsigned i=0;i<data.size();++i){
            *ref_[i][3]=std::bit_cast<std::int32_t>(data[i].health);
            *ref_[i][4]=std::bit_cast<std::int32_t>(data[i].condition);
            *ref_[i][5]=std::bit_cast<std::int32_t>(data[i].mana);
        }
    }
};
} // namespace pal4::portable::chapter_vitals
