#include "core/mods/director_stock.h"
#include "core/effects/battle_look.h"
#include <iostream>

namespace {
using namespace pal4::mods::director;
template<class F> void reject(F action){
    try{action();}catch(const std::exception&){return;}
    throw std::logic_error("accepted invalid battle director data");
}
}
int main()try{
    const Json spec={{"schema",1},{"effects",{"Sigil_7"}},{"learnable",{7001u,7002u}}};
    require(parse(spec).spells.size()==2,"lost learning records");
    {
        auto fx=spec;
        fx["presentation"]=true;
        require(parse(fx).presentation && !parse(spec).presentation,"presentation must be opt-in");
        fx["presentation"]="yes";reject([&]{(void)parse(fx);});
        const auto p=pulse(Json::array({1100,-20,8,18}));
        require(p.ms==1100 && p.yaw==-20 && p.back==8 && p.shake==18,"camera pulse lost");
        reject([&]{(void)pulse(Json::array({-1,0,0,0}));});
        reject([&]{(void)pulse(Json::array({4001,0,0,0}));});
        reject([&]{(void)pulse(Json::array({420,121,0,0}));});
        reject([&]{(void)pulse(Json::array({420,0,41,0}));});
        reject([&]{(void)pulse(Json::array({420,0,0,101}));});
        reject([&]{(void)pulse(Json::array({420,0,0.5,0}));});
        using namespace pal4::portable;
        RenderCamera original;
        CombatPulse shot{.5f,1.f,4.f,12.f,0.f};
        auto c=shot.sample(original);
        require(c.eye[2]<-11.f && c.at[0]>.05f &&
                std::abs(c.right[0]*c.at[0]+c.right[2]*c.at[2])<.0001f,"camera envelope broken");
        const auto m=CombatPulse::matrix(c);
        require(std::isfinite(m[14]) && m[15]>11.f,"view projection not updated");
        auto flat=original;flat.projection=RenderProjection::parallel;
        require(shot.sample(flat)==flat,"changed 2D projection");
        shot.advance(.5f);
        require(shot.sample(original)==original && !shot.active(),"camera did not release");
        struct Sprite {std::array<std::uint8_t,4> color{200,100,50,200};};
        ParticleStyle style{35,55};
        for(bool additive:{false,true}){
            std::vector<Sprite> sprites(100);
            std::size_t cursor=0;
            style.select(sprites,cursor,additive);
            require(cursor==100 && sprites.size()==35 && sprites.front().color[3]==110 &&
                    sprites.front().color[0]==(additive?110:200),"instance filtering mismatch");
            struct V {float color[4]{1,1,1,1};};
            struct D {unsigned first{},count{};};
            struct Packet {std::vector<D> draws;std::vector<V> vertices;};
            Packet mesh{{{0,600}},std::vector<V>(600)};
            style.vertices(mesh,additive);
            require(mesh.draws.front().count==210 && std::abs(mesh.vertices[209].color[3]-.55f)<.001f &&
                    std::abs(mesh.vertices[209].color[0]-(additive ? .55f : 1.f))<.001f,"mesh filtering mismatch");
        }
    }
    auto extended=spec;
    extended["bindings"]={{"H",8},{"Shift",9},{"Pad.lt+rt",12}};
    extended["enabledBy"]="engine";extended["gamepadBy"]="pad";
    auto parsed=parse(extended);
    require(!configure(parsed,Json{{"engine",false},{"pad",false}}) && !parsed.bindings.gamepad,"switch ignored");
    require(configure(parsed,Json{{"engine",true},{"pad",true}}) && int(parsed.bindings.commands.at("H"))==8,"binding lost");
    reject([&]{configure(parsed,Json{{"engine",true}});});
    for(const int n:{-1,6,64}){
        extended["bindings"]["H"]=n;
        reject([&]{(void)parse(extended);});
    }
    auto bad=spec;
    bad["effects"]={"../bad"};
    reject([&]{(void)parse(bad);});
    bad=spec;bad["learnable"]={5,5};
    reject([&]{(void)parse(bad);});
    bad=spec;bad["loadout"]=true;
    require(parse(bad).loadout && !parse(spec).loadout,"loadout not opt-in");
    bad["loadout"]="yes";reject([&]{(void)parse(bad);});
    bad=spec;bad["affinity"]=true;
    require(parse(bad).affinity && !parse(spec).affinity,"affinity must be opt-in");
    bad["affinity"]=1;reject([&]{(void)parse(bad);});
    {
        struct Actor {
            std::array<std::uint32_t,63> words{};
            std::uint32_t CurrentPropertyWord(unsigned i) const {return words.at(i);}
        } actor;
        actor.words[13]=10;
        actor.words[18]=std::bit_cast<std::uint32_t>(std::int32_t{-35});
        actor.words[31]=50;
        actor.words[35]=std::bit_cast<std::uint32_t>(std::int32_t{-5});
        actor.words[19]=std::bit_cast<std::uint32_t>(1.f);
        actor.words[26]=std::bit_cast<std::uint32_t>(1.5f);
        actor.words[61]=std::bit_cast<std::uint32_t>(0.75f);
        actor.words[62]=std::bit_cast<std::uint32_t>(1.25f);
        auto sample=affinity(actor);
        require(sample==Json{{"elements",{50,0,0,0,-5}},{"additional",{10,0,0,0,0,-35}},
                             {"react",{1,0,0,0,0,0}},{"extract",{0,1.5,0,0,0,0}},
                             {"damage",{0.75,1.25}}},"combat channel order or units");
        actor.words[25]=0x7fc00000u;
        reject([&]{(void)affinity(actor);});
        require(sample.at("extract").at(0)==0,"snapshot followed later writes");
    }
    Wallet wallet;
    wallet.cash=200;wallet.owned[43]=3;wallet.prices[1]={100,{{43,2}},false};
    wallet.targets[2]={17,1,0};
    reject([&]{wallet.checkOrder(Json::array({1,2}));});
    wallet.checkOrder(Json::array({1,-1}));
    reject([&]{wallet.checkOrder(Json::array({1,-1}));});
    require(wallet.paid==100 && wallet.spent.at(43)==2,"double charge");
    wallet.prices[5]={0,{},true};
    wallet.checkOrder(Json::array({5,2}));
    reject([&]{wallet.checkOrder(Json::array({5,2}));});
    reject([&]{wallet.checkOrder(Json::array({8,-1}));});
    const Json panel=Json::array({Json::array({"Choose",0,30,80,40,0}),Json::array({"Close",80,30,80,40,6})});
    require(labels(panel).size()==2,"lost button");
    bad=panel;bad[0][5]=63;require(int(labels(bad)[0].input)==63,"last command");
    bad[0][5]=64;reject([&]{(void)labels(bad);});
    bad=panel;bad[1][1]=79;
    reject([&]{(void)labels(bad);});
    bad=panel;bad[1][5]=5;
    reject([&]{(void)labels(bad);});
    const std::vector<Vitals> bounds{{100,80,100},{210,40,100}};
    const Json victory=Json::array({Json::array({90,65,18}),Json::array({0,0,0})});
    require(receipt(victory,bounds,1,1,false).at(0).qi==18,"lossy result");
    reject([&]{(void)receipt(victory,bounds,1,2,true);});
    bad=victory;bad[0][1]=81;
    reject([&]{(void)receipt(bad,bounds,1,1,true);});
    bad=victory;bad[1][0]=1;
    reject([&]{(void)receipt(bad,bounds,1,3,false);});
    require(receipt(bad,bounds,1,3,true).size()==2,"escape rejected");
    std::cout<<"director policy, controls, outcome checks OK\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
