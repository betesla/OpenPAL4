#include "media/media.h"
#include "core/saves/settings.h"
#include <iostream>
#include <stdexcept>
#include <bit>
#include <limits>
using namespace pal4::portable;
void Check(bool value){if(!value)throw std::runtime_error("media contract failed");}
struct Missing:IScriptContextServices {
    ScriptResponse Invoke(const ScriptRequest&) override {throw std::runtime_error("unbound service");}
};
int main() {
    try {
        Missing missing;ScriptGlobals globals{};ScriptStack stack(globals);MediaServices media(missing,9);
        stack.Compile("movie",R"(void Main(){giScriptMusicPause();giPlayMovie("1A.bik");giPlayMovie("PAL4A.bik");giScriptMusicResume();global_mvar=123;})");
        stack.Push("movie","void Main()",media);
        Check(stack.Tick(0)==ScriptState::suspended && !media.Complete(9,1,true));
        const auto pause=*media.TakeCommand();Check(pause.kind==MediaKind::pause_music && !media.TakeCommand());
        Check(!media.Complete(8,pause.id,true) && !media.Complete(9,pause.id+1,true));
        Check(stack.Tick(100)==ScriptState::suspended && globals[0]==0);
        auto result=media.Complete(9,pause.id,true);Check(result && media.MusicPaused() && stack.Complete(result->token));
        Check(!media.Complete(9,pause.id,true) && stack.Tick(0)==ScriptState::suspended);
        const auto first=*media.TakeCommand();Check(first.kind==MediaKind::movie && first.movie=="1A.bik");
        Check(stack.Tick(10000)==ScriptState::suspended && media.MoviesCompleted()==0);
        result=media.Complete(9,first.id,true);Check(result && stack.Complete(result->token));
        Check(stack.Tick(0)==ScriptState::suspended && media.MoviesCompleted()==1);
        const auto second=*media.TakeCommand();Check(second.movie=="PAL4A.bik" && second.id>first.id);
        Check(!media.Complete(9,first.id,true));
        result=media.Complete(9,second.id,true);Check(result && stack.Complete(result->token));
        Check(stack.Tick(0)==ScriptState::suspended && media.MoviesCompleted()==2);
        const auto resume=*media.TakeCommand();Check(resume.kind==MediaKind::resume_music);
        result=media.Complete(9,resume.id,true);Check(result && stack.Complete(result->token) && !media.MusicPaused());
        Check(stack.Tick(0)==ScriptState::finished && globals[0]==123);stack.Clear();

        {
            struct Store final:ISettingsStore {
                Settings saved{};
                Settings Load() override{return saved;}
                void Save(const Settings& settings) override{saved=settings;}
            } store;
            Settings settings{0x3ffu};
            unsigned rounds{};
            SettingsServices services(missing,settings,store,{},[&]{++rounds;});
            MediaServices ending(services,17);
            stack.Compile("ending",R"(void Main(){
                giAddRoundTimes(); global_mvar=170000;
                giPlayMovieFinal("End2.bik");
                giOpenMovieFlag(10); giOpenMovieFlag(11); giOpenMovieFlag(12);
            })");
            const auto context=*stack.Push("ending","void Main()",ending);
            Check(stack.Tick(0)==ScriptState::suspended && globals[0]==170000 && rounds==1 &&
                  settings.movie_flags==0x3ffu && stack.HasActiveContext(context));
            const auto command=*ending.TakeCommand();
            Check(command.kind==MediaKind::movie && command.movie=="End2.bik");
            const auto completion=ending.Complete(17,command.id,true);
            Check(completion && completion->token.context==context && stack.Complete(completion->token));
            Check(stack.Tick(0)==ScriptState::finished && rounds==1 && ending.MoviesCompleted()==1 &&
                  !stack.HasActiveContext(context) && store.saved.movie_flags==0x1fffu);
            stack.Clear();
        }

        {
            globals.fill(0);MediaServices skipped(missing,12);stack.Push("movie","void Main()",skipped);stack.Tick(0);
            Check(!skipped.SkipMovie(12,1));const auto p=*skipped.TakeCommand();
            Check(!skipped.SkipMovie(12,p.id) && skipped.Waiting() && skipped.MoviesSkipped()==0);
            auto ack=skipped.Complete(12,p.id,true);Check(ack && stack.Complete(ack->token));stack.Tick(0);
            const auto clip=*skipped.TakeCommand();Check(!skipped.SkipMovie(11,clip.id) && !skipped.SkipMovie(12,clip.id+1));
            ack=skipped.SkipMovie(12,clip.id);Check(ack && ack->error.empty() && stack.Complete(ack->token));
            Check(skipped.MoviesSkipped()==1 && skipped.MoviesCompleted()==0 && !skipped.SkipMovie(12,clip.id));
            Check(stack.Tick(0)==ScriptState::suspended);const auto next=*skipped.TakeCommand();Check(next.movie=="PAL4A.bik");
            ack=skipped.Complete(12,next.id,true);Check(ack && stack.Complete(ack->token));stack.Tick(0);
            const auto resume=*skipped.TakeCommand();ack=skipped.Complete(12,resume.id,true);Check(ack && stack.Complete(ack->token));
            Check(stack.Tick(0)==ScriptState::finished && globals[0]==123 && skipped.MoviesCompleted()==1 && skipped.MoviesSkipped()==1);stack.Clear();
        }
        globals.fill(0);MediaServices failed(missing,10);stack.Push("movie","void Main()",failed);stack.Tick(0);
        const auto operation=*failed.TakeCommand();
        Check(operation.id==pause.id && !failed.Complete(9,operation.id,true));
        result=failed.Complete(10,operation.id,false,"decoder unavailable");
        Check(result && stack.Complete(result->token,result->error));
        Check(stack.Tick(0)==ScriptState::failed && globals[0]==0 && stack.Error()=="decoder unavailable");stack.Clear();
        stack.Push("movie","void Main()",failed);stack.Tick(0);const auto cancelled=*failed.TakeCommand();
        failed.Cancel();Check(!failed.Waiting() && !failed.Complete(10,cancelled.id,true));stack.Clear();
        for(const auto* name:{"../movie.bik","C:movie.bik","a/b.bik","movie.mp4",".bik"}) {
            bool rejected=false;
            try{failed.Invoke({{1,1},ScriptCall{297,0,{std::string(name)}}});}
            catch(const std::invalid_argument&){rejected=true;}Check(rejected);
        }
        globals.fill(0);MediaServices music(missing,11);
        stack.Compile("bgm",R"(void Main(){giScriptMusicPlay("P23",2,0.0f,2.5f);global_mvar=17;})");
        stack.Push("bgm","void Main()",music);Check(stack.Tick(0)==ScriptState::suspended);
        const auto song=*music.TakeCommand();
        Check(song.kind==MediaKind::play_music && song.music.member=="p23.mp3" && song.music.loop);
        Check(song.music.on_script_finish);
        Check(song.music.fade_in_seconds==0 && song.music.fade_out_seconds==1 && song.music.restore_fade_bits==0x40200000u);
        Check(music.MusicStarted()==0 && music.MusicTrack().empty() && !music.Complete(10,song.id,true));
        Check(stack.Tick(10)==ScriptState::suspended && globals[0]==0);
        result=music.Complete(11,song.id,true);Check(result && stack.Complete(result->token));
        Check(music.MusicStarted()==1 && music.MusicTrack()=="P23" && music.MusicOperation()==song.id);
        Check(stack.Tick(0)==ScriptState::finished && globals[0]==17);stack.Clear();
        {
            MediaServices unsupported(missing,16);bool rejected=false;
            try{unsupported.Invoke({{19,1},ScriptCall{128,0,{std::int32_t(1),2.5f}}});}
            catch(const std::runtime_error&){rejected=true;}
            Check(rejected && !unsupported.Waiting() && !unsupported.TakeCommand());
            const int owner{},replacement{};unsupported.BindMusicStopTransport(&owner);
            unsupported.UnbindMusicStopTransport(&replacement);
            Check(unsupported.MusicStopTransportAvailable());
            unsupported.UnbindMusicStopTransport(&owner);
            Check(!unsupported.MusicStopTransportAvailable());
        }
        {
            MediaServices stopped(missing,13);
            stopped.BindMusicStopTransport(&stopped);
            Check(stopped.Invoke({{20,1},ScriptCall{127,0,{std::string("P23"),std::int32_t(2),0.0f,2.5f}}}).suspend);
            const auto started=*stopped.TakeCommand();
            Check(stopped.Complete(13,started.id,true).has_value());
            const ScriptCall threshold{128,0,{std::int32_t(1),2.5f}};
            Check(!stopped.Invoke({{20,2},threshold}).suspend && !stopped.Waiting());
            const auto stop=*stopped.TakeCommand();
            Check(stop.kind==MediaKind::stop_music && !stop.requires_completion &&
                  stop.target_music_operation==started.id && stop.music_stop_mode==1 &&
                  stop.music_stop_threshold_bits==0x40200000u &&
                  !stopped.TakeCommand() && !stopped.Complete(13,stop.id,true));
            stopped.MusicTrackFinished(12,started.id);
            Check(!stopped.TakeCommand());
            stopped.MusicTrackFinished(13,started.id+1);
            Check(!stopped.TakeCommand());
            stopped.MusicTrackFinished(13,started.id);
            const auto callback_stop=*stopped.TakeCommand();
            Check(callback_stop.kind==MediaKind::stop_music && !callback_stop.requires_completion &&
                  callback_stop.target_music_operation==started.id && callback_stop.music_stop_mode==0 &&
                  callback_stop.music_stop_seconds==2.5f && !stopped.TakeCommand());
            MediaServices modes(missing,14);
            modes.BindMusicStopTransport(&modes);
            Check(modes.Invoke({{21,1},ScriptCall{127,0,{std::string("P23"),std::int32_t(2),0.0f,2.5f}}}).suspend);
            const auto mode_song=*modes.TakeCommand();Check(modes.Complete(14,mode_song.id,true).has_value());
            Check(!modes.Invoke({{21,2},ScriptCall{128,0,{std::int32_t(2),4.0f}}}).suspend &&
                  !modes.TakeCommand());
            Check(!modes.Invoke({{21,3},ScriptCall{128,0,{std::int32_t(0),0.5f}}}).suspend);
            const auto fade=*modes.TakeCommand();
            Check(fade.kind==MediaKind::stop_music && !fade.requires_completion &&
                  fade.target_music_operation==mode_song.id && fade.music_stop_mode==0 &&
                  fade.music_stop_seconds==0.5f && !modes.Waiting());
        }
        {
            MediaServices ordered(missing,15);
            ordered.BindMusicStopTransport(&ordered);
            Check(ordered.Invoke({{22,1},ScriptCall{127,0,{std::string("P23"),std::int32_t(2),0.0f,2.5f}}}).suspend);
            const auto old_song=*ordered.TakeCommand();Check(ordered.Complete(15,old_song.id,true).has_value());
            Check(!ordered.Invoke({{22,2},ScriptCall{128,0,{std::int32_t(1),2.5f}}}).suspend);
            Check(ordered.Invoke({{22,3},ScriptCall{127,0,{std::string("P24"),std::int32_t(2),0.0f,2.5f}}}).suspend);
            const auto old_stop=*ordered.TakeCommand();const auto replacement=*ordered.TakeCommand();
            Check(old_stop.kind==MediaKind::stop_music && old_stop.target_music_operation==old_song.id &&
                  replacement.kind==MediaKind::play_music && replacement.id>old_stop.id);
            Check(ordered.Complete(15,replacement.id,true).has_value() &&
                  ordered.MusicOperation()==replacement.id);
        }
        const ScriptCall nextSong{127,0,{std::string("P24.MP3"),std::int32_t(2),0.5f,1.5f}};
        Check(music.Invoke({{8,1},nextSong}).suspend);const auto fading=*music.TakeCommand();
        Check(fading.music.member=="p24.mp3" && fading.music.fade_in_seconds==0.5f && fading.music.restore_fade_bits==std::bit_cast<std::uint32_t>(1.5f));
        Check(music.Complete(11,fading.id,false,"missing package") && music.MusicTrack()=="P23" && music.MusicStarted()==1);
        Check(!music.Invoke({{8,2},ScriptCall{127,0,{std::string(),std::int32_t(2),0.0f,3.0f}}}).suspend && !music.TakeCommand());
        for(const auto* name:{"../track","C:track","a/b",".track"}) {
            bool rejected=false;try{music.Invoke({{8,3},ScriptCall{127,0,{std::string(name),std::int32_t(2),0.0f,2.5f}}});}
            catch(const std::invalid_argument&){rejected=true;}Check(rejected);
        }
        bool rejected=false;try{music.Invoke({{8,4},ScriptCall{127,0,{std::string("P23"),std::int32_t(2),std::numeric_limits<float>::infinity(),2.5f}}});}
        catch(const std::invalid_argument&){rejected=true;}Check(rejected);
        Check(music.Invoke({{8,5},ScriptCall{127,0,{std::string("P23"),std::int32_t(1),0.0f,2.5f}}}).suspend);
        const auto once=*music.TakeCommand();Check(!once.music.loop && once.music.on_script_finish);
        Check(music.Complete(11,once.id,true).has_value());
        music.Invoke({{8,6},nextSong});const auto cancelledMusic=*music.TakeCommand();music.Cancel();
        Check(!music.Complete(11,cancelledMusic.id,true) && music.MusicOperation()==0);
        std::cout<<"media platform acknowledgement, exact continuation, generation, cancellation and failure contracts passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
