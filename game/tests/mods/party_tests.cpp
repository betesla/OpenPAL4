#include "party_load.h"
#include "core/mods/party_records.h"
#include "../../app/mods/battle_items.h"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace pal4::mods;

void check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
}
template<class F>
void rejects(F fn, const char* why) {
    try { fn(); } catch (const std::exception&) { return; }
    throw std::runtime_error(std::string("accepted invalid party: ") + why);
}

Json definition(std::string id) {
    return {{"id",id},{"name","Traveler " + id},{"model","actors/" + id},
            {"hp",100},{"mp",35},{"attack",12},{"defense",8},{"speed",11},
            {"skills",{"demo:magic/ice","burn"}},{"equipment",{{"hand","demo:sword"}}}};
}

PartyContent roster(const std::string& owner, int count) {
    Json doc{{"schema",1},{"characters",Json::array()},{"members",Json::array()}};
    for (int i=0; i<count; ++i) {
        auto id = "role" + std::to_string(i);
        doc["characters"].push_back(definition(id));
        doc["members"].push_back(id);
    }
    return {"party/" + owner,owner,doc.dump(),std::string(64,'a')};
}

void dynamic_party() {
    auto a = roster("alpha",5), b = roster("beta",2);
    Party p;
    check(p.load({b,a}),"initial load");
    check(p.scene().size()==7 && p.scene()[5].id=="beta:role0","party size and deterministic resource order");
    check(!p.find("role0") && p.find("alpha:role0")->owner=="alpha","namespaced identity");
    auto& live = ActiveParty();
    live = p;
    live.move("beta:role1",0);
    live.leave("alpha:role3");
    check(live.scene()[0].id=="beta:role1" && live.scene().size()==6 && live.find("alpha:role3"),"leave keeps definition");
    live.join("alpha:role3");
    live.move("beta:role1",6);
    live.learn("beta:role1","wind");
    live.equip("beta:role1","hand","");
    live.equip("beta:role1","charm","opal");
    const auto before = live.describe();
    check(!live.load({a,b}) && live.describe()==before,"unchanged reload is not a reset");
    check(live.battle().back().skills.size()==3 && live.scene().back().equipment.at("charm")=="opal",
          "battle and scene see same skills and equipment");
    check(p.describe()!=live.describe(),"separate simulation owner");
    rejects([&]{ live.move("beta:role1",7); },"order overflow");
    rejects([&]{ live.join("beta:role1"); },"duplicate join");
    rejects([&]{ live.apply(R"([{"op":"leave","id":"alpha:role1"},{"op":"move","id":"missing","position":0}])"); },
            "transaction must roll back");
    check(live.describe()==before,"invalid edits must not leak");
    auto result = live.battle();
    result[0].hp = 1;
    result.back().mp = 36;
    rejects([&]{ live.settle(result); },"mana overflow after previous valid player");
    check(live.describe()==before,"no partial settlement");
    result.back().mp = 0;
    result.back().model = "changed";
    rejects([&]{ live.settle(result); },"altered definition");
    result = live.battle();
    result[0].hp = 0;
    live.settle(result);
    check(live.scene()[0].hp==0,"victory updates only live overlay");
    rejects([&]{ live.settle(result); },"double settlement");
    auto stale = live.battle();
    live.leave(stale.back().id);
    live.join(stale.back().id);
    rejects([&]{ live.settle(stale); },"stale battle even with identical order");
    b.author = std::string(64,'c');
    check(live.load({a,b}) && live.scene()[0].hp==100,"identity rotation resets overlay");
    live.clear();
    check(live.scene().empty() && !live.find("alpha:role0"),"unload clears overlay");
}

PartyContent scripted() {
    auto a = roster("alpha",2);
    auto spec = Json::parse(a.text);
    spec["members"] = Json::array({"role0"});
    spec["actions"] = Json::parse(R"([
      {"event":"load","handler":"choose","result":1,"commands":[{"op":"join","id":"role1"}]},
      {"event":"load","handler":"choose","result":2,"commands":[{"op":"leave","id":"role0"}]},
      {"event":"battle","handler":"change","result":3,"commands":[{"op":"move","id":"role1","position":0}]},
      {"event":"battle","handler":"deny","result":4,"commands":[{"op":"join","id":"role0"}]},
      {"event":"victory","handler":"change","result":5,"commands":[{"op":"update","id":"role1","hp":80,"mp":10}]},
      {"event":"scene","handler":"change","result":6,"commands":[{"op":"learn","id":"role1","skill":"wind"}]},
      {"event":"ui","handler":"button","result":7,"commands":[{"op":"equip","id":"role1","slot":"hand","item":"new"}]}
    ])");
    a.text = spec.dump();
    return a;
}

