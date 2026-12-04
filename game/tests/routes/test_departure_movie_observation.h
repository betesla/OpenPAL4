#pragma once
#include "test_story_inputs.h"
#include "../../media/video/movie_events.h"
#include <algorithm>
#include <span>

namespace pal4::sdl_game {
// Read-only evidence for the final movie. Outcomes from another operation or
// generation cannot complete this one; an explicit skip never proves EOF.
class TestDepartureMovieObservation {
    std::uint64_t sequence_{}, generation_{}, operation_{};
    bool requested_{},started_{};
    StoryMovieOutcome outcome_{};
public:
    void Observe(std::span<const MovieEvent> events){
        for(const auto& event:events){
            if(event.sequence<=sequence_)continue;
            sequence_=event.sequence;
            std::string name=event.member;
            std::replace(name.begin(),name.end(),'\\','/');
            name=name.substr(name.find_last_of('/')==std::string::npos?0:name.find_last_of('/')+1);
            for(auto& c:name)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');
            if(name!="pal4b.bik")continue;
            if(event.kind==MovieEventKind::requested){
                requested_=true;generation_=event.generation;operation_=event.operation;
                started_=false;outcome_=StoryMovieOutcome::none;
            }else if(requested_ && generation_==event.generation && operation_==event.operation){
                if(event.kind==MovieEventKind::started)started_=true;
                else if(event.kind==MovieEventKind::completed)outcome_=StoryMovieOutcome::completed;
                else if(event.kind==MovieEventKind::skipped)outcome_=StoryMovieOutcome::skipped;
                else if(event.kind==MovieEventKind::failed || event.kind==MovieEventKind::cancelled)outcome_=StoryMovieOutcome::failed;
            }
        }
    }
    bool Started()const noexcept{return started_;}
    StoryMovieOutcome Outcome()const noexcept{return outcome_;}
};
}
