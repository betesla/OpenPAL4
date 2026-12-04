#include "../../app/combat/sound_events.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/session/game_session.h"
#include "media/media.h"
#include "media/audio/sound.h"
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>
using namespace pal4::portable;
namespace {
struct Next final:IScriptContextServices {ScriptResponse Invoke(const ScriptRequest&) override{throw std::logic_error("unexpected script call");}};
void Check(bool value){if(!value)throw std::runtime_error("Combat sound event contract failed");}
void Word(std::vector<std::uint8_t>& b,std::uint32_t value,unsigned count=4){for(unsigned i=0;i<count;++i)b.push_back(static_cast<std::uint8_t>(value>>(8*i)));}
void Tag(std::vector<std::uint8_t>& b,std::string_view value){b.insert(b.end(),value.begin(),value.end());}
std::vector<std::uint8_t> Wave(){std::vector<std::uint8_t> b;Tag(b,"RIFF");Word(b,40);Tag(b,"WAVEfmt ");Word(b,16);Word(b,1,2);Word(b,1,2);Word(b,22050);Word(b,44100);Word(b,2,2);Word(b,16,2);Tag(b,"data");Word(b,4);Word(b,0);return b;}
}
int main(){try{
    Next next;ChapterHost host;ChapterCombatSystemOwner system;pal4::NativeScriptEventRouter router;
    host.game_media=std::make_unique<MediaServices>(next,1);
    host.sound_services=std::make_unique<SoundServices>(next,1,[](std::string_view path){Check(path=="gamedata\\PALSound\\WA14.wav");return Wave();});
    const auto unrelated=router.Subscribe(router.Key("other"),1,[](auto){});
    {
        pal4::sdl_game::ChapterCombatSoundEvents owner(host,system,router);
        Check(system.ReadWord(system.Token()+420u)!=0);
        system.SetText(pal4::CombatConfigTextSlot::bgm,"P01-1");
        router.Dispatch("combat_prepare",0);
        const auto music=host.game_media->TakeCommand();const auto sound=host.sound_services->TakeCommand();
        Check(music && music->kind==MediaKind::play_music && music->music.member=="p01-1.mp3");
        Check(sound && sound->kind==SoundCommandKind::play && sound->member=="WA14.wav");
        std::uint32_t cue=0;const auto payload=system.Memory().MapBorrowedBytes(std::as_writable_bytes(std::span{&cue,1u}));
        router.Dispatch("combat_over",payload);system.Memory().UnmapBorrowed(payload);
        const auto stop=host.game_media->TakeCommand();const auto victory=host.game_media->TakeCommand();
        Check(stop && stop->kind==MediaKind::stop_music && stop->target_music_operation==music->id);
        Check(victory && victory->kind==MediaKind::play_music && victory->music.member=="wa16.mp3");
        system.WriteByte(system.Token()+516u,1);router.Dispatch("combat_prepare",0);
        Check(!host.game_media->TakeCommand() && !host.sound_services->TakeCommand());
    }
    Check(system.ReadWord(system.Token()+420u)==0 && router.Contains(unrelated));
    router.Dispatch("combat_prepare",0);Check(!host.game_media->TakeCommand());
    std::cout<<"Combat sound events and ownership passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
