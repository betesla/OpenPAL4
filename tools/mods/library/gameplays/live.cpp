// Link this small test to the normal original_database.cpp dependencies.
// No file writing or game startup. Reads only verified, already converted projects.
#include "core/mods/database_plan.h"
#include "core/inventory/branch_inventory.h"
#include "core/resources/database_apply.h"
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
using namespace pal4::portable;
using namespace pal4::mods::db;
namespace fs=std::filesystem;
Json load(const fs::path& path){
    std::ifstream stream(path,std::ios::binary);
    if(!stream)throw std::runtime_error("missing "+path.string());
    return Json::parse(stream);
}

void negative(){
    auto check=[](const char* input){
        try{
            Builder builder;builder.add("example",Json::parse(input),100);
            (void)builder.finish();
        }catch(const std::exception&){return;}
        throw std::runtime_error("missing rejection");
    };
    check(R"({"schema":1,"edits":[{"table":"Good","id":0,"set":{"OPEN_NUM":1}}]})");
    check(R"({"schema":2,"edits":[{"table":"Stunt","id":5500,"set":{"NAME":"a"}},{"table":"Stunt","layout":[5500,5500]}]})");
    check(R"({"schema":2,"edits":[{"table":"Stunt","id":5500,"set":{"NAME":"a"}},{"table":"Stunt","layout":[5501]}]})");
    check(R"({"schema":2,"edits":[{"table":"UpgradeData","id":1,"set":{"ID":2}}]})");
    check(R"({"schema":2,"edits":[{"table":"Good","id":0,"set":{"SHOP_ID":{"prefixBytes":1048577,"append":""}}}]})");
}

void test(const fs::path& data,const fs::path& projects,const Json& report){
    auto owner=report.at("id").get<std::string>();
    std::cerr<<"checking "<<owner<<std::endl;
    auto root=projects/owner;
    auto mod=load(root/"mod.json");
    require(mod.at("id")==owner && mod.at("version")==report.at("version"),"release");
    Builder builder;
    for(auto& [key,path]:mod.at("resources").items()){
        if(!key.starts_with("rules/database/"))continue; // separate signed VFS/stream payloads
        auto source=root/path.get<std::string>();
        builder.add(owner,load(source),static_cast<std::size_t>(fs::file_size(source)));
    }
    require(report.at("edits")==builder.count && report.at("bytes")==builder.bytes,"budget");
    MountDatabasePlan(std::make_shared<const DatabasePlan>(builder.finish()));
    auto db=ReadOriginalDatabasePackage(data);
    const auto moves=databaseProjection.categories;
    InventorySaveState temporary;
    for(const auto& [id,move]:moves) {
        require(db.properties.at(id).category==move.second && move.first!=move.second,"item category plan");
        temporary.records.push_back({id,move.first,temporary.next_sequence++,9u});
    }
    ProjectInventoryCategories(temporary,moves);
    for(const auto& record:temporary.records)
        require(record.category==db.properties.at(record.id).category && record.count==9u,"private import");
    std::cerr<<"category changes "<<moves.size()<<std::endl;
    auto gameplay=ReadGameplayDatabasePackage(data);
    auto experience=MonsterExperienceDeltas();
    require(experience.empty() && OriginalMonsterExperience().empty(),"branch experience double counted");
    auto shop=ReadOriginalShopDatabasePackage(data);
    require(MonsterExperienceDeltas()==experience,"shop changed experience attribution");
    for(auto& [name,meta]:report.at("tables").items()){
        if(name=="Introduction" || name=="GameString")continue;
        auto& a=(name=="Good" || name=="ShopProperty")?shop.at(name):database_detail::lookup(db,name);
        require(meta.at("rows")==a.rows.size(),name+" size");
        if(name!="Good" && name!="ShopProperty")require(a.rows==database_detail::lookup(gameplay,name).rows,name+" full/gameplay mismatch");
        if(databasePlan->layouts.contains(name)){
            const auto& ids=databasePlan->layouts.at(name);
            for(std::size_t i=0;i<ids.size();++i)
                require(std::get<std::uint32_t>(a.rows.at(i).at(0))==ids[i],"layout mismatch");
        }
        if(name=="DropProperty")continue;
        std::map<std::uint32_t,std::size_t> index;
        for(std::size_t i=0;i<a.rows.size();++i)
            require(index.emplace(name=="ShopProperty"?static_cast<std::uint32_t>(std::stoul(std::get<std::string>(a.rows[i][0]).substr(4))):std::get<std::uint32_t>(a.rows[i][0]),i).second,"duplicate ID");
        std::map<std::string,std::size_t> cols;
        for(std::size_t i=0;i<a.fields.size();++i)cols.emplace(a.fields[i].name,i);
        for(auto& edit:databasePlan->tables.at(name)){
            auto& row=a.rows.at(index.at(edit.id));
            for(auto& [field,value]:edit.writes){
                if(!edit.prefixBytes.contains(field))require(row.at(cols.at(field))==value,"field "+name+"."+field);
                else require(std::get<std::string>(row.at(cols.at(field))).ends_with(std::get<std::string>(value)),"delta");
            }
            if(name=="Property")require(db.properties.at(edit.id).name==std::get<std::string>(row.at(cols.at("PA_NAME"))),"item catalog");
        }
        if(name=="Monster"){
            for(auto key:{"CA_MAX_HP","CA_EXPERIENCE"})
                require(report.at("monster2501").at(key)==std::get<std::uint32_t>(a.rows.at(index.at(2501)).at(cols.at(key))),key);
        }
    }
    MountDatabasePlan({});
    require(databaseProjection.categories.empty(),"item projection after unmount");
}
}
int main(int argc,char** argv){
    try{
        require(argc==3 || argc==4,"expected gamedata, conversion output and optional expected rule count");
        negative();
        const auto root=fs::path(argv[2]);
        auto report=load(root/"sources.json");
        auto& entries=report.at("entries");
        const auto count=argc==4?std::stoul(argv[3]):entries.size()==9?8u:22u;
        require(count>0 && count<=entries.size(),"expected enough converted rule packages");
        unsigned tested{};
        for(auto& r:entries){
            if(!r.contains("monster2501") && !r.contains("tables"))continue;
            test(argv[1],root/"projects",r);
            ++tested;
        }
        require(tested==count,"wrong database test count");
        std::cout<<tested<<" original CPK database suites passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
