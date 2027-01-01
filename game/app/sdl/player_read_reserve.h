#pragma once
#include "app/mods/field_services.h"
#include "app/mods/p0_bridge.h"
#include <ostream>
namespace pal4::sdl_game {
bool ReadReserveHeadroom();
class PlayerReadReserve {
    using Bank=portable::reserve::Bank;
    Bank bank;
    std::uint64_t revision=~std::uint64_t{},last{};
public:
    void sync(std::ostream& out){
        if(revision!=mods::contentRevision){
            revision=mods::contentRevision;bank.clear();
            try{
                const auto source=mods::GetContent("rules/resources/reserve");
                if(!source)return;
                const auto limits=mods::CheckReadReserve(nlohmann::json::parse(source->text));
                if(!ReadReserveHeadroom()){out<<"read-reserve unavailable: insufficient memory headroom"<<std::endl;return;}
                bank.enable(limits);
                out<<"read-reserve owner="<<source->package<<" packed="<<limits.bytes[0]
                   <<" decoded="<<limits.bytes[1]<<" whole="<<limits.bytes[2]<<std::endl;
            }catch(const std::exception&){
                bank.clear();out<<"read-reserve unavailable"<<std::endl;
            }
        }
        if(Bank::current!=&bank)return;
        const auto events=bank.borrowed+bank.missed+bank.restored+bank.donated;
        if(last!=events){
            last=events;
            out<<"read-reserve borrowed="<<bank.borrowed<<" returned="<<bank.restored
               <<" donated="<<bank.donated<<" missed="<<bank.missed<<std::endl;
        }
    }
};
}
