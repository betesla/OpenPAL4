#include "../../render/librw/actor_sector_membership.h"
#include <stdexcept>
#include <utility>
#include <vector>

using Members=std::vector<std::vector<std::size_t>>;
using Entries=std::vector<std::pair<std::uint32_t,std::size_t>>;
void Check(bool condition){if(!condition)throw std::runtime_error("actor sector membership differs");}
void Insert(Members& members,const Entries& entries,int failAfter=-1){
    int count=0;
    for(auto [sector,id]:entries){
        if(count++==failAfter)throw std::runtime_error("injected insertion failure");
        members.at(sector).insert(members.at(sector).begin(),id);
    }
}
void Baseline(Members& members,std::size_t actor,const Entries& entries,int failAfter=-1){
    for(auto& sector:members)std::erase_if(sector,[&](auto id){return id/10==actor;});
    Insert(members,entries,failAfter);
}
void Indexed(Members& members,std::vector<std::uint32_t>& tracked,std::size_t actor,const Entries& entries,int failAfter=-1){
    std::vector<std::uint32_t> sectors;for(auto [sector,id]:entries){(void)id;sectors.push_back(sector);}
    pal4::graphics::ReplaceActorSectorMembership(members,tracked,std::move(sectors),
        [&](auto id){return id/10==actor;},[&]{Insert(members,entries,failAfter);});
}
int main(){
    Members baseline(12),indexed(12);baseline[2]={90};baseline[7]={91};indexed=baseline;
    std::vector<std::uint32_t> tracked;
    const Entries first{{2,10},{2,11},{4,10},{7,11}};
    const Entries second{{4,11},{7,10},{9,11},{9,10}};
    const Entries third{{1,10},{7,11},{11,10}};
    for(const auto* entries:{&first,&second,&third}){
        Baseline(baseline,1,*entries);Indexed(indexed,tracked,1,*entries);Check(baseline==indexed);
    }
    for(int failure=0;failure<4;++failure){
        auto expected=baseline,actual=indexed;auto sectors=tracked;
        try{Baseline(expected,1,second,failure);}catch(const std::runtime_error&){}
        try{Indexed(actual,sectors,1,second,failure);}catch(const std::runtime_error&){}
        Check(expected==actual);
        Baseline(expected,1,third);Indexed(actual,sectors,1,third);Check(expected==actual);
    }
    // Detach scans all sectors in production; a reused slot starts with no ties.
    for(auto& sector:indexed)std::erase_if(sector,[](auto id){return id/10==1;});
    for(auto& sector:baseline)std::erase_if(sector,[](auto id){return id/10==1;});
    tracked.clear();Baseline(baseline,1,first);Indexed(indexed,tracked,1,first);Check(baseline==indexed);
}
