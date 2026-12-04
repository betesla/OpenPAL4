#include "core/combat/bootstrap.h"
#include "core/session/game_session.h"
#include "core/scene/application_states.h"
#include "core/combat/composition.h"
#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct ChapterCombatBootstrap::Impl {
    ChapterHost& host;Factory factory;Retire retire;
    std::unique_ptr<IChapterCombatApplication> application;
    bool closed{},preparing{},closing{},paused{};float elapsed{};
    Impl(ChapterHost& h,Factory f,Retire r):host(h),factory(std::move(f)),retire(std::move(r)) {
        if(!factory || !retire || host.prepare_combat_application || host.stop_combat_application)
            throw std::invalid_argument("Combat bootstrap requires unbound live services");
        host.prepare_combat_application=[this]{Prepare();};
        try {host.stop_combat_application=[this]{Close();};}
        catch(...) {host.prepare_combat_application={};throw;}
    }
    void UnbindScriptOnly() {
        if(!host.script_only_combat_bound)return;
        if(!host.application_states || !host.combat_scripts)
            throw std::logic_error("script-only Combat handoff lost its owners");
        host.application_states->CombatComposition().UnbindScripts(*host.combat_scripts);
        host.script_only_combat_bound=false;
    }
    void Prepare() {
        if(closed || preparing || closing || !host.application_states ||
           host.application_states->IsShutdown() || !host.game || !host.arena)
            throw std::logic_error("Combat bootstrap requires an active Scene and no prior application");
        if(application) {
            if(!host.application_states->CombatComposition().IsRuntimeBound())
                throw std::logic_error("existing Combat application lost its runtime");
            return;
        }
        struct Guard {bool& value;~Guard(){value=false;}} guard{preparing};preparing=true;
        try {
            application=factory();
            if(!application || !host.application_states->CombatComposition().IsRuntimeBound())
                throw std::logic_error("Combat factory did not publish the actual runtime");
            application->SetElapsed(elapsed);application->PauseAudio(paused);
        } catch(...) {
            if(application) {
                try {
                    UnbindScriptOnly();
                    retire(*application);
                    if(!host.application_states || !host.application_states->IsShutdown())std::terminate();
                    application->Close();application.reset();
                } catch(...) {std::terminate();}
            }
            throw;
        }
    }
    void Close() {
        if(closed)return;
        if(preparing || closing)throw std::logic_error("Combat bootstrap cannot close during dispatch");
        struct Guard {bool& value;~Guard(){value=false;}} guard{closing};closing=true;
        // Failure cleanup may close the bootstrap directly, without StopGame.
        // Retire the composition-owned script handoff before its state owner.
        UnbindScriptOnly();
        if(application) {
            retire(*application);
            if(!host.application_states || !host.application_states->IsShutdown())
                throw std::logic_error("Combat retirement must shut down the application states");
            application->Close();application.reset();
        }
        host.prepare_combat_application={};host.stop_combat_application={};closed=true;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
ChapterCombatBootstrap::ChapterCombatBootstrap(ChapterHost& host,Factory factory,Retire retire)
    :impl_(std::make_unique<Impl>(host,std::move(factory),std::move(retire))){}
ChapterCombatBootstrap::~ChapterCombatBootstrap()=default;
IChapterCombatApplication* ChapterCombatBootstrap::Current() const noexcept{return impl_->application.get();}
void ChapterCombatBootstrap::PauseAudio(bool paused)noexcept{impl_->paused=paused;if(impl_->application)impl_->application->PauseAudio(paused);}
void ChapterCombatBootstrap::SetElapsed(float elapsed){
    if(!std::isfinite(elapsed) || elapsed<0.f)throw std::invalid_argument("Combat frame elapsed is invalid");
    impl_->elapsed=elapsed;if(impl_->application)impl_->application->SetElapsed(elapsed);
}
void ChapterCombatBootstrap::Close(){impl_->Close();}
}
