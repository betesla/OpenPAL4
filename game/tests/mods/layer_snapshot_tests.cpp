#include "core/characters/original_player_data.h"
#include "core/inventory/inventory_save.h"
#include "core/resources/original_database.h"
#include "core/saves/game_save_snapshot.h"
#include "core/saves/layer_publication.h"
#include "core/saves/vital_columns.h"
#include "core/combat/combat_health_state.h"
#include "core/saves/layer_bindings.h"
#include "core/saves/save_catalog.h"
#include "core/saves/save_thumbnail_png.h"
#include "core/saves/slot_publication.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using namespace pal4::portable;
using Bytes=std::vector<std::byte>;

void Require(bool ok,const char* reason) {
    if(!ok)throw std::runtime_error(reason);
}
Bytes Read(const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    Require(bool(input),"missing test archive");
    const std::string data(std::istreambuf_iterator<char>(input),{});
    const auto bytes=std::as_bytes(std::span(data));
    return {bytes.begin(),bytes.end()};
}
void Write(const fs::path& file,std::span<const std::byte> bytes) {
    std::ofstream output(file,std::ios::binary|std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    output.close();
    Require(bool(output),"test write failed");
}

void Exercise(const fs::path& data,const fs::path& source,const fs::path& root) {
    const auto db=ReadOriginalDatabasePackage(data);
    const auto players=ReadOriginalPlayerData(db);
    const auto& properties=db.properties;
    const auto& equipment=players.equipment;
    const auto original=Read(source/"save"/"0.dat");
    const auto start=ReadGameSaveSnapshot(source,0,properties,equipment);
    Require(!HasSaveLayers(start.save_layers),"requires an unmodified legacy slot 0");
    Require(fs::create_directories(root),"refusing to overwrite existing test root");
    const auto dir=root/"save";
    const std::vector<std::uint8_t> pixels(800u*600u*4u,255);
    const auto thumb=EncodeSaveThumbnail(pixels);
    const auto preview=std::as_bytes(std::span(thumb));
    const auto publish=[&](int slot,const Bytes& archive) {
        SlotPublication output(dir,slot);
        Write(output.Archive(),archive);
        Write(output.Preview(),preview);
        (void)ReadGameSaveSnapshotFile(output.Archive(),properties,equipment);
        output.Commit();
    };
    auto state=AdvanceSaveLayers(start.save_layers,"slot7");
    state.lock="fixture-one";
    const Bytes blob{std::byte{0xff},std::byte{0},std::byte{0x80}};
    state.layers.push_back({"missing.story","author-a","legacy",17,{"missing.map"},blob});
    state.layers.push_back({"demo.outfit","author-b","legacy",1,{},Bytes{std::byte{7}}});
    // Real DAT round trip. Keep the other native subsystems in the base;
    // only the selected party member's pre-open vitals are projected out.
    {
        auto current=start;
        auto& roster=current.after_inventory.player_manager;
        chapter_vitals::Columns columns(roster);
        auto before=columns.read();
        auto& v=before[0];
        Require(v.healthMax>1 && v.manaMax>0,"need an initialized slot-0 role");
        v.health=1;v.condition=std::uint32_t(pal4::CombatHealthState(1,int(v.healthMax)));
        v.mana=0;
        columns.write(before);
        const auto normal=roster;
        VitalProjection service;
        service.owner={"fixture.service","issuer"};
        service.reserve(before,1);
        auto early=before;
        early[0].health=v.healthMax;early[0].condition=0;early[0].mana=v.manaMax;
        columns.write(early);
        auto captured=columns.read();
        columns.write(service.base(captured));
        Require(roster==normal,"projection changed unrelated native player fields");
        auto next=AdvanceSaveLayers(state,"vital-snapshot");
        service.stage(next,captured);
        current.game_data.mvar+=1;current.header.game_global=current.game_data.mvar;
        Inventory afterPayment(properties);
        EquipmentInventory worn(equipment);
        afterPayment.RestoreSaveState(current.inventory);
        worn.RestoreSaveState(current.equipment);
        if(afterPayment.Money()<1)afterPayment.AdjustMoney(2);
        const auto prior=afterPayment.Money();
        afterPayment.AdjustMoney(-1);
        pal4::NativeGameSaveArchiveBuffer native;
        Require(native.WritePrefix(current.marker,current.header),"native vital prefix");
        WriteGameDataSaveSection(native,current.game_data);
        WriteInventorySaveSection(native,afterPayment,worn);
        WriteGameSaveAfterInventory(native,current.after_inventory);
        publish(12,EncodeLayerArchive(next,native.Bytes(),preview));
        auto off=ReadGameSaveSnapshot(root,12,properties,equipment);
        Require(off.after_inventory.player_manager==normal && off.inventory.money==prior-1 &&
                off.game_data==current.game_data && off.save_layers==next &&
                off.save_layers.layers.front()==state.layers.front(),"payment, story, raw vitals or unknown layer changed");
        VitalProjection on;on.owner=service.owner;
        chapter_vitals::Columns loadedColumns(off.after_inventory.player_manager);
        auto restored=loadedColumns.read();
        Require(on.restore(off.save_layers,restored) && restored==early,"did not reload projected vitals");
        loadedColumns.write(restored);
        Require(loadedColumns.read()==early && off.inventory.money==prior-1,"remount changed native payment");
        Require(Read(source/"save"/"0.dat")==original,"source archive was touched");
        std::cout<<"VITAL_PROJECTION_PASS slot=12 payment=-1 story="<<current.game_data.mvar<<'\n';
    }
    const auto first=EncodeLayerArchive(state,original,preview);
    publish(7,first);
    fs::remove(dir/"7.png");
    const auto slot=SaveCatalog(root).ReadSlot(7);
    Require(slot.header && slot.header->marker==start.marker &&
            slot.header->header.game_key==start.header.game_key &&
            ReadSavePreview(dir/"7.png")==thumb,"embedded preview or summary unavailable");

    auto loaded=ReadGameSaveSnapshot(root,7,properties,equipment);
    Require(loaded.save_layers==state && loaded.game_data==start.game_data &&
            loaded.inventory.money==start.inventory.money,"layered snapshot changed base");
    // Exercise real inventory owners and all typed serializers. No extension
    // is loaded; editing one known outfit cannot touch the unknown story bytes.
    Inventory inventory(properties);
    EquipmentInventory stock(equipment);
    inventory.RestoreSaveState(loaded.inventory);
    stock.RestoreSaveState(loaded.equipment);
    const auto change=inventory.Money()>0 ? -1 : 1;
    inventory.AdjustMoney(change);
    pal4::NativeGameSaveArchiveBuffer base;
    Require(base.WritePrefix(loaded.marker,loaded.header),"cannot encode base header");
    WriteGameDataSaveSection(base,loaded.game_data);
    WriteInventorySaveSection(base,inventory,stock);
    WriteGameSaveAfterInventory(base,loaded.after_inventory);
    auto branch=AdvanceSaveLayers(loaded.save_layers,"slot8");
    branch.layers[1].payload={std::byte{8}};
    branch.lock="fixture-two";
    const auto second=EncodeLayerArchive(branch,base.Bytes(),preview);
    publish(8,second);
    const auto next=ReadGameSaveSnapshot(root,8,properties,equipment);
    Require(next.inventory.money==start.inventory.money+change && next.save_layers==branch &&
            next.save_layers.layers.front()==state.layers.front() && next.save_layers.parent=="slot7" &&
            next.save_layers.lineage==state.lineage && Read(dir/"7.dat")==first &&
            Read(source/"save"/"0.dat")==original,"cross-slot data loss or source changed");
    Write(dir/"8.png",blob);
    Require(ReadSavePreview(dir/"8.png")==thumb,"stale sidecar replaced embedded preview");
    Write(dir/"8.png",preview);

    // Overwriting a legacy destination with a MOD save retains the original
    // whole base DAT, then crossing a profile boundary retains the live head
    // independently of subsequent same-profile saves and rolling backups.
    publish(12,original);
    publish(12,first);
    auto missing=ReadGameSaveSnapshot(root,12,properties,equipment);
    LayerRegistry available{{"missing.story",{"author-a",17,{},{}}}};
    auto off=MountLayers(missing.save_layers,"pal4.base",available);
    Require(off.active.empty() && off.suspended.at("missing.story")=="dependency","missing map was active");
    auto dormant=AdvanceSaveLayers(missing.save_layers,"no-map");
    dormant.lock="without-map";
    publish(12,EncodeLayerArchive(dormant,base.Bytes(),preview));
    auto onward=AdvanceSaveLayers(dormant,"base-advanced");
    publish(12,EncodeLayerArchive(onward,base.Bytes(),preview));
    auto replay=ReadGameSaveSnapshot(root,12,properties,equipment);
    available["missing.map"]={"author-map",1,{},{}};
    auto back=MountLayers(replay.save_layers,"pal4.base",available);
    Require(back.active.at("missing.story").payload==blob && replay.save_layers.layers==state.layers &&
            replay.inventory.money==next.inventory.money && replay.game_data==start.game_data &&
            replay.after_inventory.player_manager==start.after_inventory.player_manager,
            "reinstall lost opaque state or rewound legal base progress");
    bool legacyBranch=false,layerBranch=false;
    for(const auto& item:fs::directory_iterator(dir/".pal4-branches")){
        auto held=ReadGameSaveSnapshotFile(item.path(),properties,equipment);
        const auto bytes=Read(item.path());
        if(bytes==original && !HasSaveLayers(held.save_layers))legacyBranch=true;
        if(bytes==first && held.save_layers==state)layerBranch=true;
    }
    Require(legacyBranch && layerBranch && Read(source/"save"/"0.dat")==original,
            "legacy or compatible branch was lost");
    std::cout<<"PASS legacy and compatible DAT retained, missing map -> base progress -> exact reattach\n";

    RecoveryRuntime rng;
    rng.crt=12; rng.mt.index=5; rng.mt.words[93]=1234; rng.distance=500.0f;
    const auto checkpoint=EncodeLayerArchive(AdvanceSaveLayers(branch,"resume"),base.Bytes());
    Require(PublishRecoveryArchive(root,checkpoint,properties,equipment,rng),"recovery publication failed");
    const auto resume=root/".resume", live=resume/"save"/"0.dat";
    const auto before=Read(live);
    Require(!fs::exists(resume/"runtime.bin") && ReadRecoveryRuntime(root)==rng,
            "embedded RNG not restored independently");
    ++rng.crt;
    Require(PublishRecoveryArchive(root,checkpoint,properties,equipment,rng) &&
            Read(PreviousSavePath(live))==before,"previous recovery generation lost");
    Write(resume/"runtime.bin",blob);
    auto broken=checkpoint;
    broken.back()^=std::byte{1};
    bool rejected=false;
    try { (void)PublishRecoveryArchive(root,broken,properties,equipment,rng); }
    catch(const std::exception&) {rejected=true;}
    const auto restored=ReadGameSaveSnapshot(resume,0,properties,equipment);
    Require(rejected && ReadRecoveryRuntime(root)==rng && restored.inventory.money==next.inventory.money &&
            restored.save_layers.layers==branch.layers && restored.save_layers.parent=="slot8" &&
            Read(dir/"8.dat")==second,"failed recovery changed a complete generation");
    fs::remove(resume/"runtime.bin");
    // The original M01 checkpoint has only 60. Create a distinct private
    // *base* fixture for testing a 200 purchase, never inject funds at load.
    inventory.AdjustMoney(1000-inventory.Money());
    pal4::NativeGameSaveArchiveBuffer funded;
    Require(funded.WritePrefix(loaded.marker,loaded.header),"cannot encode funded test header");
    WriteGameDataSaveSection(funded,loaded.game_data);
    WriteInventorySaveSection(funded,inventory,stock);
    WriteGameSaveAfterInventory(funded,loaded.after_inventory);
    publish(9,Bytes(funded.Bytes().begin(),funded.Bytes().end()));
    Require(ReadGameSaveSnapshot(root,9,properties,equipment).inventory.money==1000 &&
            Read(source/"save"/"0.dat")==original,"private baseline funding");

    // Isolate the real role 1003 in both exploration and combat. Leading is
    // zero-based; the header's player_models words mirror InTeam, not model IDs.
    auto party=start.after_inventory;
    auto header=start.header;
    auto& manager=party.player_manager;
    constexpr std::size_t mengli=2;
    manager.metadata.leading=mengli;
    manager.metadata.leader_rotation[1]+=180.f; // face the fixed test camera
    for(std::size_t i=0;i<manager.roles.size();++i){
        header.player_models[i]=i==mengli?1u:0u;
        unsigned fields=0;
        for(auto& field:manager.roles[i].player_fields)if(field.name=="InTeam"){
            Require(field.type==1u,"unexpected InTeam type");
            field.value=std::int32_t(i==mengli);
            ++fields;
        }
        Require(fields==1,"missing or ambiguous InTeam");
    }
    Inventory original_inventory(properties);
    original_inventory.RestoreSaveState(start.inventory);
    const auto writeSolo=[&](int slot){
        pal4::NativeGameSaveArchiveBuffer solo;
        Require(solo.WritePrefix(start.marker,header),"cannot encode private leader header");
        WriteGameDataSaveSection(solo,start.game_data);
        WriteInventorySaveSection(solo,original_inventory,stock);
        WriteGameSaveAfterInventory(solo,party);
        publish(slot,Bytes(solo.Bytes().begin(),solo.Bytes().end()));
        const auto replay=ReadGameSaveSnapshot(root,slot,properties,equipment);
        Require(replay.after_inventory.player_manager==manager &&
                replay.after_inventory.player_manager.metadata.leading==mengli &&
                replay.game_data==start.game_data && replay.inventory.money==start.inventory.money &&
                !HasSaveLayers(replay.save_layers) && Read(source/"save"/"0.dat")==original,
                "private Mengli fixture failed round trip");
        for(std::size_t i=0;i<manager.roles.size();++i)
            Require(replay.header.player_models[i]==header.player_models[i],"private team header mismatch");
    };
    writeSolo(10);
    bool swapped=false;
    for(auto& field:manager.roles[mengli].player_fields)if(field.name=="RA_MODEL"){
        Require(std::get<std::string>(field.value)=="106","unexpected Mengli model");
        field.value=std::string("107");
        swapped=true;
    }
    Require(swapped,"missing saved RA_MODEL");
    writeSolo(11);
    std::cout<<"Private slots 10/11: leader=2, party=[1003], models 106/107, original money and progress preserved\n";
    std::cout<<"Layer snapshot: legacy slot 0 -> 7 -> 8, base money "<<start.inventory.money
             <<" -> "<<next.inventory.money<<", embedded preview and private recovery passed\n";
}
} // namespace

