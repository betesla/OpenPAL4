#pragma once
#include "native_smoke_observation.h"
#include "ui/game/dialog.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>
namespace pal4::rmlui::test {
// Real archive -> source EVF -> original scene scripts/dialogue -> poetry/movie.
// The outdoor doorway may use an explicit source-geometry placement fixture.
class NativePoetryStorySmoke final {
    enum class Stage{cabin,outdoor,story,poem,movie,returned};
    Stage stage_{};unsigned started_{},due_{},sample_{},held_{},steps_{},poem_frames_{},settled_{},confirm_{},skips_{};
    unsigned wait_context_{};bool prepared_{},poem_seen_{},movie_seen_{};
    std::array<float,3> origin_{};std::array<std::array<float,2>,4> deltas_{};
    std::set<std::uint64_t> captions_;std::set<unsigned> lines_;
    static constexpr std::array<unsigned,4> keys{'W','A','S','D'};
    static constexpr std::array<unsigned,4> scans{17,30,31,32};
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    void Stop(HWND window){if(held_){const auto i=held_-1;Check(PostMessageW(window,WM_KEYUP,keys[i],0xc0000001u|(scans[i]<<16)),"poetry route movement release");held_=0;}}
    void Reset(HWND window){Stop(window);sample_=0;steps_=0;deltas_={};}
    void Move(const NativeSmokeObservation& o,unsigned frame){
        if(held_){if(frame<due_)return;const auto i=held_-1;Stop(o.window);if(sample_<4){deltas_[i]={o.poetry_story_position[0]-origin_[0],o.poetry_story_position[2]-origin_[2]};++sample_;}due_=frame+2;return;}
        if(frame<due_)return;
        unsigned direction=sample_;
        if(sample_>=4){
            float best=-1e30f;direction=0;
            for(unsigned i=0;i<4;++i){const auto d=deltas_[i];const float length=std::hypot(d[0],d[1]);if(length<.01f)continue;
                const float score=(d[0]*(o.poetry_story_goal[0]-o.poetry_story_position[0])+d[1]*(o.poetry_story_goal[2]-o.poetry_story_position[2]))/length;
                if(score>best){best=score;direction=i;}}
            Check(best>-1e29f,"poetry route has no observed ordinary movement");
        }
        Check(++steps_<160,"poetry route did not cross its actual source EVF");
        origin_=o.poetry_story_position;
        Check(PostMessageW(o.window,WM_KEYDOWN,keys[direction],1u|(scans[direction]<<16)),"poetry route ordinary movement");
        held_=direction+1;due_=frame+(sample_<4?8u:12u);
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(!started_)started_=frame;
        {std::ofstream p(output/"poetry-story-progress.json");p<<std::setprecision(9)<<"{\"stage\":"<<unsigned(stage_)<<",\"frame\":"<<frame<<",\"world\":"<<std::quoted(o.world)<<",\"area\":"<<std::quoted(o.area)<<",\"story\":"<<o.story<<",\"state\":"<<o.game_state<<",\"position\":["<<o.poetry_story_position[0]<<','<<o.poetry_story_position[1]<<','<<o.poetry_story_position[2]<<"],\"goal\":["<<o.poetry_story_goal[0]<<','<<o.poetry_story_goal[1]<<','<<o.poetry_story_goal[2]<<"],\"held\":"<<held_<<",\"samples\":"<<sample_<<",\"poetry\":"<<o.poetry_story_visible<<",\"wait_context\":"<<o.poetry_story_context<<",\"function\":"<<std::quoted(o.poetry_story_function)<<",\"dialogues\":"<<captions_.size()<<'}';}
        Check(frame-started_<10000u,"poetry real story did not reach its original continuation");
        if(o.presentation->TutorialVisible()){Stop(o.window);if(frame%12==0)QueueSmokeKey(o.window,VK_ESCAPE,1);return false;}
        if(o.poetry_story_visible){
            Stop(o.window);Check(o.poetry_story_index==1&&o.poetry_story_context&&o.poetry_story_function=="func2005","original func2005 owns waiting Poetry1");
            if(!poem_seen_){Check(captions_.size()>=19,"real treehouse dialogue precedes Poetry1");wait_context_=o.poetry_story_context;poem_seen_=true;stage_=Stage::poem;capture(output/"story-poetry-open.rgba");}
            Check(o.poetry_story_context==wait_context_,"Poetry1 retains original suspended context");++poem_frames_;
            if(o.poetry_story_paused&&lines_.insert(o.poetry_story_letter).second)capture(output/("story-poetry-line-"+std::to_string(o.poetry_story_letter)+".rgba"));
            return false;
        }
        if(poem_seen_&&stage_==Stage::poem){Check(poem_frames_>1200&&lines_==std::set<unsigned>{7,14,21,28},"natural Poetry1 completes all original line pauses");stage_=Stage::movie;capture(output/"story-poetry-closed.rgba");}
        if(o.bink){
            Stop(o.window);Check(poem_seen_,"original movie follows completed Poetry1");if(!o.poetry_story_movie_frames)return false;
            if(!movie_seen_){movie_seen_=true;capture(output/"story-pal4b.rgba");}
            if(frame%20==0){QueueSmokeKey(o.window,VK_ESCAPE,1);++skips_;}return false;
        }
        if(movie_seen_&&o.scene&&o.game_state==1u&&!o.loading&&o.player_scene_ready&&o.poetry_story_unlocked&&o.hud_ready&&o.world=="M02"&&o.area=="1"&&o.story==20200){
            Check(!o.poetry_story_visible&&!o.poetry_story_context,"original poetry wait retired before next map");
            stage_=Stage::returned;if(++settled_<30)return false;capture(output/"story-m02-return.rgba");
            std::ofstream r(output/"gameplay.json");r<<"{\"status\":\"passed\",\"scope\":\"actual original treehouse Poetry1 and Pal4B continuation\",\"source_story\":11500,\"final_story\":20200,\"dialogues\":"<<captions_.size()<<",\"poetry_frames\":"<<poem_frames_<<",\"line_pauses\":4,\"original_function\":\"func2005\",\"same_wait_context\":true,\"ordinary_movie_escape\":"<<skips_<<",\"bounded_source_doorway_positioning\":true,\"synthetic_sdk_script\":false,\"all_ui_migrated\":false}";
            Check(bool(r),"poetry original-story receipt");return true;
        }
        if(o.dialogue&&o.dialog){Stop(o.window);const auto v=o.dialog->View();if(v.configured){if(captions_.insert(v.id).second){std::ofstream text(output/"poetry-story-dialogue.jsonl",std::ios::app);text<<"{\"id\":"<<v.id<<",\"text\":\"";for(const auto c:v.text){if(c=='\n')text<<"\\n";else if(c=='\r')text<<"\\r";else if(c=='\t')text<<"\\t";else {if(c=='\"'||c=='\\')text<<'\\';text<<c;}}text<<"\"}\n";}
            if(frame%12==0){QueueSmokeKey(o.window,VK_RETURN,28);++confirm_;}}return false;}
        if(o.loading||!o.scene||!o.player_scene_ready||!o.poetry_story_unlocked){Stop(o.window);return false;}
        if(stage_==Stage::cabin){
            Check(o.world=="Q01"&&o.story==11500,"poetry route uses real 11500 archive");
            if(o.area=="N02"){Move(o,frame);return false;}
            Check(o.area=="Q01","cabin actual func1003 returns outdoors");Reset(o.window);stage_=Stage::outdoor;
        }
        if(stage_==Stage::outdoor){
            if(o.area=="N03"){Reset(o.window);stage_=Stage::story;return false;}
            if(!prepared_){Check(bool(o.prepare_poetry_story_crossing),"treehouse source crossing fixture available");o.prepare_poetry_story_crossing();prepared_=true;due_=frame+2;return false;}
            Move(o,frame);
        }
        return false;
    }
};
}