void actions() {
    Party p;
    p.load({scripted()});
    int calls = 0;
    p.dispatch("load",1,[&](auto owner,auto method,auto value){
        check(owner=="alpha" && method=="choose" && value==1,"action identity");
        ++calls;
        return 1;
    });
    check(calls==1 && p.scene().size()==2,"call once per method, branch by return value");
    const auto before = p.describe();
    rejects([&]{ p.dispatch("battle",2,[](auto,auto method,auto){return method=="deny" ? 4 : 3;}); },
            "invalid later command");
    check(p.describe()==before,"event failure rolled back order");
    auto pass = [](auto,auto,auto value){return value;};
    p.dispatch("battle",3,pass);
    check(p.battle()[0].id=="alpha:role1","battle reorders");
    p.dispatch("victory",5,pass);
    p.dispatch("scene",6,pass);
    p.receipt("wrong","button",7);
    check(p.scene()[0].equipment.at("hand")=="demo:sword","wrong UI owner");
    p.receipt("alpha","button",7);
    const auto actor = p.scene().front();
    check(actor.hp==80 && actor.mp==10 && actor.skills.back()=="wind" &&
          actor.equipment.at("hand")=="new","victory, scene and UI commands");
}

void gear_projection() {
    auto doc = roster("alpha",1);
    auto spec = Json::parse(doc.text);
    spec["gear"]["charm"] = {{"attack",5},{"defense",-2},{"speed",7},{"skills",{"wind","burn"}}};
    doc.text = spec.dump();
    Party p;
    p.load({doc,roster("beta",1)});
    p.equip("beta:role0","amulet","alpha:charm");
    auto lineup = p.battle();
    const auto& guest = lineup.back();
    check(guest.attack==17 && guest.defense==6 && guest.speed==18 && guest.skills.size()==3,
          "cross-owner gear contributes stats and unique skills");
    lineup.back().hp = 44;
    p.settle(lineup);
    check(p.find("beta:role0")->attack==17,"settlement must not accumulate gear bonuses");
    p.equip("beta:role0","amulet","");
    const auto restored = p.scene().back();
    check(restored.attack==12 && restored.defense==8 && restored.speed==11 && restored.hp==44 &&
          restored.skills.size()==2,"unequip removes only equipment effects");
}

void verified() {
    const auto doc = scripted();
    Package package;
    auto& m = package.manifest;
    m = {{"id","alpha"},{"version","1.0.0"},{"role","base"},{"hostApi","^1.0.0"},
         {"entry","src/main.ts"},{"digest",sha256(doc.text)},{"resources",{{doc.key,"content/party.json"}}}};
    m["provides"]["party.actions"] = {{"version","1.0.0"},{"multi",true},{"methods",{"choose","change","deny"}}};
    m["provides"]["ui.actions"] = {{"version","1.0.0"},{"multi",true},{"methods",{"button"}}};
    package.files["content/party.json"] = doc.text;
    package.verified_signer = doc.author;
    Library library{{"alpha",package}};
    auto lock = resolve(catalog(library), {{"base","alpha"},{"enabled",Json::array()}});
    check(LoadParty(lock,library).scene().size()==1,"locked loader does not invoke scripts during preview");
    auto invalid = lock;
    invalid["packages"]["alpha"]["digest"]="stale";
    rejects([&]{LoadParty(invalid,library);},"stale digest");
    invalid = lock;
    invalid["providers"]["party.actions"]=Json::array();
    rejects([&]{LoadParty(invalid,library);},"inactive service");
    library.at("alpha").verified_signer.clear();
    rejects([&]{LoadParty(lock,library);},"unsigned resource");
}

