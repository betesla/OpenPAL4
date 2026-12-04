#include "media/media.h"
#include "core/resources/package.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
class Missing final : public IScriptContextServices {
    ScriptResponse Invoke(const ScriptRequest&) override {throw std::logic_error("unexpected service");}
};
void Check(bool value){if(!value)throw std::runtime_error("original scene music contract failed");}
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original script.cpk path");
        std::ifstream input(argv[1],std::ios::binary);if(!input)throw std::runtime_error("cannot open script.cpk");
        PackageReader package(input);const auto bytes=package.Read("Music.csb");
        ScriptGlobals globals{};Missing missing;MediaServices media(missing,1);
        media.RestoreSceneMusic("M07","9",globals,bytes);
        const auto ninth=media.TakeCommand();
        Check(ninth && ninth->kind==MediaKind::play_music && !ninth->requires_completion && ninth->music.member=="p04.mp3" && ninth->music.fade_in_seconds==3.0f);
        media.CompleteBackgroundMusic(1,ninth->id,true);
        Check(media.MusicStarted()==1 && media.MusicOperation()==ninth->id);
        media.RestoreSceneMusic("M07","1",globals,bytes);
        const auto stop=media.TakeCommand();const auto entrance=media.TakeCommand();
        Check(stop && stop->kind==MediaKind::stop_music && stop->target_music_operation==ninth->id);
        Check(entrance && entrance->kind==MediaKind::play_music && entrance->music.member=="p09.mp3");
        media.CompleteBackgroundMusic(1,entrance->id,true);
        Check(media.MusicStarted()==2 && !media.TakeCommand());
        // A real saved scene track must resume after a script one-shot ends.
        Check(media.Invoke({{1,1},ScriptCall{127,0,{std::string("P23"),std::int32_t(1),0.0f,2.5f}}}).suspend);
        const auto once=media.TakeCommand();Check(once && once->music.member=="p23.mp3" && !once->music.loop);
        Check(media.Complete(1,once->id,true).has_value());
        media.MusicTrackFinished(1,once->id);
        const auto finished_stop=media.TakeCommand();const auto restored=media.TakeCommand();
        Check(finished_stop && finished_stop->kind==MediaKind::stop_music && finished_stop->target_music_operation==once->id);
        Check(restored && restored->kind==MediaKind::play_music && !restored->requires_completion && restored->music.member=="p09.mp3" && restored->music.loop && restored->music.fade_in_seconds==3.0f);
        media.CompleteBackgroundMusic(1,restored->id,true);
        media.MusicTrackFinished(1,once->id);Check(!media.TakeCommand());
        media.StartCombatMusic("M07","1",globals,bytes);
        const auto combat_stop=media.TakeCommand();
        Check(combat_stop && combat_stop->kind==MediaKind::stop_music && combat_stop->target_music_operation==restored->id && combat_stop->music_stop_seconds==1.0f);
        const auto combat=media.TakeCommand();
        if(combat)Check(combat->kind==MediaKind::play_music && !combat->music.member.empty() && combat->music.fade_in_seconds==0.0f);
        std::cout<<"original M07 music scene branches and playback queue passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
