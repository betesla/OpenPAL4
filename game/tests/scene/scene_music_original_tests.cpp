#include "media/media.h"
#include "core/session/field_battle_music.h"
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
        // In Chen Zhou the original Q04_MUSIC exits early at night. Do not
        // carry the daytime song across, or treat missing BGM as muted SFX.
        for (const auto night : {"Q04CY", "Q04HY"}) {
            MediaServices city(missing,8);
            city.RestoreSceneMusic("Q04","Q04C",globals,bytes);
            const auto day=city.TakeCommand();
            Check(day && day->kind==MediaKind::play_music && day->music.member=="p10.mp3");
            city.CompleteBackgroundMusic(8,day->id,true);
            city.RestoreSceneMusic("Q04",night,globals,bytes);
            const auto stop=city.TakeCommand();
            Check(stop && stop->kind==MediaKind::stop_music && stop->target_music_operation==day->id);
            Check(!city.TakeCommand());
        }
        // Music.csb defines M02A/M02C_COMBAT_MUSIC, not M02_COMBAT_MUSIC.
        for (const auto arena : {"M02A", "M02C"}) {
            MediaServices encounter(missing,9);
            encounter.RestoreSceneMusic("M02","1",globals,bytes);
            const auto field=encounter.TakeCommand();
            Check(field && field->kind==MediaKind::play_music && field->music.member=="p04.mp3");
            encounter.CompleteBackgroundMusic(9,field->id,true);
            encounter.StartCombatMusic(arena,"1",globals,bytes);
            const auto stop=encounter.TakeCommand();
            const auto battle=encounter.TakeCommand();
            Check(stop && stop->kind==MediaKind::stop_music && stop->target_music_operation==field->id);
            Check(battle && battle->kind==MediaKind::play_music && battle->music.member=="p38.mp3" && battle->music.loop);
            Check(!encounter.TakeCommand());
        }
        std::cout<<"Q04 day to night silence and M02A/M02C combat music passed\n";
        // Identical field encounter and bookmark, different combat modes.
        // The normal victory cue must run even when resume is enabled.
        struct Case {
            bool field,enabled,quick;
            unsigned result;
            MusicBookmark bookmark;
            bool early;
            unsigned expected_ms;
        };
        for(const Case& test:{
            Case{true,true,false,1,{"p03.mp3",17432},false,17432},
            Case{true,true,false,1,{},false,0},
            Case{true,true,true,1,{"p03.mp3",17432},true,17432},
            Case{true,true,true,1,{"p04.mp3",17432},true,0},
            Case{true,true,true,1,{},true,0},
            Case{true,false,true,1,{"p03.mp3",17432},false,0},
            Case{true,false,false,1,{"p03.mp3",17432},false,0},
            Case{false,true,false,1,{"p03.mp3",17432},false,0},
            Case{false,true,true,1,{"p03.mp3",17432},false,0},
            Case{true,true,true,2,{"p03.mp3",17432},false,17432},
            Case{true,true,true,0,{"p03.mp3",17432},false,17432}}){
            MediaServices encounter(missing,7);
            encounter.RestoreSceneMusic("M01","1",globals,bytes);
            const auto field=encounter.TakeCommand();
            Check(field && field->music.member=="p03.mp3" && !field->music.start_ms);
            encounter.CompleteBackgroundMusic(7,field->id,true);
            int captures=0,restores=0;
            encounter.BindMusicStopTransport(&encounter,[&]{++captures;return test.bookmark;},false);
            Check(!encounter.MusicStopTransportAvailable());
            FieldBattleMusic battle;
            if(test.field)battle.Begin(test.enabled,&encounter);
            Check(captures==(test.field && test.enabled ? 1 : 0));
            auto restore=[&](const MusicBookmark& bookmark){
                ++restores;
                encounter.RestoreSceneMusic("M01","1",globals,bytes,bookmark);
            };
            encounter.StartCombatMusic("M01","1",globals,bytes);
            auto nextMusic=[&]{
                const auto halt=encounter.TakeCommand();
                Check(halt && halt->kind==MediaKind::stop_music);
                const auto play=encounter.TakeCommand();
                Check(play && play->kind==MediaKind::play_music);
                encounter.CompleteBackgroundMusic(7,play->id,true);
                return play->music;
            };
            Check(!nextMusic().start_ms);
            const bool handled=battle.OnResult(test.result,test.quick,restore);
            Check(handled==test.early);
            if(!handled){
                const auto cue=test.result==0 ? "wa16.mp3" : "wa15.mp3";
                encounter.PlaySpecialMusic(cue,0,true);
                const auto result=nextMusic();
                Check(result.member==cue && !result.start_ms && restores==0 && !encounter.TakeCommand());
                battle.OnReturn(restore);
            }
            const auto scene=nextMusic();
            Check(scene.member=="p03.mp3" && scene.loop && scene.start_ms==test.expected_ms);
            if(handled){
                const auto playing=encounter.MusicOperation();
                Check(battle.OnResult(test.result,test.quick,restore)); // duplicate event cannot restart it
                battle.OnReturn(restore);
                Check(playing==encounter.MusicOperation() && !encounter.TakeCommand());
            }
            Check(restores==1);
            battle={};
            Check(!battle.OnResult(1,true,restore)); // next scripted fight in the same arena
            encounter.UnbindMusicStopTransport(&encounter);
            Check(!encounter.CaptureFieldMusic().position_ms);
            encounter.RestoreSceneMusic("M01","1",globals,bytes,test.bookmark);
            Check(!encounter.TakeCommand());
        }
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
        for(int mode : {1,0}) {
            MediaServices cave(missing,2);
            cave.BindMusicStopTransport(&cave);
            cave.ResetForSaveLoad();
            cave.RestoreSceneMusic("M01","1",globals,bytes);
            const auto scene=cave.TakeCommand();
            Check(scene && scene->music.member=="p03.mp3" && scene->music.loop);
            cave.CompleteBackgroundMusic(2,scene->id,true);
            cave.RestoreSceneMusic("M01","1",globals,bytes);
            Check(!cave.TakeCommand());
            Check(cave.Invoke({{2,1},ScriptCall{127,0,{std::string("P24"),std::int32_t(2),0.f,0.f}}}).suspend);
            const auto story=cave.TakeCommand();
            Check(story && story->music.member=="p24.mp3" && story->music.on_script_finish);
            Check(cave.Complete(2,story->id,true).has_value());
            Check(!cave.Invoke({{2,2},ScriptCall{128,0,{std::int32_t(mode),2.5f}}}).suspend);
            if(mode==1) {
                const auto threshold=cave.TakeCommand();
                Check(threshold && threshold->music_stop_mode==1 && threshold->target_music_operation==story->id);
                Check(!cave.TakeCommand());
                cave.MusicTrackFinished(2,story->id);
            }
            const auto fade=cave.TakeCommand();
            Check(fade && fade->kind==MediaKind::stop_music && fade->target_music_operation==story->id &&
                  fade->music_stop_seconds==2.5f);
            const auto normal=cave.TakeCommand();
            Check(normal && normal->music.member=="p03.mp3" && normal->music.loop &&
                  normal->music.fade_in_seconds==3.f && !normal->requires_completion);
            cave.CompleteBackgroundMusic(2,normal->id,true);
            cave.MusicTrackFinished(2,story->id);
            Check(!cave.TakeCommand());
        }
        std::cout<<"M01 P03 -> P24 -> P03 threshold and direct restoration passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