PartyContent shop(){
    auto source=roster("alpha",3);
    auto doc=Json::parse(source.text);
    doc["persist"]=1;
    doc["members"]={"role0","role1"};
    doc["gear"]["bow"]={{"attack",8},{"skills",{"pierce"}}};
    doc["market"]=Json::parse(R"([
      {"id":"cure","kind":"restore","hp":17,"name":"Cure","price":8,"stock":2,"storyMin":10,
       "storyMax":30,"schedule":[{"from":20,"stock":4,"price":7}]},
      {"id":"bow","kind":"gear","slot":"weapon","item":"bow","name":"Bow","price":10,"stock":1},
      {"id":"scroll","kind":"skill","skill":"sun","name":"Scroll","price":5,"stock":2},
      {"id":"hero","kind":"recruit","character":"role2","name":"Hero","price":20,"stock":1}])");
    source.text=doc.dump();
    return source;
}

void market_and_save(){
    auto source=shop(),other=roster("beta",1);
    auto b=Json::parse(other.text);b["persist"]=1;other.text=b.dump();
    Party p;
    p.load({other,source});
    auto request=[&](Json cmd,int story=10,int balance=100){
        return p.transact("alpha",cmd.dump(),story,balance);
    };
    auto buy=[](const char* sku,int price,const char* ticket){
        return Json{{"op","buy"},{"sku",sku},{"ticket",ticket},{"price",price}};
    };
    const auto initial=p.describe();
    rejects([&]{request(buy("hero",20,"h"),10,19);},"insufficient balance");
    rejects([&]{request(buy("hero",19,"h"));},"forged price");
    rejects([&]{request(buy("cure",8,"c"),9);},"before market opens");
    rejects([&]{request({{"op","join"},{"id","role2"}});},"bypassed recruitment");
    rejects([&]{request({{"op","leave"},{"id","beta:role0"}});},"foreign roster");
    check(p.describe()==initial,"rejected transaction changed live state");
    check(request(buy("hero",20,"h")).amount==20,"recruit charge");
    check(request(buy("hero",20,"h"),0,0).repeated,"replay charged twice");
    rejects([&]{request(buy("hero",20,"another"));},"oversold recruit");
    rejects([&]{request(buy("scroll",5,"h"));},"ticket collision");
    request({{"op","move"},{"id","role2"},{"position",0}});
    request({{"op","leave"},{"id","role2"}});
    request({{"op","join"},{"id","role2"}});
    request({{"op","move"},{"id","role2"},{"position",0}});
    request(buy("cure",8,"c"));
    rejects([&]{request(buy("cure",8,"d"),20);},"stale quote");
    request(buy("cure",7,"d"),20);
    rejects([&]{request({{"op","use"},{"sku","cure"},{"id","role2"}});},"wasted item");
    auto snap=p.battle();snap.front().hp=60;snap.front().mp=2;p.settle(snap);
    request({{"op","use"},{"id","role2"},{"sku","cure"}});
    request(buy("bow",10,"b"));request(buy("scroll",5,"s"));
    request({{"op","equip"},{"id","role2"},{"sku","bow"}});
    request({{"op","use"},{"id","role2"},{"sku","scroll"}});
    rejects([&]{request({{"op","equip"},{"id","role1"},{"sku","bow"}});},"equipped twice");
    auto saved=p.record("alpha");
    auto second=p.record("beta");
    check(p.charges("alpha").size()==5 && p.scene().front().hp==77,"payment and vital accounting");
    auto offers=Json::parse(p.catalog(20)).at("offers");
    check(offers[0]["owned"]==0 && offers[1]["owned"]==1 && offers[1]["price"]==7 &&
          offers[1]["stock"]==2,"wrong dynamic stock, worn gear or item consumption");
    Party restored;
    restored.load({source,other});
    restored.restore("beta",second);restored.restore("alpha",saved);
    check(restored.record("alpha")==saved && restored.record("beta")==second,"order or receipt drift");
    auto c=restored.scene().front();
    check(c.id=="alpha:role2" && c.attack==20 && c.hp==77 && c.mp==2 &&
        c.skills.back()=="pierce" && c.skills[c.skills.size()-2]=="sun","equipment or skill drift");
    check(restored.transact("alpha",buy("hero",20,"h").dump(),20,0).repeated,"post-restart duplicate");
    restored.transact("alpha",R"({"op":"unequip","slot":"weapon","id":"role2"})",20,0);
    check(restored.scene().front().skills.back()=="sun" && restored.scene().front().attack==12,
          "borrowed gear skill became permanent");
    auto corrupt=Json::parse(saved);
    corrupt["receipts"].erase("b");
    auto before=restored.describe();
    rejects([&]{restored.restore("alpha",corrupt.dump());},"item without receipt");
    check(before==restored.describe(),"failed hydrate mutated state");
    auto rotated=source;rotated.author=std::string(64,'c');
    Party stranger;stranger.load({rotated});
    rejects([&]{stranger.restore("alpha",saved);},"author rotation");
    restored.suspend("alpha");
    check(restored.scene().size()==1 && restored.scene()[0].owner=="beta","unmount leaked members");

    // The same private owner coexists with unrelated opaque namespaces.
    namespace r=pal4::portable::records;
    pal4::portable::SaveLayers layers;
    auto binding=party_records::bindings(p);
    auto raw=std::as_bytes(std::span(saved));
    auto put=[&](auto& candidate){r::Put(candidate,binding,party_records::key,
        {"alpha",source.author,"party.1",1,{}, {raw.begin(),raw.end()}});};
    rejects([&]{r::Commit(layers,put,[](auto&){throw std::runtime_error("full disk");});},"publication failure");
    check(layers.layers.empty(),"orphaned roster after publication failure");
    auto opaqueBinding=binding;
    opaqueBinding.at("alpha").compatible=[](std::string_view name){return name=="journal.1";};
    const r::Key journal{"journal","adventure"};
    r::Put(layers,opaqueBinding,journal,{"alpha",source.author,"journal.1",1,{}, {std::byte{42}}});
    const auto lastGood=layers;
    rejects([&]{r::Commit(layers,put,[](auto&){throw std::runtime_error("full disk");});},"rollback over existing records");
    check(layers==lastGood,"partial party commit overwrote neighboring records");
    r::Commit(layers,put,[](auto&){});
    auto original=std::as_bytes(std::span("original"));
    auto archive=pal4::portable::EncodeLayerArchive(pal4::portable::AdvanceSaveLayers(layers,"party-test"),original);
    auto decoded=pal4::portable::DecodeLayerArchive(archive);
    auto mounted=r::Mount(decoded.state,binding,party_records::key);
    check(std::equal(original.begin(),original.end(),decoded.base.begin(),decoded.base.end()) &&
          mounted.active.at("alpha").payload.size()==raw.size(),"base archive or layer changed");
    const auto restoredJournal=r::Mount(decoded.state,opaqueBinding,journal);
    check(restoredJournal.active.at("alpha").payload==r::Open(lastGood.layers.at(0)).at(journal).payload,"journal corrupted");
    binding.at("alpha").author=rotated.author;
    check(r::Mount(decoded.state,binding,party_records::key).suspended.contains("alpha"),"signer mismatch accepted");
}

