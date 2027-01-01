#include "test_combat_inputs.h"
#include <cassert>
#include <sstream>
using namespace pal4::sdl_game;
int main(int,char**){
    assert(SDL_Init(SDL_INIT_VIDEO)==0);
    auto* window=SDL_CreateWindow("test",0,0,800,600,SDL_WINDOW_HIDDEN);assert(window);
    std::ostringstream log;TestCombatInputs player(log,window);CombatInputObservation s;
    player.Tick(3,"M01",true,false,true,s);
    SDL_Event event{};bool down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;
    assert(down && !player.Done());
    s.result_step=1;s.system_result=1;
    for(int i=0;i<15;++i)player.Tick(3,"M01",true,false,false,s);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;
    assert(down);player.ObserveKey(true);
    player.Tick(1,"M01",false,false,false,s);assert(player.Done() && player.Success());
    std::ostringstream failed_log;TestCombatInputs failed(failed_log,window);
    failed.Tick(3,"M01",true,false,false,{});
    failed.Tick(1,"M01",false,false,false,{});assert(failed.Done() && !failed.Success());
    std::ostringstream error_log;TestCombatInputs error(error_log,window);
    error.Tick(1,"Q01",false,true,false,{});assert(error.Done() && !error.Success());
    std::ostringstream route_log, probe_log;
    TestCombatInputs route(route_log,window), probe(probe_log,window);
    route.SetContinuousRoute(true);
    for(int i=0;i<60001;++i){
        route.Tick(1,"Q04",false,false,false,{});
        probe.Tick(1,"Q04",false,false,false,{});
    }
    assert(!route.Done() && probe.Done() && !probe.Success());
    route.Tick(3,"Q04",true,false,false,{});
    assert(!route.Done());
    for(int i=0;i<60001;++i)route.Tick(3,"Q04",true,false,false,{});
    assert(route.Done() && !route.Success() &&
           route_log.str().find("\"observation\":\"timeout\"")!=std::string::npos);
    std::ostringstream external_log;
    TestCombatInputs external_route(external_log,window);
    external_route.SetContinuousRoute(true);
    external_route.SetExternalActions(true);
    for(int i=0;i<60002;++i)external_route.Tick(3,"M19",true,false,false,{});
    assert(!external_route.Done());
    for(int i=60002;i<=300001;++i)external_route.Tick(3,"M19",true,false,false,{});
    assert(external_route.Done() && !external_route.Success() &&
           external_log.str().find("\"observation\":\"timeout\"")!=std::string::npos);
    std::ostringstream withdrawal_log, victory_only_log;
    TestCombatInputs withdrawal(withdrawal_log,window), victory_only(victory_only_log,window);
    withdrawal.SetContinuousRoute(true);
    withdrawal.SetExternalActions(true);
    for(auto* driver:{&withdrawal,&victory_only}){
        driver->Tick(3,"M06",true,false,false,{});
        driver->ObserveEndSequence(2u);
        assert(!driver->Done());
        CombatInputObservation outcome;
        outcome.system_result=2;
        driver->Tick(1,"M06",false,false,false,outcome);
    }
    assert(withdrawal.Done() && withdrawal.Success());
    assert(withdrawal_log.str().find("\"result\":2")!=std::string::npos);
    assert(victory_only.Done() && !victory_only.Success());
    // A genuine defeat reaching the registered GameOver state is terminal for
    // a victory route, even if its old Combat request has already retired.
    std::ostringstream loss_log;TestCombatInputs loss(loss_log,window);
    loss.Tick(3,"M01",true,false,false,{});loss.ObserveEndSequence(0u);
    while(SDL_PollEvent(&event)){}
    loss.Tick(7,"M01",false,false,false,{});
    assert(loss.Done() && !loss.Success());
    assert(loss_log.str().find("\"observation\":\"game_over\"")!=std::string::npos);
    while(SDL_PollEvent(&event))assert(event.type!=SDL_KEYDOWN);
    std::ostringstream rapid_log;TestCombatInputs rapid(rapid_log,window,TestCombatPolicy::random_victory,1);
    CombatInputObservation command;command.control_started=true;command.control_actor=3;command.system_phase=4;
    rapid.Tick(3,"M01",true,false,false,command);
    while(SDL_PollEvent(&event)){}
    command.target_active=command.target_valid=true;command.target=1;
    rapid.Tick(3,"M01",true,false,false,command);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;
    assert(down && rapid_log.str().find("\"input_interval_frames\":1")!=std::string::npos);
    // HP-only changes must produce a new observation without another command.
    std::ostringstream actor_log;TestCombatInputs actors(actor_log,window);
    CombatInputObservation roster;CombatActorObservation hero;
    hero.actor=3;hero.record_id=101;hero.player=true;hero.hp=210;hero.mp=30;
    roster.actors.push_back(hero);
    actors.Tick(3,"M01",true,false,false,roster);
    const auto before_hp=actor_log.str().size();roster.actors[0].hp=134;
    actors.Tick(3,"M01",true,false,false,roster);
    assert(actor_log.str().size()>before_hp && actor_log.str().find("\"hp\":134,\"mp\":30,\"rage\":0")!=std::string::npos);
    roster.available=true;roster.actors[0].action_progress=42.5f;
    roster.tasks.push_back({17u,3u,false,true});
    actors.Tick(3,"M01",true,false,false,roster);
    assert(actor_log.str().find("\"action_progress\":42.5")!=std::string::npos);
    assert(actor_log.str().find("\"tasks\":[{\"task\":17,\"actor\":3,\"ready\":false,\"enabled\":true}]")!=std::string::npos);
    const auto before_sample=actor_log.str().size();
    for(int i=0;i<60;++i)actors.Tick(3,"M01",true,false,false,roster);
    assert(actor_log.str().size()>before_sample);
    while(SDL_PollEvent(&event))assert(event.type!=SDL_KEYDOWN);
    std::ostringstream modal_log;TestCombatInputs modal(modal_log,window);CombatInputObservation active;
    active.control_started=true;active.control_actor=3;active.system_phase=4;
    TestTutorialObservation tutorial{7,11};
    modal.Tick(3,"M01",true,false,false,active,std::nullopt,tutorial);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;
    assert(down && modal_log.str().find("\"observation\":\"tutorial\"")!=std::string::npos);
    for(int i=0;i<20;++i)modal.Tick(3,"M01",true,false,false,active,std::nullopt,tutorial);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;assert(!down);
    modal.Tick(3,"M01",true,false,false,active);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;
    assert(down && modal_log.str().find("\"observation\":\"action\"")!=std::string::npos);
    // The live control owner retains its actor during phase 2 playback.
    // Sending Enter there loses it; the next phase-4 command must get a fresh
    // input even when the same actor is ready again.
    std::ostringstream cycle_log;TestCombatInputs cycle(cycle_log,window);
    cycle.Tick(3,"M01",true,false,false,active);
    while(SDL_PollEvent(&event)){}
    active.target_active=true;active.target_valid=true;active.target=1;
    for(int i=0;i<15;++i)cycle.Tick(3,"M01",true,false,false,active);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;assert(down);
    active.target_active=false;active.target_valid=false;active.target=0;active.system_phase=2;
    for(int i=0;i<30;++i)cycle.Tick(3,"M01",true,false,false,active);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;assert(!down);
    active.system_phase=4;cycle.Tick(3,"M01",true,false,false,active);
    down=false;while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN)down=true;assert(down);
    for(const auto policy:{TestCombatPolicy::m01_first_scripted,TestCombatPolicy::m01_second_scripted}){
        const auto monster=policy==TestCombatPolicy::m01_first_scripted?2579u:2602u;
        const auto turn=policy==TestCombatPolicy::m01_first_scripted?4u:7u;
        std::ostringstream scripted_log;TestCombatInputs scripted(scripted_log,window,policy);
        TestScriptedCombatEvidence evidence{monster,turn,2u};
        CombatInputObservation initial;initial.system_result=1u;
        scripted.Tick(3,"M01",true,false,false,initial,evidence);
        scripted.ObserveEndSequence(2u);
        scripted.Tick(1,"M01",false,false,false,{},evidence);
        assert(scripted.Done() && scripted.Success());
        std::ostringstream wrong_log;TestCombatInputs wrong(wrong_log,window,policy);
        evidence.monster_id=9999u;wrong.Tick(3,"M01",true,false,false,initial,evidence);wrong.ObserveEndSequence(2u);
        wrong.Tick(1,"M01",false,false,false,{},evidence);assert(wrong.Done() && !wrong.Success());
        std::ostringstream defeat_log;TestCombatInputs defeat(defeat_log,window,policy);
        evidence.monster_id=monster;
        defeat.Tick(3,"M01",true,false,false,initial,evidence);defeat.ObserveEndSequence(0u);
        defeat.Tick(1,"M01",false,false,false,{},evidence);assert(defeat.Done() && !defeat.Success());
        std::ostringstream missing_log;TestCombatInputs missing(missing_log,window,policy);
        missing.Tick(3,"M01",true,false,false,initial,evidence);
        missing.Tick(1,"M01",false,false,false,{},evidence);assert(missing.Done() && !missing.Success());
    }
    // One all-target cast has no target cursor. The following single-target
    // cast must not be confused with the first one's confirmation.
    for(const bool second : {true,false}){
        std::ostringstream sequence;
        TestCombatInputs driver(sequence,window,TestCombatPolicy::random_victory,1,false,false,
                                4,false,1001,5501,0,0,2);
        CombatInputObservation obs{};
        obs.available=obs.control_started=true;obs.control_actor=3;obs.system_phase=4;
        auto& actor=obs.actors.emplace_back();
        actor.actor=3;actor.player=true;actor.record_id=1001;actor.turn_count=1;
        auto tick=[&]{
            while(SDL_PollEvent(&event)){}
            driver.Tick(3,"M01",true,false,false,obs);
            SDL_Keycode key=SDLK_UNKNOWN;
            while(SDL_PollEvent(&event))if(event.type==SDL_KEYDOWN){
                assert(key==SDLK_UNKNOWN);key=event.key.keysym.sym;
            }
            return key;
        };
        auto select=[&]{
            assert(tick()==SDLK_4);
            obs.selector={true,false,0,{{5501,false,15}}};
            assert(tick()==SDLK_RETURN);
            obs.selector={};
        };
        select();
        obs.system_phase=2;obs.tasks={{27,3,false,true}};
        assert(tick()==SDLK_UNKNOWN && tick()==SDLK_UNKNOWN);
        assert(sequence.str().find("requested_stunt_auto_target")!=std::string::npos);
        obs.tasks.clear();
        if(second){
            ++actor.turn_count;obs.system_phase=4;select();
            obs.target_active=obs.target_valid=true;obs.target=1;
            assert(tick()==SDLK_RETURN);
            obs.target_active=obs.target_valid=false;
            assert(sequence.str().find("requested_stunt_target_confirm")!=std::string::npos);
        }
        obs.result_step=1;obs.system_result=1;
        assert(tick()==SDLK_RETURN);driver.ObserveKey(true);
        driver.Tick(1,"M01",false,false,false,{});
        assert(driver.Done() && driver.Success()==second);
    }
    SDL_DestroyWindow(window);SDL_Quit();
    return 0;
}
