#include "app/mods/field_services.h"
#include "core/mods/field_service_file.h"
#include "core/characters/magic_refund.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void expect(bool ok){if(!ok)throw std::logic_error("field services invariant failed");}
template<class E,class F> void throws(F test){
    try{test();}catch(const E&){return;}
    throw std::logic_error("missing expected failure");
}
void reserveTest(nlohmann::json config){
    using namespace pal4::portable::reserve;
    const auto limits=pal4::mods::CheckReadReserve(config);
    expect(limits.bytes[packed]==5u<<20 && limits.bytes[decoded]==8u<<20 && limits.bytes[whole]==4u<<20);
    config["packedKiB"]=8192;
    throws<std::invalid_argument>([&]{pal4::mods::CheckReadReserve(config);});
    const auto deny=[](Bytes&,std::size_t){throw std::bad_alloc();};
    expect(!Bank::current);
    throws<std::bad_alloc>([&]{Buffer b(whole,1,deny);});
    Bank bank;bank.enable(limits);
    {Buffer normal(whole,128);expect(normal.bytes.size()==128 && !bank.borrowed);}
    for(int i=0;i<16;i++){
        Buffer read(whole,2728436,deny);
        expect(read.bytes.size()==2728436 && read.bytes.front()==0 && read.bytes.back()==0);
        read.bytes.front()=123;
        throws<std::bad_alloc>([&]{Buffer other(whole,16,deny);});
        auto output=read.take();
        expect(output.front()==123 && bank.spare[whole].empty());
        bank.recycle(output);
        expect(!output.capacity() && bank.spare[whole].capacity()>=limits.bytes[whole]);
    }
    expect(bank.borrowed==16 && bank.restored==16 && bank.donated==16 && bank.missed==16);
    throws<std::bad_alloc>([&]{Buffer over(whole,limits.bytes[whole]+1,deny);});
    throws<std::runtime_error>([&]{
        Buffer out(decoded,2048,deny),input(packed,1024,deny);
        throw std::runtime_error("short read");
    });
    expect(bank.restored==18);
    {Buffer b(decoded,4096,deny);bank.clear();}
    expect(!Bank::current && bank.spare[decoded].capacity()==0);
    throws<std::bad_alloc>([&]{Buffer b(packed,56,deny);});
}
void steeringTest(nlohmann::json config){
    using pal4::mods::steering::Gesture;
    const auto policy=pal4::mods::CheckPointerDrive(config);
    config["height"]=0;
    throws<std::invalid_argument>([&]{pal4::mods::CheckPointerDrive(config);});
    Gesture g;
    expect(!g.begin(policy,.12f,.92f,0) && !g.begin(policy,.94f,.12f,0));
    expect(g.begin(policy,.8f,.62f,0));g.release(policy);
    expect(g.phase==Gesture::turn);
    float step=0;
    for(int t=0;t<8;t++)step+=g.advance(policy,t*16,1.f/60);
    expect(g.phase==Gesture::idle && std::abs(step-90)<.01f);
    expect(g.begin(policy,.5f,.88f,0) && g.advance(policy,250,.016f)==0);
    float moved=0;
    for(int t=0;t<100;t++)moved+=g.advance(policy,251+t*16,1.f/60);
    expect(std::abs(moved-180)<.01f && g.phase==Gesture::drive);
    g.release(policy);expect(g.phase==Gesture::idle);
    expect(g.begin(policy,.15f,.6f,1000) && g.advance(policy,1251,.02f)<0);
    g.move(policy,80);
    expect(std::abs(g.advance(policy,1280,.02f)-11.2f)<.01f && !g.remaining);
    g.release(policy);
    expect(g.begin(policy,.505f,.27f,0) && g.advance(policy,251,.016f)==0 && g.phase==Gesture::drive);
    g.release(policy);
    expect(g.begin(policy,.77f,.6f,0));g.move(policy,6);g.release(policy);
    expect(g.phase==Gesture::idle);
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    auto read=[&](const char* id){std::ifstream f{std::filesystem::path(argv[1])/id/"content/policy.json"};return nlohmann::json::parse(f);};
    using namespace pal4::portable;
    using nlohmann::json;
    auto config=[&](const char* name){
        std::ifstream f{std::filesystem::path(argv[1])/name};
        return json::parse(f);
    };
    auto shop=config("aither.pocket_shop/content/catalog.json");
    auto refund=config("aither.magic_reset/content/respec.json");
    json lock={{"packages",{{"a",json::object()},{"b",json::object()}}},
               {"resources",{{"trade/catalog","a"},{"skills/respec","b"}}},
               {"settings",{{"a",{{"full_stock_hotkey",false}}}}}};
    auto mount=[&]{
        return pal4::mods::field::Read(lock,[&](const auto&,const std::string& owner){
            return (owner=="a"?shop:refund).dump();
        });
    };
    throws<std::exception>([&]{mount();});
    lock["saveBranch"]=std::string(64,'a');
    const auto policy=mount();
    expect(policy.catalog.batches() && policy.catalog.physicalShopBaseline && policy.respec.ledgerOnly &&
           policy.catalog.modes.size()==1 && policy.respec.schools==31);
    lock["settings"]["a"]["full_stock_hotkey"]=true;
    expect(mount().catalog.modes.size()==2);
    shop["batchLabels"]=json::array({"next"});
    throws<std::exception>([&]{mount();});
    shop.erase("batchLabels");shop.erase("physicalShopBaseline");refund.erase("ledgerOnly");
    const auto old=mount();
    expect(!old.catalog.batches() && !old.catalog.physicalShopBaseline && !old.respec.ledgerOnly);
    PlayerActorState state;
    state.base[31]=60;state.current[31]=63;
    PlayerCollections journal;
    journal.indexed[0]={1,2};journal.properties[0].push_back({1,51});
    journal.forbidden={2};journal.learned={3};
    pal4::MagicDbSkillRecord skill;skill.key=1;skill.threshold_3c=51;
    const std::array table{skill};
    MagicRefundPlan plan;
    expect(!plan.prepare(31,50,state,journal,table));
    expect(plan.prepare(31,60,state,journal,table));
    plan.apply(state,journal);
    expect(state.base[31]==9 && state.current[31]==12 && journal.indexed[0]==std::vector<std::uint32_t>{2}
           && journal.properties[0].empty() && journal.forbidden.size()==1 && journal.learned.size()==1);
    expect(plan.prepare(31,60,state,journal,table));
    plan.apply(state,journal);
    expect(state.base[31]==9 && state.current[31]==12);
    reserveTest(read("aither.memory_pool"));
    steeringTest(read("dbqw.cam_follow"));
    std::cout<<"field services passed\n";
}