void private_content(){
    auto smith=roster("smith",1),ore=roster("ore",0);
    ore.author=std::string(64,'b');
    ore.text=R"({"schema":1,"persist":1,"content":{"items":[
        {"id":"ore","name":"Ore","kind":"material","shared":true,"price":5,"stock":12,"sell":3}
    ]}})";
    auto doc=Json::parse(smith.text);
    doc["persist"]=1;
    doc["gear"]["copper"]={{"attack",20},{"defense",7},{"speed",6}};
    doc["content"]=Json::parse(R"({
        "imports":[{"id":"raw","from":"ore:ore","author":"key"}],
        "items":[{"id":"sword","name":"Copper","kind":"gear","slot":"weapon","item":"copper","sell":9},
                 {"id":"fire","name":"Fire","kind":"battle","hp":25,"attack":50,"sell":4}],
        "recipes":[{"id":"forge","name":"Forge","inputs":{"smith:raw":3},"outputs":{"sword":1,"fire":1}}]
    })");
    doc["content"]["imports"][0]["author"]=ore.author;
    smith.text=doc.dump();
    Party p;
    rejects([&]{p.load({smith});},"missing supplier");
    auto stranger=ore;stranger.author=std::string(64,'c');
    rejects([&]{p.load({smith,stranger});},"unverified supplier");
    p.load({smith,ore});
    check(p.hasItem("smith","smith:raw") && !p.hasItem("smith","ore:ore"),"import escaped supplier");
    auto request=[&](std::string_view text){return p.transact("smith",text,100,100);};
    const auto forge=R"({"op":"craft","recipe":"forge","ticket":"first"})";
    rejects([&]{request(forge);},"forged without stock");
    rejects([&]{request(R"({"op":"buy","sku":"fire","price":1})");},"bought craft-only item");
    check(p.grant("smith","trial.1",{{"smith:raw",2}}),"earned materials");
    check(!p.grant("smith","trial.1",{{"raw",2}}),"repeated grant");
    rejects([&]{p.grant("smith","trial.1",{{"raw",3}});},"changed grant");
    check(request(R"({"op":"buy","sku":"raw","price":5,"quantity":2})").amount==10,"bad quote");
    check(!request(forge).repeated && request(forge).repeated,"duplicate craft");
    rejects([&]{request(R"({"op":"sell","sku":"raw","price":4})");},"sale price substitution");
    check(request(R"({"op":"sell","sku":"raw","price":3})").amount==-3,"sale is not a credit");
    rejects([&]{request(R"({"op":"sell","sku":"raw","price":3})");},"sold consumed ingredients");
    request(R"({"op":"equip","sku":"sword","id":"player:1001"})");
    rejects([&]{request(R"({"op":"sell","sku":"sword","price":9})");},"sold equipped gear");
    check(p.equipment(1001).project(3,10)==30 && p.equipment(1002).project(3,10)==10,"base projection");
    request(R"({"op":"prepare","sku":"fire","id":"player:1001"})");
    rejects([&]{request(R"({"op":"sell","sku":"fire","price":4})");},"sold reserved item");
    const auto checkpoint=p.record("smith");
    Party r;r.load({smith,ore});r.restore("smith",checkpoint);
    check(r.record("smith")==checkpoint && r.charges("smith").size()==2,"receipt mismatch");
    check(!r.grant("smith","trial.1",{{"raw",2}}),"duplicated reward after reload");
    auto& live=ActiveParty();
    live=r;
    std::vector<BattleUnit> units={{"player:1002","absent",false,10,50,0,0,20,20,20,{}}};
    std::ostringstream trace;
    ApplyBattleItems(units,trace);
    check(live.record("smith")==checkpoint,"spent a potion on a missing target");
    units.front().id="player:1001";
    ApplyBattleItems(units,trace);
    ApplyBattleItems(units,trace);
    check(units[0].hp==35 && units[0].attack==70 && live.prepared().empty(),"battle effect not once");
    const auto result=live.record("smith");
    live=r; // cancelled combat uses the pre-battle copy
    check(live.record("smith")==checkpoint && live.prepared().size()==1,"reservation rollback");
    live.restore("smith",result);
    check(live.prepared().empty() && live.equipment(1001).defense==7,"victory replay lost effects");
    auto bad=Json::parse(result);
    bad["content"]["grants"]=Json::object();
    rejects([&]{live.restore("smith",bad.dump());},"invalid inventory conservation");
    check(live.record("smith")==result,"failed import changed inventory");
    live.suspend("smith");
    check(!live.hasItem("smith","raw") && !live.equipment(1001).attack,"suspended effects");
    live.clear();
}

