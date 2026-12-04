#include "test_departure_movie_observation.h"
#include <cassert>
#include <vector>
using namespace pal4::sdl_game;
int main(){
    TestDepartureMovieObservation observer;
    std::vector<MovieEvent> events{{1,7,2,MovieEventKind::requested,"VideoA\\Pal4B.bik",{}},
        {2,7,2,MovieEventKind::started,"Pal4B.bik",{}},
        {3,8,2,MovieEventKind::completed,"Pal4B.bik",{}},
        {4,7,3,MovieEventKind::completed,"Pal4B.bik",{}},
        {5,7,2,MovieEventKind::completed,"Pal4A.bik",{}}};
    observer.Observe(events);assert(observer.Started() && observer.Outcome()==StoryMovieOutcome::none);
    events.push_back({6,7,2,MovieEventKind::skipped,"Pal4B.bik","user"});observer.Observe(events);
    assert(observer.Outcome()==StoryMovieOutcome::skipped);
    events.push_back({7,7,9,MovieEventKind::requested,"pal4b.bik",{}});observer.Observe(events);
    assert(!observer.Started() && observer.Outcome()==StoryMovieOutcome::none);
    events.push_back({8,7,9,MovieEventKind::failed,"pal4b.bik","prepare error"});observer.Observe(events);
    assert(observer.Outcome()==StoryMovieOutcome::failed);
}
