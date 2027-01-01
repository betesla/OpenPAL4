#include "core/mods/database_plan.h"
#include "core/inventory/branch_inventory.h"
#include "core/resources/database_apply.h"
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace pal4::portable;
using namespace pal4::mods::db;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void add(Builder& b,const char* package,std::string_view edits){
    b.add(package,Json{{"schema",1},{"edits",Json::parse(edits)}},edits.size());
}
template<class Function> void reject(Function f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("expected rejection");
}
DatabasePlan edits(){
    Builder b;
    add(b,"demo.health",R"([
      {"table":"Monster","id":2501,"set":{"CA_MAX_HP":42}},
      {"table":"Monster","id":2798,"clone":2501,"name":"clone","set":{"MA_NAME":"Clone"}}])");
    add(b,"demo.xp",R"([{"table":"Monster","id":2501,"set":{"CA_EXPERIENCE":20}}])");
    return b.finish();
}
void category_projection(){
    InventorySaveState items;
    items.records={{101,2,8,10},{201,1,13,2},{301,0,15,3},{401,4,27,7}};
    items.recent={8,13};items.featured[2]=8;items.featured[1]=13;items.featured[0]=15;
    const std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>> moves{
        {101,{2,1}},{301,{0,2}},{401,{2,3}}};
    const auto stock=items;
    ProjectInventoryCategories(items,moves);
    check(items.records[0].category==1 && items.records[0].sequence==8 &&
          items.records[0].count==10 && items.recent==stock.recent,"preserve inventory");
    check(items.records[3].category==4 && stock.records[0].category==2,"strict source slot");
    check(items.featured[0]==0 && items.featured[1]==13 && items.featured[2]==15,"favourite projection");
    const auto once=items;
    ProjectInventoryCategories(items,moves);
    check(items.featured==once.featured && items.records[0].category==1,"idempotent cold reload");
}
void isolated(){
    OriginalDatabaseCatalogs base;
    auto& t=base.combat_tables["Monster"];
    t.fields={{"MONSTER_ID",1,{}},{"MA_NAME",2,{}},{"CA_MAX_HP",1,{}},{"CA_EXPERIENCE",1,{}}};
    t.rows.push_back({2501u,std::string("original"),30u,15u});
    auto result=ApplyDatabaseRules(base,edits());
    const auto& rows=result.combat_tables.at("Monster").rows;
    check(rows.size()==2 && std::get<std::uint32_t>(rows[0][2])==42 && std::get<std::uint32_t>(rows[0][3])==20,"merge");
    check(std::get<std::uint32_t>(rows[1][0])==2798 && std::get<std::uint32_t>(rows[1][2])==30 &&
          std::get<std::string>(rows[1][1])=="Clone","pristine clone");
    check(OriginalMonsterExperience().at(2501)==15 && MonsterExperienceDeltas().at("demo.xp").at(2501)==5 &&
          MonsterExperienceDeltas().at("demo.health").at(2798)==15,"attribution");
    check(t.rows.size()==1 && std::get<std::uint32_t>(t.rows[0][2])==30,"base must not change");
    t.fields[2].type=3;
    reject([&]{(void)ApplyDatabaseRules(base,edits());});
    check(MonsterExperienceDeltas().at("demo.xp").at(2501)==5,"failed decode changed metadata");
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Monster","id":2501,"set":{"CA_MAX_HP":4}}])");
        add(b,"demo.b",R"([{"table":"Monster","id":2501,"set":{"CA_MAX_HP":4}}])");});
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Monster","id":2501,"set":{"MONSTER_ID":32}}])");});
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Monster","id":2501,"set":{"MA_NAME":4}}])");});
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Monster","id":2501,"set":{"CA_MAX_HP":4294967297}}])");});
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Monster","id":2501,"clone":2500,"name":"bad","set":{}}])");});
    reject([]{Builder b;add(b,"demo.a",R"([{"table":"Prescription","id":8000,"set":{"P_MAT_1":{"$ref":"a:no"}}}])");(void)b.finish();});
    MountDatabasePlan({});
    check(OriginalMonsterExperience().empty(),"unmount");
}
DatabasePlan references(){
    Builder b;
    add(b,"demo.recipe",R"([{"table":"Prescription","id":8190,"name":"recipe","clone":8000,
        "set":{"P_MAT_1":{"$ref":"demo.item:material"}}}])");
    add(b,"demo.item",R"([{"table":"Property","id":3290,"name":"material","clone":3000,
        "set":{"PA_NAME":"Material"}}])");
    auto plan=b.finish();
    check(std::get<std::uint32_t>(plan.tables.at("Prescription").front().writes.at("P_MAT_1"))==3290,"forward reference");
    return plan;
}
#ifdef PAL4_DATABASE_ORIGINAL_TEST
void original(const char* path){
    auto plan=references();
    plan.tables.merge(edits().tables);
    MountDatabasePlan(std::make_shared<const DatabasePlan>(std::move(plan)));
    auto db=ReadGameplayDatabasePackage(path);
    check(db.properties.at(3290).name=="Material","original catalog not synchronized");
    check(std::get<std::uint32_t>(db.prescription_table.rows.back()[0])==8190,"original recipe");
    check(std::get<std::uint32_t>(db.combat_tables.at("Monster").rows.back()[0])==2798,"original monster");
    check(MonsterExperienceDeltas().at("demo.xp").at(2501)==5,"original XP baseline");
    MountDatabasePlan({});
    check(!ReadGameplayDatabasePackage(path).properties.contains(3290),"stock reload");
}
#endif
}
int main(int argc,char** argv){
    try{
        category_projection();isolated();(void)references();
#ifdef PAL4_DATABASE_ORIGINAL_TEST
        check(argc==2,"expected gamedata");original(argv[1]);
#else
        (void)argc;(void)argv;
#endif
        std::cout<<"database rules passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
