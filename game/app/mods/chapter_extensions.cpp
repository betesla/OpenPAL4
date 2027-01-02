#include "ui/game/ui_i18n.h"
#include "chapter_extensions.h"
#include "dynamic_world.h"
#include "core/mods/formation_contract.h"
#include "core/combat/guest_source.h"
#include "core/mods/party.h"
#include "party_bridge.h"
#include "scene_wallet.h"
#include "mod_runtime.h"
#include "p0_bridge.h"
#include "dev_provider.h"
#include "content_provider.h"
#include "story_rules.h"
#include "story_actions.h"
#include "economy_rules.h"
#include "core/inventory/layer_ledger.h"
#include "core/combat/physical_provider.h"
#include "core/saves/layer_namespaces.h"
#include "core/saves/layer_wallet.h"
#include "core/saves/game_save_snapshot.h"
#include "core/saves/layer_story_binding.h"
#include "core/saves/save_thumbnail_png.h"
#include "core/scripting/layer_story.h"
#include "core/session/game_session.h"
#include "core/session/save.h"
#include "party_session.h"
#include "reward_session.h"
#include "ui/rmlui/views/mod_settings_bridge.h"
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <iostream>
#include <chrono>

namespace pal4::mods {
namespace {
using namespace portable;
using Json=nlohmann::json;
using Bytes=std::vector<std::byte>;
Bytes bytes(const std::string& s) {
    const auto raw=std::as_bytes(std::span(s));
    return {raw.begin(),raw.end()};
}
std::string text(const Bytes& v) {
    return {reinterpret_cast<const char*>(v.data()),v.size()};
}
void Require(bool ok,const char* why) { if(!ok)throw std::runtime_error(why); }

StoryBase position(ChapterHost& host) {
    const auto& desc=host.arena->description;
    const auto& slots=host.players.Slots();
    StoryBase result{desc.world,desc.scene,host.game_globals[0],{},
                     int(slots.at(host.players.Leader()).role.Number("ROLE_ID"))};
    for(const auto& p:slots)if(p.inventory_enabled)
        result.party.push_back(int(p.role.Number("ROLE_ID")));
    return result;
}
}

struct ChapterExtensions::State {
    std::optional<TextContent> source=GetContent("story/entry");
    std::optional<TextContent> outfit=GetContent("actor/outfit");
    std::optional<TextContent> offer=GetContent("economy/offer");
    std::optional<TextContent> formation=GetContent("combat/formation");
    CombatLineup roster;
    StoryActions actions;
    EconomyRules economy;
    ScriptStack* owner{};
    std::optional<StorySpec> spec;
    std::shared_ptr<LayerStory> gate;
    std::uint64_t revision=contentRevision;
    std::string mountedLock;
    std::map<records::Key,LayerRegistry> registries;
    std::filesystem::path saveRoot;
    LayerLedger ledger;
    std::set<std::string> active;
    std::uint64_t dispatched{},beforeBattle{};
    bool battle{},installed{},handedOff{};
    Bytes anchor;
    std::vector<std::uint8_t> thumbnail;
    int testSlot{-1};
    std::optional<std::uint64_t> testWin;
    bool earlyRewards{};
    int moneyAtProjection{-1};
    std::uint64_t confirmUntil{},hintId{};
    struct Offer {std::string title,state,gift;bool available{};} ui;
    std::map<std::string,TextContent> venues;
    venue::Wallet wallet;
    PartySession partySession;
    RewardSession rewardSession;
    static std::string account(const records::Key& key,const std::string& id) {
        // Package ids cannot contain ':'. Keep wire identities and public
        // venue owner ids unchanged; only internal projections use aliases.
        return key==records::wallet?id:key.space+":"+id;
    }
    std::string offerId() const {return account(records::offer,offer->package);}
    std::string storyId() const {return account(records::story,source->package);}
    std::string outfitId() const {return account(records::outfit,outfit->package);}
    ~State() {
        if(venue::live==&wallet)venue::live=nullptr;
        playerAttackOverlay=0;
    }
    void mountVenues(ChapterHost& h,const LayerMount& mounted,bool test) {
        for(const auto& [id,policy]:venues){
            if(!active.contains(id))continue;
            try{
                if(auto it=mounted.active.find(id);it!=mounted.active.end()){
                    wallet_records::Import(ledger,id,it->second.payload);
                    // Promote only after a complete, validated import. The
                    // original on disk is retained by branch publication.
                    if(mounted.needs_branch){
                        const auto& registry=registries.at(records::wallet);
                        const auto view=records::View(h.save_layers,registry,records::wallet);
                        if(std::any_of(view.layers.begin(),view.layers.end(),[&](const auto& row){
                            return row.package==id && row.author==policy.author && row.schema==1;
                        }))records::Put(h.save_layers,registry,records::wallet,it->second);
                    }
                }
            }catch(const std::exception&){
                active.erase(id);ledger.Unmount(id);
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<id<<" reason=venue"<<std::endl;
            }
        }
        if(wallet.revision!=contentRevision){wallet.lastOwner.clear();wallet.lastReceipt.clear();}
        wallet.host=&h;wallet.revision=contentRevision;wallet.scripted=test;
        wallet.balance=[this,&h]()->int{
            if(!h.inventory || owner!=h.game.get() || revision!=contentRevision)return 0;
            return static_cast<int>(ledger.Project(*h.inventory,active).money);
        };
        wallet.charge=[this,&h](const std::string& id,const std::string& op,int amount,bool commit){
            if(!h.inventory || owner!=h.game.get() || revision!=contentRevision ||
               !active.contains(id) || !venues.contains(id) || amount<=0)return false;
            const auto& policy=venues.at(id);
            if(amount>Json::parse(policy.text).at("maxDebit").get<int>())return false;
            const wallet_records::Debit debit(ledger,id,op,amount,wallet.ticket);
            const auto& receipt=debit.receipt;
            const auto before=ledger.Project(*h.inventory,active);
            if(before.suspended.contains(id))return false;
            if(!wallet.ticket.empty() && debit.repeated(ledger)){
                if(commit){wallet.lastOwner=id;wallet.lastReceipt=receipt;}
                return true;
            }
            if(!debit.payable(ledger,before))return false;
            if(!commit)return true;
            auto candidate=ledger;
            LayerContext ctx{id,receipt,{},"pal4.base",op,policy.generation};
            if(!candidate.Commit(*h.inventory,ctx,{-amount,{}},active))return false;
            auto payload=wallet_records::Export(candidate,id);
            LayerLedger check;
            wallet_records::Import(check,id,payload);
            Require(check.HasReceipt(id,receipt,"pal4.base",op,{-amount,{}}),"venue receipt not durable");
            save(h,policy,records::wallet,std::move(payload),"venue.1",true);
            ledger=std::move(candidate);
            moneyAtProjection=-1;confirmUntil=0;
            wallet.lastOwner=id;wallet.lastReceipt=receipt;
            h.trace<<"venue commit owner="<<id<<" operation="<<op<<" receipt="<<receipt
                   <<" amount="<<amount<<" before="<<before.money<<" after="<<(before.money-amount)
                   <<" base="<<h.inventory->Money()<<std::endl;
            return true;
        };
        venue::live=&wallet;
    }

