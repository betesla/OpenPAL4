#include "core/combat/bootstrap.h"
#include "core/session/game_session.h"
#include "core/scene/application_states.h"
#include "core/combat/scripts.h"
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
void Check(bool value){if(!value)throw std::runtime_error("combat bootstrap contract failed");}
template<class F> void Reject(F&& f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}Check(failed);}
}
int main() try {
    using namespace pal4::portable;
    ChapterHost host;unsigned factories{},retirements{};
    {
        ChapterCombatBootstrap bootstrap(host,[&]() -> std::unique_ptr<IChapterCombatApplication>{++factories;return {};},
            [&](IChapterCombatApplication&){++retirements;});
        Check(bool(host.prepare_combat_application) && bool(host.stop_combat_application) && !bootstrap.Current());
        Reject([&]{host.prepare_combat_application();});
        Check(factories==0 && retirements==0);
        Reject([&]{ChapterCombatBootstrap duplicate(host,[]() -> std::unique_ptr<IChapterCombatApplication>{return {};},[](auto&){});});
        Reject([&]{bootstrap.SetElapsed(-1.f);});
        bootstrap.SetElapsed(0.01f);bootstrap.PauseAudio(true);
        bootstrap.Close();bootstrap.Close();
        Check(!host.prepare_combat_application && !host.stop_combat_application && !bootstrap.Current());
    }
    Check(factories==0 && retirements==0);
    {
        ChapterHost empty;
        empty.combat_scripts=std::make_unique<ChapterCombatScripts>(empty.trace);
        empty.application_states=std::make_unique<ChapterApplicationStates>(empty);
        empty.application_states->CombatComposition().BindScripts(*empty.combat_scripts);
        empty.script_only_combat_bound=true;
        ChapterCombatBootstrap bootstrap(empty,[]() -> std::unique_ptr<IChapterCombatApplication>{return {};},[](auto&){});
        bootstrap.Close();
        Check(!empty.script_only_combat_bound && !empty.combat_scripts->HandoffBound());
        empty.application_states->Shutdown();
    }
    std::cout<<"combat bootstrap rejects missing real scene/runtime and releases hooks\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
