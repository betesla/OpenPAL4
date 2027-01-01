#pragma once
#include "core/mods/field_services.h"
#include "core/resources/game_path.h"
#include "core/resources/gameplay_database.h"
#include "core/resources/original_database.h"
#include "core/resources/package.h"
#include "core/session/game_session.h"
#include <fstream>
#include <stdexcept>

namespace pal4::sdl_game {
namespace fielddb {
using namespace portable;
using mods::field::Key;

inline std::size_t Column(const OriginalTable& table,std::string_view name){
    auto it=std::find_if(table.fields.begin(),table.fields.end(),[&](auto& f){return f.name==name;});
    if(it==table.fields.end())throw std::runtime_error("field catalog missing column: "+std::string(name));
    return std::size_t(it-table.fields.begin());
}
inline auto Tables(const OriginalDatabaseCatalogs& db){
    return std::array<const OriginalTable*,3>{&db.player_tables.at("Equip"),&db.property_table,&db.prescription_table};
}
inline auto Ids(const OriginalDatabaseCatalogs& db,bool supplemental){
    const auto tabs=Tables(db);
    constexpr std::array<std::string_view,3> prices{"EA_PRICE","PA_PRICE","PRA_PRICE"};
    constexpr std::array<unsigned,3> limits{7,4,3};
    std::set<Key> valid;
    for(unsigned g=0;g<3;++g){
        const auto& table=*tabs[g];
        const auto id=Column(table,"ID"),price=Column(table,prices[g]),type=Column(table,"TYPE");
        for(const auto& row:table.rows){
            const auto value=[&](auto n){return std::get<std::uint32_t>(row.at(n));};
            if(!value(id) || value(type)>=limits[g] || value(price)>0x7fffffffu)continue;
            if(supplemental && !value(price))continue;
            valid.emplace(g,value(id));
        }
    }
    return valid;
}
inline std::set<Key> Discover(const ChapterHost& h,const std::set<Key>& eligible){
    // Read only the physical baseline here; gameplay definitions, prices and
    // ownership below always use the signed, mounted database.
    std::ifstream input(ResolveOriginalPath(std::filesystem::path(h.game_data)/"database.cpk"),std::ios::binary);
    if(!input)return {};
    PackageReader archive(input);
    const auto bytes=archive.ReadPhysicalIfPresent("Pal4db.db");
    if(!bytes)return {};
    auto found=eligible;
    const auto physical=ReadGameplayDatabase(*bytes);
    const auto db=Tables(physical);
    for(unsigned i=0;i<3;++i){
        auto id=Column(*db[i],"ID");
        for(auto& row:db[i]->rows)found.erase({i,std::get<std::uint32_t>(row.at(id))});
    }
    // Compare physical stock to physical shops. The similarly named
    // ReadOriginalShopDatabasePackage applies the live Good overlay.
    auto merchants=[&]{
        if(!mods::field::current.catalog.physicalShopBaseline)return ReadOriginalShopDatabasePackage(h.game_data);
        const auto shop=archive.ReadPhysicalIfPresent("shopdb.db");
        if(!shop)throw std::runtime_error("physical shopdb.db unavailable");
        return ReadOriginalShopDatabase(*shop);
    }();
    const auto& sold=merchants.at("Good");
    auto group=Column(sold,"GOODS_TYPE"),id=Column(sold,"GOODS_ID");
    for(auto& row:sold.rows)found.erase({std::get<std::uint32_t>(row.at(group)),std::get<std::uint32_t>(row.at(id))});
    return found;
}
inline bool OpenBatch(ChapterHost& h,const mods::field::Page& page,bool full,
                      mods::field::OfferBatch& batch,std::size_t request) {
    using namespace mods::field;
    if(!h.player_equipment || h.trade.View().visible)return false;
    EnsureChapterInventory(h);
    if(!h.inventory)return false;
    const auto& c=current.catalog;
    const auto db=ReadGameplayDatabasePackage(h.game_data);
    const auto extra=page.source==Stock::Additions;
    const auto valid=Ids(db,extra);
    std::set<Key> discovered;
    if(extra && c.automatic){
        try{discovered=Discover(h,valid);}
        catch(const std::exception& e){h.trace<<"field catalog auto disabled: "<<e.what()<<std::endl;}
    }
    auto ids=c.select(page,full,[&](unsigned slot){return h.game_globals.at(slot);},discovered);
    const auto offered=ids.size();
    const auto validOffer=[&](unsigned id){
        return valid.contains({page.group,id}) && (page.group || h.equipment_catalog.definitions.contains(id)) &&
               (page.group!=1 || h.inventory->HasDefinition(id));
    };
    batch={};
    if(extra && c.batches()){
        std::erase_if(ids,[&](unsigned id){return !validOffer(id);});
        batch.slice(ids,c.extraLimit,request);
    }
    // Build the same two short-lived relation projections that the script
    // trade handler reads, without replacing any table or entering its stack.
    const std::string name="field/catalog";
    OriginalTable shops,goods;
    shops.fields={{"ID",0,{}},{"TYPE",0,{}}};
    shops.rows.push_back({name,1u});
    goods.fields={{"SHOP_ID",0,{}},{"GOODS_ID",0,{}},{"GOODS_TYPE",0,{}},{"OPEN_CONDITION",0,{}},{"OPEN_NUM",0,{}}};
    for(auto id:ids){
        if(extra && goods.rows.size()>=c.extraLimit)break;
        if(!validOffer(id))continue;
        goods.rows.push_back({name,id,page.group,0u,0u});
    }
    ScriptGlobals satisfied{};
    auto catalog=ReadTradeCatalog(shops,goods,h.equipment_catalog,db.property_table,satisfied,name,&db.prescription_table);
    h.trace<<"field catalog category="<<page.group<<" source="<<int(page.source)<<" full="<<full
           <<" offered="<<offered<<" resolved="<<catalog.goods.size();
    if(batch.count>1)h.trace<<" batch="<<batch.index+1<<"/"<<batch.count;
    h.trace<<std::endl;
    return h.trade.OpenCatalog(name,*h.inventory,*h.player_equipment,std::move(catalog),page.group,page.source!=Stock::Sale);
}
inline bool Open(ChapterHost& h,const mods::field::Page& page,bool full) {
    mods::field::OfferBatch first;
    return OpenBatch(h,page,full,first,0);
}
} // namespace fielddb
} // namespace pal4::sdl_game
