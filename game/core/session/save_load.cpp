#include "core/session/save_load.h"
#include "core/resources/gameplay_database.h"
#include "ui/game/minimap.h"
#include "core/session/save_apply.h"
#include "core/session/vital_projection_binding.h"
#include "core/session/game_session.h"
#include "core/characters/pal_actor_control.h"
#include "core/saves/game_save_snapshot.h"
#include "core/session/game_data_state.h"
#include "core/characters/player_manager_equipment_restore.h"
#include "core/characters/player_actor_control_save_restore.h"
#include "core/saves/save_camera_restore.h"
#include "core/saves/game_save_reader.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/characters/original_player_data.h"
#include <algorithm>
#include <bit>
#include <optional>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool b,const char* message){if(!b)throw std::logic_error(message);}
std::string Text(const BinaryXmlNode& n,std::string_view key){
    const auto* a=n.FindAttribute(key);const auto* s=a?std::get_if<std::string>(&a->value):nullptr;
    if(!s)throw std::runtime_error("save attribute missing: "+std::string(key));
    return *s;
}
// This updates the same numeric listener used by camera follow. The existing
// platform report still correctly says spatial_output_bound=false; state
// restoration must not be mistaken for an unimplemented Miles/OpenAL backend.
class Listener final:public IChapterActorControlAudioListener {
    CameraFollow& owner;
public:
    explicit Listener(CameraFollow& c):owner(c){}
    void SetPosition(const ActorControlAudioPoint& p)override{owner.SetSavedListenerPosition(p);}
    void SetOrientation(const ActorControlAudioPoint& f,const ActorControlAudioPoint& u)override{owner.SetSavedListenerOrientation(f,u);}
};
// Checked identities resolve to these borrowed, live C++ owners. They are not
// native addresses or allocated stand-ins. 5CCAE0 owns the load/RNG ordering.
class Runtime final:public IGameSaveReaderRuntime {
    ChapterHost& h;const GameSaveSnapshot& s;std::int32_t slot;
    bool opened{},released{},music_reset{};
    std::optional<std::uint32_t> deferred_leader_binding;
    static constexpr std::uint32_t script=0x1000,file=0x2000,stream=0x3000,archive=0x4000,music=0x5000,game=0x6000,inventory=0x7000,players=0x8000,cache=0x9000,control=0xa000,arena=0xb000,camera=0xc000;
    void Archive(std::uint32_t id){Require(id==archive && opened && !released,"invalid staged save archive identity");}
public:
    Runtime(ChapterHost& host,const GameSaveSnapshot& save,std::int32_t index):h(host),s(save),slot(index){}
    std::uint32_t ScriptExecutor()override{Require(h.game!=nullptr,"save script owner missing");return script;}
    void CleanupScriptCache(std::uint32_t id)override{Require(id==script+0x54 && h.game->Depth()==0,"save requires a cold script stack");h.game->Clear();}
    std::uint32_t OpenRead(std::string_view path)override{Require(path=="save\\"+std::to_string(slot)+".dat" && !opened,"save slot identity mismatch");opened=true;return file;}
    std::uint32_t InitializeFileStream(std::uint32_t id)override{Require(id==file && opened,"invalid save file identity");return stream;}
    std::uint32_t InitializeLoadArchive(std::uint32_t id)override{Require(id==stream && opened,"invalid save stream identity");return archive;}
    void SetArchiveErrorFlag(std::uint32_t id,bool value)override{Archive(id);Require(!value,"unexpected quick-load branch");}
    std::string ReadMarker(std::uint32_t id,bool quick)override{Archive(id);Require(!quick,"full save loader called as metadata probe");return s.marker;}
    std::uint8_t ReadHeader(std::uint32_t id,GameSaveHeader& header)override{Archive(id);header=s.header;return 1;}
    void CloseRead(std::uint32_t id)override{Require(id==file && opened,"invalid save close");opened=false;}
    void ReleaseLoadArchive(std::uint32_t id)override{Require(id==archive && !opened && !released,"invalid archive release");released=true;}
    std::uint32_t BackgroundMusicPlayer()override{Require(h.game_media!=nullptr,"save media missing");return music;}
    void WriteWord(std::uint32_t id,std::uint32_t v)override{Require(id==music+0x34 && v==0,"unexpected save music word");h.game_media->ResetForSaveLoad();music_reset=true;}
    void PlayMusic(std::string_view path,std::uint32_t loop)override{Require(music_reset,"save music state was not reset");Require(path=="wa10.wav" && loop==1,"unexpected save UI sound request");
        // 4AC280 plays PALSound once; its flag1 suppresses overlap, it is not
        // a BGM loop. This cold session has retired all previous samples.
        (void)h.sound_services->PlayUiSound("wa10",1);}
    std::uint32_t Random()override{return static_cast<std::uint32_t>(h.crt_random.Next15(CrtRandomSite::game));}
    void SeedRandom(std::uint32_t v)override{h.crt_random.Seed(v,CrtRandomSite::game);}
    std::uint32_t GameInstance()override{return game;}
    void DeserializeGameData(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==game && h.tutorial,"save GameData owners missing");
        ApplyChapterSaveGameData(h,s);
    }
    std::uint32_t Inventory()override{return inventory;}
    void DeserializeInventory(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==inventory && h.inventory && h.player_equipment,"save Inventory owners missing");
        ApplyChapterSaveInventory(h,s);
    }
    std::uint32_t PlayerManager()override{return players;}
    void DeserializePlayers(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==players,"save PlayerManager identity mismatch");
        const auto metadata=ApplyChapterSavePlayers(h,s);
        const auto world=Text(s.after_inventory.arena,"world"),area=Text(s.after_inventory.arena,"area"),diff=Text(s.after_inventory.arena,"diff");
        // Scene records describe the logical variant; area identifies the
        // physical geometry shared by variants such as SN09a/SN09b.
        const auto& logical=diff.empty()?area:diff;
        const auto def=std::find_if(h.original_scenes.begin(),h.original_scenes.end(),[&](const auto& d){return BgmAreaMatches(d.world,world) && BgmAreaMatches(d.scene,logical);});
        Require(def!=h.original_scenes.end(),"saved scene is absent from original database");
        RestorePlayerManagerNavigation(h.players,metadata,[&](auto index){
            // No world exists yet. Remember the original binding request;
            // InitializeChapterSavedPlayerScene binds after arena creation.
            Require(!deferred_leader_binding && index == metadata.leading,
                    "invalid or duplicate saved leader binding");
            deferred_leader_binding=index;
        },[&](auto index,auto action){
            // Validate and select the incoming player's logical action now;
            // creating its graphics consumer requires the restored world.
            h.players.SelectAction(index,action);
        });
        h.player_valid_words=metadata.valid_words;
    }
    std::uint32_t ArenaCache()override{return cache;}
    void LoadArenaCache(std::uint32_t owner,std::uint32_t id)override{Archive(id);Require(owner==cache,"save ArenaCache identity mismatch");h.saved_arena_cache=s.after_inventory.arena_cache;}
    std::uint32_t ActorControl()override{return control;}
    void SetActorControlMode(std::uint32_t owner,std::uint32_t mode)override{Require(owner==control,"save controller identity mismatch");SetChapterLoadedControlMode(h,mode);}
    std::uint32_t ArenaManager()override{return arena;}
    void DeserializeScene(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==arena && s.after_inventory.arena.name=="ARENA","save ARENA identity mismatch");
        const auto& n=s.after_inventory.arena;
        LoadChapterSavedScene(h,Text(n,"world"),Text(n,"area"),Text(n,"diff"),[&]{RestoreChapterSavedArenaCache(h);});
        InitializeChapterSavedPlayerScene(h);
        Require(h.controller.State().actor == h.players.Leader(),
                "saved scene did not bind the active leader");
        deferred_leader_binding.reset();
    }
    std::uint32_t CameraManager()override{return camera;}
    void LoadCameraConfig(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==camera,"save camera identity mismatch");
        RestoreSavedCameraManager(s.after_inventory,*h.game_camera);
        if(h.effect_playback)h.effect_playback->SetSceneCamera(h.game_camera->RenderPose(4.f/3.f));
    }
    std::uint8_t LoadActorControlConfig(std::uint32_t owner,std::uint32_t id)override{
        Archive(id);Require(owner==control,"save controller config identity mismatch");
        Listener listener(*h.camera_follow);ChapterActorControlSaveRestoreRuntime runtime(h,listener);
        return h.controller.RestoreSavedConfig(s.after_inventory.actor_control,runtime);
    }
};
}
// M17/5 persists the individual lamps, not the three one-shot machines.
// func7001 uses these same triples. Restore only the interaction gate,
// without replaying the tasks, charging inventory or changing the lamps.
static void RestoreOrbInteractions(SceneObjects& objects){
    for(const std::string color:{"red","yellow","blue"}){
        if(objects.IsVisible(color+"Ball01") && objects.IsVisible(color+"Ball02") &&
           objects.IsVisible(color+"Ball03"))
            objects.SetResearch(color,false);
    }
}
void RestoreChapterSavedArenaCache(ChapterHost& h){
    Require(h.arena && h.scene_objects,"saved cache requires actual scene owners");
    const auto& d=h.arena->description;
    for(const auto& entry:h.saved_arena_cache.entries)if(entry.names[0]==d.world && entry.names[1]==(h.arena->runtime_scene.empty()?d.scene:h.arena->runtime_scene)){
        if(!h.minimap)throw std::logic_error("saved cache requires minimap owner");
        for(const auto& child:entry.groups[0]){
            if(std::bit_cast<std::int32_t>(child.id)<0)continue;
            const auto name=Text(child.document.Root(),"valName");
            try{
                if(!h.scene_objects->ApplySavedState(name,child.id,child.document))throw std::runtime_error("object missing from original scene");
            }catch(const std::exception& e){throw std::runtime_error("saved GOB "+name+": "+e.what());}
        }
        if(d.world=="M17" && d.scene=="5")RestoreOrbInteractions(*h.scene_objects);
        h.minimap->RestoreSaveSnapshot(entry.minimap_header,entry.minimap_elements);
        h.trace<<"saved ArenaCache restored "<<d.world<<'/'<<d.scene<<" GOB="<<entry.groups[0].size()<<std::endl;
        return;
    }
}
void LoadChapterSave(ChapterHost& h,const std::filesystem::path& root,std::int32_t slot){
    const auto db=ReadGameplayDatabasePackage(h.game_data);const auto player_data=ReadOriginalPlayerData(db);
    auto snapshot=ReadGameSaveSnapshot(root,slot,db.properties,player_data.equipment);
    Require(snapshot.save_layers.world=="pal4.base","save belongs to a different base world");
    try{
        h.trace<<"save preflight passed slot="<<slot<<std::endl;
        InitializeChapterGameSession(h);EnsureChapterInventory(h);h.game_services->prepare_players();
        chapter_vitals::restore(h,snapshot.save_layers,snapshot.after_inventory.player_manager);
        Runtime runtime(h,snapshot,slot);
        if(!GameSaveReader::LoadSlot(slot,false,nullptr,nullptr,runtime))throw std::runtime_error("original save initializer returned failure");
        // Original WorldLoadingState enters Scene after the reader restores
        // ActorControl, so WorldState::Enter can publish portrait visibility.
        // ChapterHost already entered its dispatch state during bootstrap.
        // Send the same HUD event now that the restored controller is live.
        if(h.controller.OriginalState().words[0]!=0u)
            h.scene_ui.OnWorldActorEvent(true);
        if(h.global_settings)h.global_settings->SetWord(24u,h.settings.movie_flags);
        h.trace<<"save loaded slot="<<slot<<" scene="<<h.arena->description.world<<'/'<<h.arena->description.scene
               <<" leader="<<h.players.Leader()<<" controller_enabled="<<h.controller.State().enabled
               <<" hud_visible="<<h.scene_ui.hud_visible<<" without NewGame"<<std::endl;
    }catch(...){StopGame(h);throw;}
}
}