int main(int argc,char** argv) try {
    // Read-only decoder for private PC/device receipts. Never trust a save to
    // select a package; this inspects bytes, not signer authentication.
    if((argc==4 || argc==6) && std::string_view(argv[1])=="--inspect-fields"){
        const auto db=ReadOriginalDatabasePackage(argv[2]);
        const auto data=ReadOriginalPlayerData(db);
        auto s=ReadGameSaveSnapshotFile(argv[3],db.properties,data.equipment);
        auto base=chapter_vitals::Columns(s.after_inventory.player_manager).read();
        auto active=base;
        if(argc==6){
            VitalProjection projection;
            projection.owner={argv[4],argv[5]};
            Require(projection.restore(s.save_layers,active) && projection.base(active)==base,
                    "no matching projection or failed base round trip");
        }
        std::cout<<"native story="<<s.game_data.mvar<<" money="<<s.inventory.money<<" layers="
                 <<s.save_layers.layers.size()<<'\n';
        for(unsigned i=0;i<base.size();++i)
            std::cout<<"slot="<<i<<" role="<<base[i].role<<" hp="<<base[i].health<<" mp="<<base[i].mana
                     <<" condition="<<base[i].condition<<" mountedHp="<<active[i].health
                     <<" mountedMp="<<active[i].mana<<" mountedCondition="<<active[i].condition<<'\n';
        return 0;
    }
    Require(argc==4,"usage: layer_snapshot_tests <game_data> <legacy-root> <new-test-root>");
    Exercise(argv[1],argv[2],argv[3]);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
