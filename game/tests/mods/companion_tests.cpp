#include "core/mods/party.h"
#include <fstream>
#include <iterator>
#include <iostream>
#include <nlohmann/json.hpp>

using namespace pal4::mods;
using J=nlohmann::json;
static void check(bool ok){if(!ok)throw std::runtime_error("recruit check failed");}
template<class F> static void reject(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("invalid recruit accepted");
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream file(argv[1],std::ios::binary);
    const std::string raw{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
    const std::string owner="aither.xuanxiao_party",id=owner+":member";
    Party p;
    PartyContent source{"party/"+owner,owner,raw,std::string(64,'a')};
    check(p.load({source}) && p.scene().empty());
    auto bad=J::parse(raw);
    bad.at("companions").push_back(bad.at("companions").at(0));
    reject([&]{Party q;auto doc=source;doc.text=bad.dump();q.load({doc});});
    reject([&]{p.invite(3261,36);});
    for(unsigned i=1;i<=99;++i)p.bindLevel(1004,i,{100*i,{int(i),int(i),int(i),0,0,0,0}});
    auto fresh=p;
    if(p.invitation(3261)->equipmentRole){
        const auto& f=p.invitation(3261)->field;
        check(f.contains(f.landing) && !f.contains(f.low) && !f.contains(f.high));
        check(f.range({0,0,0},{380,0,0}) && !f.range({0,0,0},{381,0,0}));
        check(f.range({0,0,0},{0,-119,0}) && !f.range({0,0,0},{0,120,0}));
        check(f.strike==280 && f.end==790 && f.seconds==10 && f.clip=="J02" && f.effect=="H_XS001");
        auto stock=std::make_shared<CompanionStock>();
        auto& d=(*stock)[4001];d.name="armor";d.slot=2;d.level=30;d.core[0]=25;d.core[4]=11;
        auto candidate=p;candidate.bindEquipment(4,stock);
        check(candidate.invite(3261,36));
        auto before=*candidate.find(id);
        candidate.dress(id,0,0);check(candidate.find(id)->attack==before.attack-700);
        candidate.dress(id,0,3690);check(candidate.find(id)->attack==before.attack);
        reject([&]{candidate.dress(id,3,4001);});
        candidate.dress(id,2,4001);
        check(candidate.find(id)->max_hp==before.max_hp+25 && candidate.find(id)->defense==before.defense+11);
        auto restore=p;restore.bindEquipment(4,stock);
        restore.restore(owner,candidate.record(owner));check(restore.companion(id)->armor[1]==4001);
        restore.dress(id,2,0);check(restore.find(id)->defense==before.defense);
        if(const auto* c=candidate.companion(id);c->sheet){
            const auto& arts=c->sheet->arts;
            check(arts.size()==7 && arts.front().name=="羲和玄炎" && arts[1].skill==17190);
            for(const auto& art:arts)check(art.cost==10 && c->stunts.contains(art.id));
            const auto t=c->traits();
            check(t.gain==5 && t.elements[0]==30 && t.elements[1]==60 && t.extract[5]==.1f &&
                  t.rates[0]==.15f && t.rates[1]==.01f);
            auto bare=*c;bare.armed=false;
            check(bare.traits().elements[1]==30 && bare.traits().rates[0]==0.f);
            CompanionForge forge;forge.definition=4001;forge.potential=7;forge.core=d.core;
            forge.core[4]+=9;forge.traits.attack[0]=3;forge.traits.rates[0]=.05f;
            forge.traits.elements[1]=20;forge.traits.react[4]=.035f;
            candidate.dressInstance(id,2,4001,&forge);
            check(candidate.find(id)->defense==before.defense+20);
            const auto saved=candidate.record(owner);
            restore.restore(owner,saved);check(restore.record(owner)==saved);
            check(restore.companion(id)->forged.at(2).potential==7);
            struct Stats {
                std::array<unsigned,8> core{};
                std::array<unsigned,5> elements{};
                std::array<unsigned,6> attack{};
                std::array<float,4> rates{};
                std::array<float,6> react{},extract{};
            } stats;
            std::array<unsigned,84> words{};
            restore.companion(id)->traits().project(stats,words);
            check(stats.core[1]==5 && words[13]==3 && words[32]==80 && std::bit_cast<float>(words[23])==.035f);
            auto invalid=J::parse(saved);
            invalid["characters"][id]["progress"]["forged"][0]["definition"]=4999;
            reject([&]{restore.restore(owner,invalid.dump());});check(restore.record(owner)==saved);
            restore.dress(id,2,0);
            check(restore.companion(id)->forged.empty() && restore.find(id)->defense==before.defense);
            auto badSheet=J::parse(raw);badSheet["companions"][0]["sheet"]["arts"][0]["cost"]=101;
            reject([&]{Party q;auto doc=source;doc.text=badSheet.dump();q.load({doc});});
        }
        auto invalid=J::parse(raw);invalid["companions"][0]["field"]["end"]=280;
        reject([&]{Party q;auto doc=source;doc.text=invalid.dump();q.load({doc});});
    }
    check(p.invite(3261,36) && !p.invite(3261,99));
    check(p.find(id)->attack==36+35+700 && p.find(id)->hp==350 && p.scene().size()==1);
    check(p.companion(id)->scale(17191)==1.f && p.companion(id)->stunts.size()==7);
    p.equip(id,"weapon","");
    check(!p.invite(3261,1) && p.find(id)->equipment.at("weapon")=="sword");
    auto battle=p.battle();
    battle.front().hp=1;
    p.settle(battle);reject([&]{p.settle(battle);});
    p.earn(id,100,39);
    check(p.companion(id)->level==37 && p.find(id)->hp==351);
    for(unsigned i=3;i<=5;++i)p.configureCompanion(id,i,i-1,true);
    reject([&]{p.configureCompanion(id,4,4,true);});
    const auto save=p.record(owner);
    fresh.restore(owner,save);
    check(fresh.record(owner)==save && fresh.companion(id)->rage==39 && fresh.companion(id)->leading);
    auto corrupt=J::parse(save);corrupt["characters"][id]["progress"]["slot"]=5;
    reject([&]{fresh.restore(owner,corrupt.dump());});
    check(fresh.record(owner)==save);
    fresh.earn(id,100000,200);
    check(fresh.companion(id)->scale(17191)==2.f && fresh.companion(id)->scale(17190)==1.f);
    fresh.suspend(owner);check(!fresh.invitation(3261) && fresh.scene().empty());
    std::cout<<"companion contract OK\n";
}
