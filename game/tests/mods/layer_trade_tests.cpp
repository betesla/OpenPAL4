#include "core/inventory/layer_ledger.h"
#include "core/inventory/inventory.h"
#include "core/inventory/inventory_services.h"
#include "core/inventory/portable_trade.h"
#include "core/mods/field_services.h"
#include "core/characters/player_equipment.h"
#include "core/saves/layer_wallet.h"
#include "app/mods/scene_wallet.h"
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("expected rejection");}
void walletTest(const Inventory& base){
    const std::string id="demo.bundle",author="signer";
    const std::set<std::string> active{id,"offer:"+id};
    LayerRegistry bindings{{id,wallet_records::Bind(id,author)}};
    LayerLedger ledger;
    check(ledger.Commit(base,{id,"venue.1",{},"pal4.base","show",1},{-40,{}},active),"legacy debit");
    auto branch=AdvanceSaveLayers({},"original");
    branch.layers.push_back({id,author,"venue.1",1,{},ledger.ExportLayer(id)});
    const auto original=branch;
    const auto upgraded=records::Mount(branch,bindings,records::wallet);
    check(upgraded.needs_branch && upgraded.active.at(id).schema==2 && branch==original,"wallet migration wrote source");
    wallet_records::Import(ledger,id,upgraded.active.at(id).payload);
    auto damaged=original;
    damaged.layers.front().payload.pop_back();
    check(records::Mount(damaged,bindings,records::wallet).suspended.at(id)=="migration",
          "invalid legacy debit promoted");
    pal4::mods::venue::Wallet wallet;
    bool ioFailure=true;
    int writes{};
    std::vector<std::byte> recovery;
    const std::vector<std::byte> baseBytes{std::byte{7}};
    wallet.charge=[&](const auto& owner,const auto& op,int amount,bool confirm){
        wallet_records::Debit debit(ledger,owner,op,amount,wallet.ticket);
        if(debit.repeated(ledger))return true;
        if(!debit.payable(ledger,ledger.Project(base,active)))return false;
        if(!confirm)return true;
        auto next=ledger;
        if(!next.Commit(base,{owner,debit.receipt,{},"pal4.base",op,2},{-amount,{}},active))return false;
        records::Commit(branch,[&](SaveLayers& candidate){
            records::Put(candidate,bindings,records::wallet,
                {owner,author,"venue.1",2,{},wallet_records::Export(next,owner)});
            LayerRegistry story{{id,{author,1,{},{}}}};
            records::Put(candidate,story,records::nodes,{owner,author,"story-node:1",1,{},{std::byte{9}}});
            candidate=AdvanceSaveLayers(candidate,"paid");
        },[&](const SaveLayers& candidate){
            auto data=EncodeLayerArchive(candidate,baseBytes);
            if(ioFailure)throw std::runtime_error("interrupted before rename");
            recovery=std::move(data);
            ++writes;
        });
        ledger=std::move(next);
        return true;
    };
    check(wallet.reserve(id,"song",100,"event-1") && !wallet.reserve(id,"song",101,"event-1"),
          "mutated pending charge");
    wallet.release();
    check(!wallet.confirm() && branch==original && ledger.ReceiptCount(id)==1,"cancel charged");
    check(wallet.reserve(id,"song",100,"event-1"),"reserve before failure");
    reject([&]{wallet.confirm();});
    check(!wallet.held && branch==original && writes==0 && ledger.ReceiptCount(id)==1,"failed debit visible");
    ioFailure=false;
    check(wallet.reserve(id,"song",100,"event-1") && wallet.confirm() && !wallet.confirm(),"payment not single use");
    // Discard the live state after the durable write. Restore from only the
    // published bytes, retry the original event and then change its amount.
    branch=DecodeLayerArchive(recovery).state;
    ledger={};
    wallet_records::Import(ledger,id,records::Mount(branch,bindings,records::wallet).active.at(id).payload);
    check(wallet.reserve(id,"song",100,"event-1") && wallet.confirm() && writes==1 &&
          !wallet.reserve(id,"song",101,"event-1") && !wallet.reserve(id,"tip",100,"event-1") &&
          ledger.ReceiptCount(id)==2 && ledger.Project(base,active).money==860 &&
          records::Open(branch.layers.front()).at(records::nodes).payload.at(0)==std::byte{9},
          "cold recovery repeated debit or lost checkpoint");
    LayerLedger projection;
    check(projection.Commit(base,{id,"shop",{},"pal4.base","offer",1},{-60,{}},active),"offer projection");
    ledger.ImportAccount("offer:"+id,id,projection.ExportLayer(id));
    check(ledger.Project(base,active).money==800 && ledger.Project(base,{}).money==1000 &&
          ledger.ExportAccount("offer:"+id,id)==projection.ExportLayer(id) && base.Money()==1000,
          "same owner accounts overwrote one another");
    ledger={};
    wallet_records::Import(ledger,id,records::Mount(original,bindings,records::wallet).active.at(id).payload);
    check(ledger.Project(base,active).money==960,"rollback rejoined later debits");
}
}
int main(){
 try {
    PropertyCatalog catalog{{1,PropertyDefinition{1,0,"herb"}},{2,PropertyDefinition{2,0,"sword-token"}}};
    Inventory base(catalog);base.AdjustMoney(1000);base.Add(1,3);
    walletTest(base);
    LayerLedger ledger;
    const std::set<std::string> active{"mod.a","mod.b"};
    LayerContext buy{"mod.a","purchase-1",{},"pal4.base","shop",7};
    LayerDelta purchase{-200,{{2,1}}};
    check(ledger.Commit(base,buy,purchase,active),"purchase not committed");
    check(!ledger.Commit(base,buy,purchase,active),"duplicate transaction accepted");
    auto view=ledger.Project(base,active);
    check(base.Money()==1000 && base.Count(2)==0 && view.money==800 && view.items.at(2)==1,"purchase escaped layer");
    reject([&]{ledger.Commit(base,buy,LayerDelta{-201,{{2,1}}},active);});
    const auto bytes=ledger.ExportLayer("mod.a");LayerLedger restored;restored.ImportLayer("mod.a",bytes);
    check(restored.ExportLayer("mod.a")==bytes,"binary round trip failed");
    auto damaged=bytes;damaged.pop_back();reject([&]{restored.ImportLayer("mod.a",damaged);});
    check(restored.ExportLayer("mod.a")==bytes,"bad import modified state");
    check(restored.Project(base,{}).money==1000,"disabled layer changed base");
    restored.Unmount("mod.a");
    check(restored.ReceiptCount("mod.a")==0 && restored.Project(base,active).money==1000,"unmounted charge survived");
    restored.ImportLayer("mod.a",bytes);
    check(restored.Project(base,active).money==800 && restored.Project(base,active).items.at(2)==1 &&
          restored.ExportLayer("mod.a")==bytes && base.Money()==1000 && base.Count(2)==0,
          "remount duplicated receipt or mutated base");
    LayerContext crafting{"mod.a","craft-1",{"mod.b"},"pal4.base","craft",7};
    check(ledger.Commit(base,crafting,LayerDelta{-20,{{1,-2},{2,1}}},active),"craft delta failed");
    auto missing=ledger.Project(base,{"mod.a"});
    check(missing.suspended.contains("mod.a") && missing.money==1000 && missing.items.at(1)==3,"missing dependency did not suspend group");
    base.AdjustMoney(-900);
    check(ledger.Project(base,active).suspended.contains("mod.a"),"insufficient reactivation not suspended");
    base.AdjustMoney(900);
    // Same transaction API supports consuming, drops and quest grants. Each
    // call is one host-owned action; caller must batch all effects together.
    LayerContext consumption{"mod.b","consume-1",{},"pal4.base","consume",7};
    check(ledger.Commit(base,consumption,LayerDelta{0,{{1,-1}}},active),"consumption failed");
    LayerContext reward{"mod.b","quest-1",{},"pal4.base","quest",7};
    check(ledger.Commit(base,reward,LayerDelta{25,{{1,1}}},active),"quest reward failed");
    check(!ledger.Commit(base,reward,LayerDelta{25,{{1,1}}},active),"reward repeated");
    unsigned hints=0,sounds=0;std::string operationId="script-grant";
    LayerLedger scriptLedger;
    InventoryServices services(base,catalog,[](std::uint32_t){return std::optional<std::string>{"%s %d"};},
        [&](std::string_view,float,float,float){++hints;},[&](std::string_view,std::uint32_t){++sounds;});
    services.BindLayers(&scriptLedger,[&]{return LayerContext{"mod.script",operationId,{},"pal4.base","script",7};},
                        []{return std::set<std::string>{"mod.script"};});
    services.Add(1,2,true);services.Add(1,2,true);
    check(base.Count(1)==3 && scriptLedger.Project(base,{"mod.script"}).items.at(1)==5 && hints==1 && sounds==1,
          "script grant escaped layer or repeated notification");
    operationId="script-consume";services.Remove(1,1,true);services.Remove(1,1,true);
    check(base.Count(1)==3 && scriptLedger.Project(base,{"mod.script"}).items.at(1)==4 && hints==2 && sounds==2,
          "script consume escaped layer or repeated notification");
    // Machine combines two materials into one object via the same host-owned
    // service entry; failure must not consume either side or modify base.
    operationId="machine-combine";
    check(services.ApplyLayerAction(LayerDelta{0,{{1,-2},{2,1}}}),"machine combination failed");
    check(!services.ApplyLayerAction(LayerDelta{0,{{1,-2},{2,1}}}),"machine combination repeated");
    auto machine=scriptLedger.Project(base,{"mod.script"});
    check(base.Count(1)==3 && base.Count(2)==0 && machine.items.at(1)==2 && machine.items.at(2)==1,
          "machine combination was not atomic or isolated");
    operationId="machine-fail";
    reject([&]{services.ApplyLayerAction(LayerDelta{0,{{1,-99},{2,1}}});});
    check(scriptLedger.Project(base,{"mod.script"}).items.at(2)==1,"failed combination leaked output");
    // Actual portable shop entry, not a simulation of its transaction loop.
    PlayerRoster roster;EquipmentCatalog equipment;PlayerEquipment players(roster,equipment);
    {
        using namespace pal4::mods::field;
        Catalog catalogRules;
        Page page{"items",Stock::Table,1,false,{{{1,2},10600,38,1,{}}}};
        ScriptGlobals globals{};
        const auto offers=[&](bool full){return catalogRules.select(page,full,[&](unsigned n){return globals[n];},{{1,2},{1,3}});};
        globals[0]=10599;globals[38]=1;
        check(offers(false).empty() && offers(true).size()==1,"main gate or bypass");
        globals[0]=10600;globals[38]=0;
        check(offers(false).empty(),"branch gate");
        globals[38]=1;
        check(offers(false)==std::vector<unsigned>{2},"boundary unlock");
        page.source=Stock::Additions;catalogRules.automatic=true;
        catalogRules.additions[{1,2}]={{1,2},12000,0,0,"other"};
        check(offers(true)==std::vector<unsigned>{3},"missing dependency escaped through automatic stock");
        catalogRules.active.insert("other");
        check(offers(true).size()==2 && offers(false).size()==1,"manual locked goods escaped auto filter");
        // Same selection policy before pagination: never expose a gated explicit
        // entry through automatic discovery, and never drop the final partial batch.
        std::set<pal4::mods::field::Key> many;
        for(unsigned id=2;id<=259;++id)many.emplace(1,id);
        const auto visible=catalogRules.select(page,false,[&](unsigned n){return globals[n];},many);
        check(visible.size()==257 && visible.front()==3,"unexpected batch filter");
        pal4::mods::field::OfferBatch batch;
        auto slice=visible;
        batch.slice(slice,128,0);
        check(batch.count==3 && batch.adjacent(false)==2 && batch.adjacent(true)==1 &&
              slice.size()==128 && slice.front()==3 && slice.back()==130,"first batch");
        slice=visible;batch.slice(slice,128,1);
        check(slice.front()==131 && slice.back()==258 && batch.index==1,"next batch");
        slice=visible;batch.slice(slice,128,2);
        check(slice==std::vector<unsigned>{259} && batch.adjacent(true)==0,"last batch");
        batch.slice(slice,128,9);check(batch.count==1 && batch.index==0,"refresh shrunk stock");
        TradeOwner detached;
        Inventory branch(catalog);
        // A real inventory gets its prescription categories at GameDB load.
        // Keep the negative restore check rather than relaxing the save reader.
        reject([&]{Inventory invalid(catalog);invalid.RestoreSaveState(branch.CaptureSaveState());});
        branch.InitializeGameDataCategories({{{1,2},{},{}}});
        branch.AdjustMoney(300);
        TradeCatalog list;list.goods.push_back(TradeProduct{2,1,200,"token",true,0});list.properties=list.goods;
        check(detached.OpenCatalog("field",branch,players,list,1,true),"field open");
        check(!detached.OpenCatalog("field",branch,players,list,1,true),"field reentered");
        check(detached.SetQuantity(0,1) && detached.RequestConfirm() && detached.Confirm(false) &&
              branch.Money()==300 && !branch.Count(2),"cancel changed branch");
        check(detached.RequestConfirm() && detached.Confirm(true) && branch.Count(2)==1 && branch.Money()==100,
              "purchase failed");
        const auto committed=branch.CaptureSaveState();
        Inventory loaded(catalog);loaded.RestoreSaveState(committed);
        check(loaded.Money()==100 && loaded.Count(2)==1 && loaded.HasPrescription(0,1) &&
              loaded.HasPrescription(0,2) && base.Money()==1000 && !base.Count(2),
              "remounted stock contaminated original or lost purchase");
        check(detached.DismissResult() && detached.SetQuantity(0,1) && detached.RequestConfirm() &&
              detached.Confirm(true) && branch.Money()==100 && branch.Count(2)==1,"overdraft");
        check(detached.Close() && !detached.TakeCompletion(),"detached shop completed a script");
        check(detached.OpenCatalog("field",branch,players,list,1,false) && detached.SetQuantity(0,1) &&
              detached.RequestConfirm() && detached.Confirm(true) && !branch.Count(2) && branch.Money()>100 &&
              base.Money()==1000 && !base.Count(2),"field sale or isolation");
        detached.Reset();
        check(!detached.OpenCatalog("field",branch,players,{},1,true) && !detached.View().visible,
              "empty list leaked owner");
    }
    TradeOwner shop;LayerLedger shopLedger;std::uint64_t operation=1;
    shop.BindLayers(&shopLedger,[&]{return LayerContext{"mod.shop","shop-"+std::to_string(operation),{},"pal4.base","buy",1};},
                    []{return std::set<std::string>{"mod.shop"};});
    TradeCatalog goods;goods.goods.push_back(TradeProduct{2,1,200,"token",true,0});
    shop.Open({1,1},"shop",base,players.Stock(),players,std::move(goods),"");
    check(shop.SelectCategory(1,true) && shop.SetQuantity(0,1) && shop.RequestConfirm() && shop.Confirm(true),"shop purchase failed");
    check(base.Money()==1000 && base.Count(2)==0 && shopLedger.Project(base,{"mod.shop"}).items.at(2)==1,"shop wrote base");
    std::cout<<"layer trade, identity, replay, missing dependencies and real shop passed\n";
    return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
