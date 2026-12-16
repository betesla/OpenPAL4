#include "sound_events.h"
#include "core/combat/combat_end_sound_events.h"
#include "core/combat/combat_end_sound_playback.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/session/game_session.h"
#include "core/session/field_battle_music.h"
#include "core/session/scene_music.h"
#include "core/scene/application_states.h"
#include "core/combat/combat_runtime_owner.h"
#include "core/resources/game_path.h"
#include "media/media.h"
#include "core/resources/package.h"
#include "media/audio/sound.h"
#include <array>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>

namespace pal4::sdl_game {
struct ChapterCombatSoundEvents::Impl final : ICombatEndSoundRuntime {
    portable::ChapterHost& host;portable::ChapterCombatSystemOwner& system;NativeScriptEventRouter& router;
    std::array<std::uint32_t,4> image{};std::map<std::uint32_t,std::string> texts;
    std::uint32_t token{},next{1},event{},output{};bool dispatching{};
    static constexpr std::uint32_t output_token=0xee000000u,scene_token=0xee000010u;
    Impl(portable::ChapterHost& h,portable::ChapterCombatSystemOwner& s,NativeScriptEventRouter& r):host(h),system(s),router(r){
        if(!host.game_media || !host.sound_services)throw std::logic_error("Combat sound requires live music and sound owners");
        if(system.ReadWord(system.Token()+420u))throw std::logic_error("Combat sound member already occupied");
        try {std::size_t i{};for(const auto& binding:CombatEndSoundEvents::Bindings()){
            const auto key=router.Key(binding.name);
            image[i*2]=router.Subscribe(key,binding.mode,[this,fn=binding.callback](auto payload){Invoke(fn,payload);});image[i*2+1]=key;++i;
        }
        token=system.Memory().MapBorrowedBytes(std::as_writable_bytes(std::span{image}));
        system.WriteWord(system.Token()+420u,token);
        } catch(...) {Close();throw;}
    }
    ~Impl(){Close();}
    void Close() noexcept {
        for(unsigned i=0;i<2;++i){if(image[i*2])(void)router.Unsubscribe(image[i*2]);image[i*2]=0;}
        if(token){if(system.ReadWord(system.Token()+420u)==token)system.WriteWord(system.Token()+420u,0);system.Memory().UnmapBorrowed(token);token=0;}
    }
    void Invoke(std::uint32_t fn,std::uint32_t payload){
        if(dispatching)throw std::logic_error("Combat sound event reentered");
        struct Guard{Impl& p;~Guard(){p.event=0;p.dispatching=false;}} guard{*this};dispatching=true;event=payload;
        if(fn==0x579bd0u)(void)CombatEndSoundPlayback::OnBattleEnd(payload,*this);
        else {
            if(!payload)throw std::invalid_argument("Combat over requires result payload");
            // Use the live quick-combat mode, not the user's preference:
            // encounters can force the normal combat presentation.
            const bool quick=IsCombatSystemInactive(system.Token());
            if(host.monster_gameplay && host.monster_gameplay->FieldMusic().OnResult(ReadWord(payload),quick,
                [&](const portable::MusicBookmark& bookmark){
                    portable::RestoreChapterSceneMusic(host,bookmark);
                    host.trace<<"field victory scene music operation="<<host.game_media->MusicOperation()<<std::endl;
                }))return;
            (void)CombatEndSoundPlayback::OnMusicCue(payload,*this);
        }
    }
    std::string Text(std::uint32_t id){
        if(id==system.Token()+452u)return system.ReadTextProperty(id).value;
        if(id==scene_token){
            if(!host.application_states)throw std::logic_error("Combat sound needs the live application");
            auto& combat=host.application_states->CombatComposition().Combat();
            if(!combat.WorldLoaded())throw std::logic_error("Combat sound needs the live CombatWorld");
            const auto lease=combat.BorrowWorld();
            return std::string(lease.Area());
        }
        return texts.at(id);
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==system.Token()+460u)return static_cast<std::uint32_t>(system.ReadTextProperty(system.Token()+452u).value.size());
        if(address==system.Token()+128u)return scene_token;
        if(event && address==event)return system.Memory().ReadDword(event);
        for(const auto& [id,text]:texts)if(address==id+8u)return static_cast<std::uint32_t>(text.size());
        throw std::out_of_range("Combat sound read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {if(a!=output_token)throw std::invalid_argument("Combat sound output");output=v;}
    std::uint32_t CombatSystemInstance() override{return system.Token();}
    bool IsCombatSystemInactive(std::uint32_t id) override {if(id!=system.Token())throw std::invalid_argument("Combat sound system");return system.ReadByte(id+516u)!=0;}
    std::uint32_t BackgroundMusicPlayer() override{return 1u;}
    void FadeInSpecialMusic(std::uint32_t,std::uint32_t id,float seconds,std::uint32_t mode) override {host.game_media->PlaySpecialMusic(Text(id),seconds,mode!=0);}
    void RestoreNormalMusic(std::uint32_t,std::uint32_t id) override {
        if(!host.arena)throw std::logic_error("Combat music requires Scene arena");
        std::ifstream input(portable::ResolveOriginalPath(host.game_data+"/script.cpk"),std::ios::binary);
        if(!input)throw std::runtime_error("Combat music script package is missing");
        portable::PackageReader package(input);const auto bytes=package.Read("music.csb");
        host.game_media->StartCombatMusic(Text(id),host.arena->description.scene,host.game_globals,bytes);
    }
    std::uint32_t CreateText(std::string_view value) override {if(next>=0x100000u)throw std::overflow_error("Combat sound text tokens exhausted");const auto id=0xef000000u+next++*16u;texts.emplace(id,value);return id;}
    void AppendText(std::uint32_t destination,std::uint32_t source) override {texts.at(destination)+=Text(source);}
    std::uint32_t ReleaseText(std::uint32_t id) override {if(texts.erase(id)!=1)throw std::invalid_argument("Combat sound text");return 0;}
    std::uint32_t AudioManagerInstance() override{return 1;}
    std::uint32_t TemporaryOutputSlot() override{return output_token;}
    void PlayAudio(std::uint32_t,std::uint32_t slot,std::uint32_t path,std::uint32_t mode) override {
        const auto original=Text(path);constexpr std::string_view prefix="gamedata\\palSound\\";
        if(!original.starts_with(prefix))throw std::invalid_argument("Combat sound path");
        WriteWord(slot,host.sound_services->PlayEffectSample("gamedata\\PALSound\\"+original.substr(prefix.size()),mode!=0));
    }
};
ChapterCombatSoundEvents::ChapterCombatSoundEvents(portable::ChapterHost& h,portable::ChapterCombatSystemOwner& s,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(h,s,r)){}
ChapterCombatSoundEvents::~ChapterCombatSoundEvents()=default;
}
