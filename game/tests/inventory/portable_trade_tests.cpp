#include "core/inventory/portable_trade.h"
#include "core/inventory/equipment_inventory.h"
#include "core/characters/player_equipment.h"
#include "core/characters/original_player_data.h"
#include "core/resources/original_database.h"
#include <iostream>
#include <algorithm>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool x){if(!x)throw std::runtime_error("shop020 contract failed");}
int main(int argc,char** argv)try{
 if(argc!=2)throw std::invalid_argument("usage: portable_trade_tests <original gamedata>");
 auto database=ReadOriginalDatabasePackage(argv[1]);auto shops=ReadOriginalShopDatabasePackage(argv[1]);
 auto player_data=ReadOriginalPlayerData(database);ScriptGlobals globals{};globals[0]=20600;
 auto catalog020=ReadTradeCatalog(shops.at("ShopProperty"),shops.at("Good"),player_data.equipment,database.property_table,globals,"shop020");
 const auto& products=catalog020.goods;
 Check(products.size()==3 && products[0].id==3501 && products[0].price==300 && products[1].id==3502 && products[1].price==750 && products[2].id==3503 && products[2].price==1350);
 Inventory inventory(database.properties);inventory.AdjustMoney(680);PlayerRoster roster;PlayerEquipment players(roster,player_data.equipment);TradeOwner trade;ScriptToken token{1,2};
 trade.Open(token,"shop020",inventory,players.Stock(),players,std::move(catalog020),{});Check(trade.View().visible && !trade.TakeCompletion());
 Check(trade.SelectCategory(0,true) && trade.SelectRow(1) && trade.RequestConfirm() && trade.Confirm(true));
 Check(inventory.Money()==680 && players.Instances().empty() && trade.View().prompt==45);Check(trade.DismissResult());
 Check(trade.SelectRow(0) && trade.RequestConfirm() && trade.Confirm(true));Check(inventory.Money()==380 && players.Instances().size()==1 && trade.View().prompt==0x108);Check(trade.DismissResult());
 Check(trade.Cancel() && trade.View().visible && !trade.View().list_visible);Check(trade.Cancel() && !trade.View().visible);Check(trade.TakeCompletion()==token);
 auto catalog010=ReadTradeCatalog(shops.at("ShopProperty"),shops.at("Good"),player_data.equipment,database.property_table,globals,"shop010");
 Check(std::count_if(catalog010.goods.begin(),catalog010.goods.end(),[](const auto& x){return x.category==0;})==7);
 Check(std::count_if(catalog010.goods.begin(),catalog010.goods.end(),[](const auto& x){return x.category==1;})==11);
 auto catalog031=ReadTradeCatalog(shops.at("ShopProperty"),shops.at("Good"),player_data.equipment,database.property_table,globals,"shop031");
 Check(catalog031.goods.size()==2 && catalog031.goods[0].id==3012 && catalog031.goods[0].price==15 && catalog031.goods[1].id==3018 && catalog031.goods[1].price==15);
 TradeOwner items;items.Open({3,4},"shop031",inventory,players.Stock(),players,std::move(catalog031),"Buiness_Q02_5003");
 Check(items.View().categories[1] && !items.View().categories[0] && items.View().quest_visible);
 Check(items.SelectCategory(1,true) && items.View().rows.size()==2 && items.SetQuantity(0,2) && items.SetQuantity(1,1) && items.View().total_price==45);
 Check(items.RequestConfirm() && items.Confirm(true) && inventory.Count(3012)==2 && inventory.Count(3018)==1 && inventory.Money()==335 && items.View().prompt==0x108);
 Check(items.DismissResult() && items.Cancel() && items.SelectCategory(1,false));
 const auto sold=std::find_if(items.View().rows.begin(),items.View().rows.end(),[](const auto& row){return row.id==3012;});
 Check(sold!=items.View().rows.end());const auto sellIndex=static_cast<std::size_t>(sold-items.View().rows.begin());
 Check(items.SetQuantity(sellIndex,2) && items.View().total_price==6 && items.RequestConfirm() && items.Confirm(true));
 Check(inventory.Count(3012)==0 && inventory.Money()==341 && items.DismissResult() && items.Cancel());
 Check(items.RequestQuest() && !items.View().visible && items.TakeQuestRequest()==std::optional<std::string>{"Buiness_Q02_5003"});
 Check(items.TakeCompletion()==ScriptToken{3,4});
 std::cout<<"original shop020/010/031 catalog, equipment, batch item trade and wait verified\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