void invalid_documents() {
    Party p;
    auto a = roster("alpha",2);
    p.load({a});
    const auto before = p.describe();
    for (auto invalid : {"{}",R"({"schema":1,"schema":1})",R"({"schema":1,"members":["absent"]})",
                         R"({"schema":1,"slots":[0]})"}) {
        auto doc = a;
        doc.text = invalid;
        rejects([&]{p.load({doc});},"malformed document");
    }
    for (const auto& [key,value] : Json::object_t{{"id","beta:role0"},{"model","../x"},{"hp",-1},{"speed",0},
          {"skills",Json::array({"a","a"})},{"equipment",{{"hand","bad\\path"}}}}) {
        auto doc = a;
        auto spec = Json::parse(a.text);
        spec["characters"][0][key]=value;
        doc.text = spec.dump();
        rejects([&]{p.load({doc});},"invalid character");
    }
    auto duplicate = a;
    duplicate.key = "party/more";
    rejects([&]{p.load({a,duplicate});},"duplicate identity");
    check(p.describe()==before,"failed reload changed party");
}
} // namespace

int main() {
    try {
        dynamic_party();
        market_and_save();
        private_content();
        gear_projection();
        actions();
        verified();
        invalid_documents();
        std::cout << "party: signed selection boundary, seven roles, actions, settlement and reload passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