    void bind(const TextContent& content,const records::Key& key,std::string baseline={}) {
        registries[key][content.package]={content.author,1,[baseline](std::string_view previous){
            return previous==baseline;
        },{}};
        active.insert(account(key,content.package));
    }
    void save(ChapterHost& h,const TextContent& content,const records::Key& key,Bytes payload,
              std::string baseline={},bool durable=false) {
        records::Commit(h.save_layers,[&](SaveLayers& next){
            const auto& registry=registries.at(key);
            records::Put(next,registry,key,{content.package,content.author,std::move(baseline),
                         registry.at(content.package).schema,{},std::move(payload)});
            next.lock=mountedLock.empty()?content.lock:mountedLock;
        },[&](SaveLayers& next){if(durable)publishPayment(h,next);});
        if(durable)paymentPublished(h);
    }
    void publishPayment(ChapterHost& h,SaveLayers& next){
            // Never acknowledge a payment by saving an older fallback scene.
            // The existing recovery publisher validates the entire DAT, RNG
            // and all records, retains the old branch, then atomically renames.
            auto base=CaptureChapterAnchor(h);
            Require(!base.empty() && !saveRoot.empty(),"payment outside a safe save boundary");
            static std::uint64_t sequence{};
            next=AdvanceSaveLayers(next,"payment-"+std::to_string(std::chrono::system_clock::now()
                .time_since_epoch().count())+"-"+std::to_string(++sequence));
            const auto archive=EncodeLayerArchive(next,base);
            Require(PublishRecoveryArchive(saveRoot,archive,h.property_catalog,h.equipment_catalog,
                {h.game_random.Capture(),h.crt_random.Snapshot().state,h.game_camera->Pose().requested_distance}),
                "could not publish payment recovery");
    }
    void paymentPublished(ChapterHost& h){
        if(h.recovery){
            // Checkpoint is best effort. If it cannot refresh, do not let an
            // older in-memory fallback overwrite the just-published payment.
            h.recovery->Reset();
            h.recovery->Checkpoint(h);
        }
    }
    static std::uint32_t rewardItem(ChapterHost& h) {
        const auto item=std::find_if(h.property_catalog.begin(),h.property_catalog.end(),[](const auto& def){
            return def.first && def.second.category==0;
        });
        Require(item!=h.property_catalog.end(),"no usable item in base catalog");
        return item->first;
    }
    void showGift(ChapterHost& h) {
        const auto id=rewardItem(h);
        auto projection=ledger.Project(*h.inventory,active);
        h.trace<<"layer gift item="<<id<<" base="<<h.inventory->Count(id)
               <<" visible="<<projection.items[id]<<std::endl;
        const auto& property=h.property_catalog.at(id);
        ui.gift=portable::i18n::Trf("vkmod.bag.gift",{property.name,std::to_string(projection.items[id]),
            std::to_string(h.inventory->Count(id))});
    }
    void shop(ChapterHost& h,bool request) {
        const auto rules=Json::parse(offer->text);
        const int cost=rules.at("price"),attack=rules.at("attack");
        const auto item=rules.at("item").get<std::string>();
        const auto event=rules.at("event").get<std::string>();
        const auto grant="purchase:"+item;
        Require(cost>0 && item.starts_with(offer->package+"/") && attack>=0 &&
                attack<=1000000 && !event.empty(),"invalid signed offer");
        const auto owner=offerId();
        const auto before=ledger.Project(*h.inventory,active);
        if(request && !ledger.ReceiptCount(owner) && before.money-wallet.held>=cost &&
           !before.suspended.contains(owner)) {
            // Build the complete receipt before publishing any visible change.
            auto candidate=ledger;
            LayerContext ctx{owner,event,{},"pal4.base",grant,offer->generation};
            if(candidate.Commit(*h.inventory,ctx,{-cost,{}},active)){
                save(h,*offer,records::offer,candidate.ExportAccount(owner,offer->package),{},true);
                ledger=std::move(candidate);
            }
        }
        const auto projected=ledger.Project(*h.inventory,active);
        const bool enabled=ledger.HasReceipt(owner,event,"pal4.base",grant,{-cost,{}}) &&
                           !projected.suspended.contains(owner);
        playerAttackOverlay=enabled?attack:0;
        moneyAtProjection=h.inventory->Money();
        ui.title=portable::i18n::Trf("vkmod.bag.cost",{rules.value("title",item),std::to_string(cost)});
        ui.available=!ledger.ReceiptCount(owner) && projected.money-wallet.held>=cost && !projected.suspended.contains(owner);
        ui.state=portable::i18n::Trf("vkmod.bag.balance",{
            enabled?portable::i18n::Trf("vkmod.bag.equipped",{std::to_string(attack)}):
                    portable::i18n::Tr(ui.available?"vkmod.bag.buy":"vkmod.bag.cannot_buy"),
            std::to_string(projected.money)});
        h.trace<<"layer shop base="<<moneyAtProjection<<" money="<<projected.money
               <<" item="<<(enabled?rules.at("item"):Json(nullptr))
               <<" attack="<<playerAttackOverlay<<std::endl;
    }
    // Rebind only read-through overlays. Live story gates, original scene
    // owners and the base inventory never move to another generation here.
    void mountParty(ChapterHost& h,bool scriptedTest){
        partySession.mount(h,ledger,active,scriptedTest,
            [this,&h](SaveLayers& next){publishPayment(h,next);},
            [this,&h]{paymentPublished(h);moneyAtProjection=-1;confirmUntil=0;},
            [this]{return wallet.held;},
            [this,&h](std::string message){
                if(!h.interaction_hints)return;
                auto& hints=*h.interaction_hints;
                if(hints.View().visible && hints.View().id!=hintId)return;
                hints.ShowMessage(message,.5f,.18f,5.f);
                hintId=hints.View().id;
            });
    }
    LayerMount refresh(ChapterHost& h,bool scriptedTest) {
        partySession.unmount(ledger,active);
        if(offer){active.erase(offerId());ledger.Unmount(offerId());}
        if(outfit)active.erase(outfitId());
        for(const auto& key:{records::wallet,records::offer,records::outfit,records::nodes})
            registries.erase(key);
        playerAttackOverlay=0;
        confirmUntil=0;moneyAtProjection=-1;ui.available=false;
        if(h.interaction_hints && hintId && h.interaction_hints->View().id==hintId &&
           h.interaction_hints->View().visible)
            h.interaction_hints->Close(h.interaction_hints->View().generation,hintId);
        hintId=0;
        if(revision!=contentRevision) {
            offer=GetContent("economy/offer");
            outfit=GetContent("actor/outfit");
            formation=GetContent("combat/formation");
        }
        revision=contentRevision;
        if(formation)mountedLock=formation->lock;
        if(HasSaveLayers(h.save_layers) && !mountedLock.empty())h.save_layers.lock=mountedLock;
        wallet.release();
        for(const auto& [id,policy]:venues){
            active.erase(id);ledger.Unmount(id);
        }
        venues.clear();
        for(const auto& [key,policy]:SelectedContent("story/nodes/")){
            const auto doc=Json::parse(policy.text);
            for(const auto& step:doc.at("steps"))if(step.at("op")=="checkpoint"){
                bind(policy,records::nodes,"story-node:1");break;
            }
        }
        for(auto& [key,policy]:SelectedContent("economy/venue/")){
            const auto id=policy.package;
            registries[records::wallet][id]=wallet_records::Bind(id,policy.author);
            active.insert(id);
            venues.emplace(id,std::move(policy));
        }
        if(outfit)bind(*outfit,records::outfit);
        if(offer)bind(*offer,records::offer);
        // A map or task provider can be stateless. Only the activated lock
        // can establish its presence; never infer it from a DAT or a file in
        // the inactive library. Empty-author bindings cannot consume a layer.
        LayerMount mounted;
        std::set<std::string> known;
        for(auto& [key,registry]:registries){
            std::erase_if(registry,[](const auto& entry){return entry.second.author.empty();});
            for(const auto& [id,binding]:registry)known.insert(id);
            auto view=records::View(h.save_layers,registry,key);
            std::set<std::string> dependencies;
            for(const auto& row:view.layers)
                dependencies.insert(row.dependencies.begin(),row.dependencies.end());
            if(!dependencies.empty()){
                const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
                if(status.value("lockSha256","")==mountedLock && status.contains("lock")){
                    const auto& packages=status.at("lock").at("packages");
                    for(const auto& id:dependencies)if(packages.contains(id))registry.try_emplace(id);
                }
            }
            auto scope=ResolveLayers(view,"pal4.base",registry,true);
            if(key==records::wallet)mounted.needs_branch=scope.needs_branch;
            for(const auto& [name,reason]:scope.suspended) {
                active.erase(account(key,name));
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<name<<" reason="<<reason<<" namespace="<<key.space<<std::endl;
            }
            for(auto& [id,row]:scope.active)mounted.active.emplace(account(key,id),std::move(row));
        }
        for(const auto& row:h.save_layers.layers)if(!known.contains(row.package) &&
           row.baseline!="market/1" && row.baseline!=records::marker)
            h.trace<<"SAVE_LAYER_SUSPENDED package="<<row.package<<" reason=missing"<<std::endl;
        rewardSession.mount(h,ledger,active);
        mountVenues(h,mounted,scriptedTest);
        mountParty(h,scriptedTest);
        if(outfit && active.contains(outfitId())) {
            try{
                auto it=mounted.active.find(outfitId());
                const auto policy=Json::parse(outfit->text);
                if(it!=mounted.active.end())
                    Require(Json::parse(text(it->second.payload))==policy,"appearance no longer available");
                else save(h,*outfit,records::outfit,bytes(outfit->text));
                h.trace<<"layer appearance="<<policy.at("appearance")<<" role="<<policy.at("role")<<std::endl;
            }catch(const std::exception&){
                active.erase(outfitId());
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<outfit->package<<" reason=appearance"<<std::endl;
            }
        }
        if(offer && active.contains(offerId())) {
            try {
                if(auto it=mounted.active.find(offerId());it!=mounted.active.end()){
                    ledger.ImportAccount(offerId(),offer->package,it->second.payload);
                    const auto rules=Json::parse(offer->text);
                    Require(ledger.ReceiptCount(offerId())==1 &&
                        ledger.HasReceipt(offerId(),rules.at("event").get<std::string>(),"pal4.base",
                            "purchase:"+rules.at("item").get<std::string>(),{-rules.at("price").get<int>(),{}}),
                            "offer receipt mismatch");
                }
                shop(h,scriptedTest && std::getenv("PAL4_TEST_BUY_OFFER"));
            }catch(const std::exception&){
                playerAttackOverlay=0;
                active.erase(offerId());ledger.Unmount(offerId());
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<offer->package<<" reason=offer"<<std::endl;
            }
        }
        return mounted;
    }
    void install(ChapterHost& h,bool scriptedTest) {
        formation_detail::snapshot=[](){
            std::vector<CombatGuest> guests;
            for(const auto& p:ActiveParty().battle())
                guests.push_back({p.id,p.name,p.model,p.hp,p.max_hp,p.mp,p.max_mp,
                                  p.attack,p.defense,p.speed,p.revision,p.skills});
            return guests;
        };
        formation_detail::settle=[](const std::vector<CombatGuest>& guests){
            auto entries=ActiveParty().battle();
            for(const auto& g:guests){
                auto it=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.id==g.key;});
                Require(it!=entries.end() && it->revision==g.revision,"stale guest receipt");
                it->hp=std::clamp(g.hp,0,it->max_hp);
                it->mp=std::clamp(g.mp,0,it->max_mp);
            }
            SettleParty(entries);
        };
        owner=h.game.get();
        installed=true;
        h.trace<<"layer base story="<<h.game_globals[0]<<" money="<<h.inventory->Money()
               <<" experience="<<h.players.Slots().front().progress.experience<<std::endl;
        Require(economy.Install(h),"economy policy unavailable");
        h.trace<<"economy rules installed"<<std::endl;
        Require(!owner->RootRevision().empty(),"missing initial story policy");
        h.trace<<"story rules installed before first script"<<std::endl;
        if(formation) {
            roster=ReadFormation(Json::parse(formation->text));
            h.players.SetCombatLineup(roster);
            h.trace<<"layer formation="<<formation->package<<" limit="<<roster.limit
                   <<" hud="<<roster.enemy_hud<<" roles="<<Json(roster.temporary_roles)<<std::endl;
        }
        if(source) {
            spec=ReadStorySpec(source->text);
            Require(spec->package==source->package,"story manifest owner mismatch");
            bind(*source,records::story,std::to_string(spec->story));
        }
        auto mounted=refresh(h,scriptedTest);
        if(!spec || !active.contains(storyId()))return;
        const auto base=position(h);
        const bool here=base.world==spec->world && base.room==spec->room && base.story==spec->story;
        if(auto it=mounted.active.find(storyId());it!=mounted.active.end()) {
            try {
                const auto envelope=Json::parse(text(it->second.payload));
                auto saved=bytes(envelope.at("node").get<std::string>());
                Require(!saved.empty(),"missing story anchor");
                auto restored=std::make_shared<LayerStory>(*spec,HistoricalStoryAnchor(*spec,saved),source->generation,saved);
                if(!restored->Committed() && (!here || restored->Base()!=base)){
                    active.erase(storyId());
                    h.trace<<"SAVE_LAYER_SUSPENDED package="<<source->package<<" reason=chapter"<<std::endl;
                    return;
                }
                Bytes operations;
                const auto& records=envelope.at("operations");
                Require(records.is_array() && records.size()<=(8u<<20),"invalid operation list");
                for(const auto& value:records) {
                    Require(value.is_number_unsigned() && value.get<unsigned long long>()<256,"invalid operation byte");
                    operations.push_back(std::byte(value.get<unsigned>()));
                }
                auto candidate=ledger;
                candidate.ImportAccount(storyId(),source->package,operations);
                const auto count=candidate.ReceiptCount(storyId());
                Require(restored->Committed() ?
                    count==1 && candidate.HasReceipt(storyId(),restored->RewardKey(),"pal4.base","challenge",
                                                     {0,{{rewardItem(h),1}}}) : count==0,"story receipt mismatch");
                ledger=std::move(candidate);
                gate=std::move(restored);
                showGift(h);
            } catch(const std::exception&) {
                gate.reset();active.erase(storyId());ledger.Unmount(storyId());
                h.trace<<"SAVE_LAYER_SUSPENDED package="<<source->package<<" reason=anchor"<<std::endl;
                return;
            }
        }else if(here)gate=std::make_shared<LayerStory>(*spec,base,source->generation);
        // Completed grants can still be projected, but never resurrect an
        // old quest continuation or overwrite the current map/leader.
        if(!gate || !here || gate->Base()!=base){
            gate.reset();
            h.trace<<"SAVE_LAYER_SUSPENDED package="<<source->package<<" reason=chapter"<<std::endl;
            return;
        }
        if(gate->Finished()) {
            h.trace<<"layer story completed="<<gate->Committed()<<" replayed=0"<<std::endl;
            gate.reset();
            return;
        }
        owner->SetEntryGate(gate);
        if(scriptedTest)if(const auto* slot=std::getenv("PAL4_TEST_LAYER_SLOT")) {
            testSlot=std::stoi(slot);
            Require(testSlot>0 && testSlot<99,"invalid private checkpoint slot");
        }
        h.trace<<"layer story armed "<<spec->entry<<" party="<<base.leader
               <<" resume="<<gate->NeedsResume()<<std::endl;
    }

    void persist(ChapterHost& h,const std::filesystem::path& root,const char* label,int offset) {
        const auto saved=gate->Save();
        if(!saved) { h.trace<<"layer deferred unsafe checkpoint"<<std::endl;return; }
        const auto operations=ledger.ExportAccount(storyId(),source->package);
        // Binary ledger data is a byte list, not UTF-8 or executable code.
        std::vector<unsigned> encoded;
        for(auto b:operations)encoded.push_back(std::to_integer<unsigned>(b));
        save(h,*source,records::story,bytes(Json{{"node",text(*saved)},{"operations",encoded}}.dump()),std::to_string(spec->story));
        if(testSlot>0 && !thumbnail.empty())PublishChapterAnchor(h,root,testSlot+offset,anchor,thumbnail);
        h.trace<<"layer checkpoint="<<label<<" committed="<<gate->Committed()
               <<" anchorBytes="<<anchor.size()<<" published="<<(testSlot>0 && !thumbnail.empty())<<std::endl;
    }
    void tick(ChapterHost& h,const std::filesystem::path& root,std::span<const std::uint8_t> scene,bool test) {
        if(!installed) {
            if(!h.arena || !h.inventory || !h.game || !h.players.Prepared() || !h.application_states)return;
            // The first interaction can precede the first idle frame after a
            // save load. Arm stack cues then; keep shop/formation installation
            // and free-standing actions gated on the original idle boundary.
            owner=h.game.get();
            if(test && !testWin)testWin=h.application_states->LastCombatResult().sequence;
            if(h.application_states->CurrentStateId()!=1u || h.game->Depth()>1 ||
               (h.game->Depth() && h.game->State()!=ScriptState::finished)){
                // A loaded slot can start in a running script, without a
                // preceding free-field tick. Never lend it the last slot's
                // party while waiting for the regular shop installation.
                if(!earlyRewards){
                    rewardSession.mount(h,ledger,active);
                    earlyRewards=true;
                }
                if(!partySession.bound() && !PartyDefaults().persistent().empty()){
                    saveRoot=root;
                    partySession.unmount(ledger,active);
                    mountParty(h,false);
                }
                actions.BindNodes(h,test,root);return;
            }
            if(source) {
                anchor=CaptureChapterAnchor(h);
                if(anchor.empty())return;
                if(scene.size()==800u*600u*4u)thumbnail=EncodeSaveThumbnail(scene);
            }
            saveRoot=root;
            if(partySession.bound())CommitPartyProgress();
            install(h,test);
        }
        if(revision!=contentRevision && h.inventory && owner==h.game.get()){
            refresh(h,false);
            h.trace<<"layer remount revision="<<revision<<" attack="<<playerAttackOverlay<<std::endl;
        }
        if(offer && active.contains(offerId()) && h.inventory && owner==h.game.get()){
            if(moneyAtProjection!=h.inventory->Money()){
                confirmUntil=0;
                shop(h,false);
            }
        }
        if(!owner || h.game.get()!=owner || !h.application_states)return;
        try{
            rewardSession.observe();
            // A real post-fight cold save, never a synthetic receipt. Only in
            // isolated seeded replays and only after the scene can serialize.
            if(test && std::getenv("PAL4_TEST_CHECKPOINT_VICTORY") && !root.empty()){
                const auto result=h.application_states->LastCombatResult();
                if(!testWin)testWin=result.sequence;
                if(result.sequence>*testWin && result.result==1 && HasSaveLayers(h.save_layers) &&
                   scene.size()==800u*600u*4u && h.application_states->CurrentStateId()==1u){
                    const auto snapshot=CaptureChapterAnchor(h);
                    if(!snapshot.empty()){
                        PublishChapterAnchor(h,root,31,snapshot,EncodeSaveThumbnail(scene));
                        testWin=result.sequence;
                        h.trace<<"rules.checkpoint victory="<<result.sequence<<" slot=31"<<std::endl;
                    }
                }
            }
            partySession.observe();
            if(h.application_states->CurrentStateId()==1u &&
               (!owner->Depth() || owner->State()==ScriptState::finished) && partySession.changedBalance()){
                partySession.unmount(ledger,active);
                mountParty(h,false);
                moneyAtProjection=-1;confirmUntil=0;
            }
        }catch(const std::exception& e){h.trace<<"party sync rejected: "<<e.what()<<std::endl;}
        actions.Tick(h,battle || (gate && (gate->NeedsResume() || gate->Pending().has_value())),test,root);
        if(!gate)return;
        if(gate->NeedsResume() && !gate->Pending()) {
            if(owner->State()==ScriptState::finished)owner->PopFinished();
            if(!owner->Depth()) {
                Require(owner->Push(spec->world,spec->entry,*h.game_effect).has_value(),"story resume refused");
            }
        }
        const auto pending=gate->Pending();
        if(!pending) {
            if(!handedOff && gate->Finished()) {
                handedOff=true;
                persist(h,root,"handoff",1);
            }
            return;
        }
        const auto& r=*pending;
        if(battle) {
            const auto last=h.application_states->LastCombatResult();
            if(last.sequence==beforeBattle)return;
            Require(last.sequence==beforeBattle+1 && r.wait==StoryWait::battle,"unrelated battle result");
            battle=false;
            h.players.SetCombatLineup(roster);
            h.trace<<"layer battle result="<<last.result<<std::endl;
            Require(gate->Complete(r,last.result==1?StoryResult::won:StoryResult::lost),"story battle receipt lost");
            return;
        }
        if(r.sequence==dispatched)return;
        dispatched=r.sequence;
        h.trace<<"layer request="<<StoryWaitName(r.wait)<<" room="<<r.view.world<<'/'<<r.view.room
               <<" leader="<<r.view.leader<<" generation="<<r.generation<<std::endl;
        switch(r.wait) {
        case StoryWait::loadRoom:
            // A mirror instance borrows this arena's render resources. Its own
            // room and team live solely in the overlay, never the base arena.
            Require(gate->Complete(r,StoryResult::loaded),"room transfer rejected");
            break;
        case StoryWait::dialogue:
            persist(h,root,"dialogue",0);
            Require(gate->PresentDialogue(*owner),"dialogue rejected");
            break;
        case StoryWait::battle: {
            auto& scripts=*h.combat_scripts;
            Require(scripts.HandoffBound() && scripts.PendingMonsters().empty(),"combat service busy");
            beforeBattle=h.application_states->LastCombatResult().sequence;
            std::vector<std::uint32_t> party(r.view.party.begin(),r.view.party.end());
            h.players.SetCombatFormation({static_cast<std::uint32_t>(party.size()),party});
            scripts.Invoke({{},ScriptCall{92,spec->story,{r.monster,std::int32_t(1)}}});
            scripts.Invoke({{},ScriptCall{96,spec->story,{spec->world}}});
            battle=true;
            break;
        }
        case StoryWait::retry:
            persist(h,root,"retry",0);
            gate->Complete(r,StoryResult::skip);
            break;
        case StoryWait::reward: {
            // The host supplies ownership, event key, world and generation.
            const auto item=rewardItem(h);
            LayerContext ctx{storyId(),r.eventKey,{},"pal4.base","challenge",r.generation};
            const bool granted=ledger.Commit(*h.inventory,ctx,{0,{{item,1}}},active);
            Require(gate->Complete(r,StoryResult::committed),"reward receipt lost");
            h.trace<<"layer reward="<<item<<" granted="<<granted<<std::endl;
            showGift(h);
            persist(h,root,"reward",1);
            break;
        }
        case StoryWait::returnBase:
            Require(gate->Complete(r,StoryResult::loaded),"base return rejected");
            break;
        }
    }
};

ChapterExtensions::ChapterExtensions(){
    // main's stopCurrentChapter() reconstructs us before tearing down the
    // old ScriptStack. A new stack may reuse exactly the same address.
    if(!PartyDefaults().persistent().empty()){
        ActiveParty()=PartyDefaults();
        ActiveParty().beginChapter();
    }
}
ChapterExtensions::~ChapterExtensions()=default;
bool ChapterExtensions::NeedsScenePixels(const portable::ChapterHost& h,bool test) const {
    if(!h.game || !HasModRuntime())return false;
    // On first bind (or a new game owner) State and the story source are
    // created inside Tick. Keep that boundary conservative and retry until
    // installation if its cold story anchor was not ready yet.
    if(!current_ || (current_->owner && current_->owner!=h.game.get()))return true;
    if(!current_->installed && current_->source)return true;
    // A diagnostic victory checkpoint is the only live read after install.
    // Do not predict eligibility or consume its sequence here: a checkpoint
    // may need to retry on a later serializable scene.
    return test && std::getenv("PAL4_TEST_CHECKPOINT_VICTORY")!=nullptr;
}
bool ChapterExtensions::CanInspect(const portable::ChapterHost& h) const {
    if(!current_ || current_->revision!=contentRevision || !current_->installed || !h.game || current_->owner!=h.game.get() ||
       !h.inventory || !h.interaction_hints || !h.application_states ||
       h.application_states->CurrentStateId()!=1u || !h.controller.State().enabled ||
       (h.game->Depth() && h.game->State()!=ScriptState::finished))return false;
    const auto& last=h.interaction_hints->View();
    return !last.visible || last.id==current_->hintId;
}
#ifdef PAL4_ANDROID_MODS
void ChapterExtensions::TouchBackpack(portable::ChapterHost& h,std::uint64_t now,bool exploring) {
    if(!exploring || !CanInspect(h) ||
       (!(current_->offer && current_->active.contains(current_->offerId())) && current_->ui.gift.empty() && current_->rewardSession.summary().empty())) {
        if(current_)current_->confirmUntil=0;
        AndroidBagAction(BagState::hidden,0);
        return;
    }
    auto& s=*current_;
    const auto& hint=h.interaction_hints->View();
    const bool armed=hint.visible && now<s.confirmUntil && s.ui.available &&
                     s.moneyAtProjection==h.inventory->Money();
    const auto state=!hint.visible?BagState::available:armed?BagState::armed:BagState::shown;
    const auto tap=AndroidBagAction(state,hint.visible?hint.id:0);
    if(tap==BagTap::close && hint.visible){
        s.confirmUntil=0;
        h.interaction_hints->Close(hint.generation,hint.id);
    }else if((tap==BagTap::open && !hint.visible) || (tap==BagTap::buy && armed)){
        Inspect(h,now,false);
    }
}
#endif
bool ChapterExtensions::Inspect(portable::ChapterHost& h,std::uint64_t now,bool manager){
    if(!CanInspect(h))return false;
    auto& s=*current_;
    auto& hints=*h.interaction_hints;
    const auto& last=hints.View();
    const bool confirm=last.visible && last.id==s.hintId && now<s.confirmUntil &&
                       s.moneyAtProjection==h.inventory->Money();
    s.confirmUntil=0;
    std::string message;
    if(manager){
        if(rmlui::modSettingsSnapshot.managerAvailable){
            rmlui::modManagerRequested=true;
            return true;
        }
        message=portable::i18n::Tr("vkmod.bag.no_manager");
    }else{
        if(s.offer && s.active.contains(s.offerId())){
            try{
                s.shop(h,confirm && s.ui.available);
                message=s.ui.title+"  "+s.ui.state;
            }catch(const std::exception& error){
                s.ui.available=false;
                h.trace<<"layer shop request rejected: "<<error.what()<<std::endl;
                message=portable::i18n::Tr("vkmod.bag.unavailable");
            }
            if(s.ui.available){
                s.confirmUntil=now+5000;
#ifdef PAL4_ANDROID_MODS
                message+="\n"+portable::i18n::Tr("vkmod.bag.confirm");
#else
                message+="\n"+portable::i18n::Tr("vkmod.bag.ctrl");
#endif
            }
        }
        if(!s.ui.gift.empty()){
            s.showGift(h);
            if(!message.empty())message+="\n";
            message+=s.ui.gift;
        }
        if(auto summary=s.rewardSession.summary();!summary.empty()){
            if(!message.empty())message+="\n";
            message+=summary;
        }
        if(message.empty())message=portable::i18n::Tr("vkmod.bag.empty");
    }
    hints.ShowMessage(message,.5f,.18f,5.f);
    s.hintId=hints.View().id;
    h.trace<<"layer inspect id="<<s.hintId<<" confirm="<<(confirm?1:0)
           <<" armed="<<(s.confirmUntil?1:0)<<" base="<<h.inventory->Money()<<std::endl;
    return true;
}
void ChapterExtensions::Tick(portable::ChapterHost& h,const std::filesystem::path& root,
                             std::span<const std::uint8_t> scene,bool test) {
    if(!h.game || !HasModRuntime()) {
        ResetWorldSpawns();
        if(h.game)h.save_layers.lock.clear();
        current_.reset();return;
    }
    try {TickWorldSpawns(h);} catch(const std::exception& error) {h.trace<<"world.spawn error="<<error.what()<<std::endl;}
    if(current_ && current_->owner && current_->owner!=h.game.get())current_.reset();
    if(!current_)current_=std::make_unique<State>();
    current_->tick(h,root,scene,test);
}
}
