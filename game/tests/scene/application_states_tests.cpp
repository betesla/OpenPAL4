#include "core/scene/application_states.h"
#include "core/scene/game_over_state.h"
#include "core/combat/update_host.h"
#include "core/combat/runtime.h"
#include "core/combat/scripts.h"
#include "core/combat/configuration_binding.h"
#include "core/combat/prepare_settings.h"
#include "core/combat/end_services.h"
#include "core/combat/system_owner.h"
#include "core/effects/screen_effect.h"
#include "core/scripting/csb.h"
#include "core/combat/combat_scene_update_owner.h"
#include "core/session/game_session.h"
#include "core/combat/combat_scene_coordinator.h"
#include "core/combat/combat_scene_frame.h"
#include "core/combat/combat_system_render.h"
#include "core/combat/combat_system_session.h"
#include "core/combat/combat_system_start.h"
#include "core/combat/combat_system_update.h"
#include "core/scripting/native_script_combat_config.h"

#include <array>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <tinyxml.h>

namespace {
using namespace pal4::portable;

std::vector<std::uint8_t> LazyBootstrapCsb(){
    std::vector<std::uint8_t> out(4);
    auto word=[&](std::uint32_t value){for(unsigned i=0;i<4;++i)out.push_back(static_cast<std::uint8_t>(value>>(i*8)));};
    auto text=[&](std::string_view value){word(static_cast<std::uint32_t>(value.size()));out.insert(out.end(),value.begin(),value.end());};
    auto function=[&](std::string_view name,std::int32_t id,bool call){
        text(name);out.push_back(0);word(69);text("");out.insert(out.end(),4,0);word(0);word(static_cast<std::uint32_t>(id));
        word(call?CsbInstructionBytes(97)+CsbInstructionBytes(13):CsbInstructionBytes(13));
        if(call){out.push_back(97);const auto value=static_cast<std::uint32_t>(-237);for(unsigned i=0;i<CsbInstructionBytes(97)-4;++i)out.push_back(static_cast<std::uint8_t>(value>>(i*8)));}
        out.push_back(13);for(unsigned i=0;i<CsbInstructionBytes(13)-4;++i)out.push_back(0);
        word(0);word(0);text("");word(0);
    };
    for(unsigned i=0;i<4;++i)word(0);
    function("@init",-1,false);function("@exit",-1,false);word(1);function("Main",0,true);word(0);word(0);
    const auto size=static_cast<std::uint32_t>(out.size()-4);for(unsigned i=0;i<4;++i)out[i]=static_cast<std::uint8_t>(size>>(i*8));
    return out;
}

class SystemTail final : public pal4::ICombatConfigurationState {
public:
    pal4::CombatConfigSnapshot snapshot{};
    std::uint32_t CombatSystem() override { return 0x2000u; }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address < 0x21b0u || address >= 0x21c4u || (address - 0x21b0u) % 4u)
            throw std::invalid_argument("foreign System configuration word");
        return snapshot.words[(address - 0x21b0u) / 4u];
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        if (address < 0x21f4u || address >= 0x21f7u)
            throw std::invalid_argument("foreign System configuration flag");
        return snapshot.flags[address - 0x21f4u];
    }
    pal4::CombatConfigText ReadTextProperty(std::uint32_t address) override {
        if (address < 0x21c4u || address >= 0x21f4u || (address - 0x21c4u) % 16u)
            throw std::invalid_argument("foreign System configuration text");
        return snapshot.texts[(address - 0x21c4u) / 16u];
    }
    void ApplyConfiguration(const pal4::CombatConfigSnapshot& value) override {
        snapshot = value;
    }
    std::uint32_t ReleaseText(pal4::CombatConfigText& text, std::uint32_t) noexcept override {
        text.value.clear();
        return 0u;
    }
    void SetText(pal4::CombatConfigTextSlot slot, std::string_view text) override {
        snapshot.texts[static_cast<std::size_t>(slot)].value.assign(text);
    }
    pal4::CombatConfigSnapshot Snapshot() const override { return snapshot; }
};

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

class CombatPlatform final : public pal4::ICombatSystemColdRuntime,
                             public pal4::ICombatSystemStartServices,
                             public pal4::ICombatSceneServices,
                             public pal4::ICombatSceneFrameRuntime,
                             public pal4::ICombatSystemFrameRenderer {
public:
    ChapterApplicationStates* application{};
    std::vector<std::string>* order{};
    bool fail_render{};

    void WriteByte(std::uint32_t, std::uint8_t) override {}
    void LogInitialization(bool) override {}
    std::uint32_t LogInitialized() override { return 0u; }
    void GetSkillSystem() override {}
    void LoadTranslator(std::uint32_t, std::string_view) override {}
    std::uint32_t GetConsole() override { return 1u; }
    void SubscribeConsoleEvents(std::uint32_t) override {}
    void InitializeMatFx(std::uint32_t) override {}

    void InitializeRequest(std::uint32_t) override {}
    std::int32_t ConfigChildCount(std::uint32_t) override { return 1; }
    std::optional<std::string> FindAttributeString(std::uint32_t, std::string_view) override { return std::nullopt; }
    std::int32_t GetConfigInt(std::uint32_t, std::string_view, std::int32_t fallback) override { return fallback; }
    bool ColdInitialized() override { return true; }
    void InitializeCold() override { throw std::logic_error("cold Combat initialization was not expected"); }
    void ResetCollections() override {}
    void ClearRosters() override {}
    void ResetConsole() override {}
    bool Inactive() override { return true; }
    void LoadWorld(std::string_view, std::string_view) override { throw std::logic_error("inactive Combat must not load a world"); }
    void InitializeGameManager() override {}
    void ShowUi() override {}
    void CreateMonsters(std::uint32_t, std::int32_t) override {}
    void CreatePlayers() override {}
    bool HasPlayers() override { return true; }
    bool CommitReady(std::int32_t) override { return true; }

    void EnableUi() override {}
    void HideConsole() override {}
    void HideScenarioDialog() override {}
    void CloseHint() override {}
    std::uint32_t GameFlag(std::uint32_t) override { return 0u; }
    void SetGameFlag(std::uint32_t, std::uint32_t) override {}
    std::uint32_t SavedFlag(std::uint32_t) override { return 0u; }
    void SetSavedFlag(std::uint32_t, std::uint32_t) override {}
    void AssignRequest(std::uint32_t document) override {
        if (!application) throw std::logic_error("test Combat request owner is missing");
        application->CombatComposition().Requests().AssignRequest(document);
    }
    void SetupCamera() override {}
    bool ForceNormal() override { return true; }
    std::uint32_t ChoiceMode() override { return 0u; }
    void SetWaitingState() override {}
    void ShowChoice() override {}
    void ActivateCamera(bool) override {}
    std::uint8_t BeginCombat(std::uint32_t) override { throw std::logic_error("Combat Start must use the assigned request"); }
    void CloseCombatUi() override { order->emplace_back("combat-leave"); }

    std::uint32_t ReadWord(std::uint32_t) override { return 0u; }
    std::uint32_t CombatSystem() override { return 0x2000u; }
    bool IsCombatSystemInactive(std::uint32_t) override { return false; }
    std::uint32_t ArenaManager() override { return 1u; }
    void ProcessArenaFrame(std::uint32_t, std::uint32_t) override {}
    void Render(std::uint32_t) override {
        if (fail_render) throw std::runtime_error("expected Combat render fault");
    }
};

class CombatUpdatePlatform final : public IChapterCombatUpdatePlatform {
public:
    std::vector<std::string>* order{};
    bool failure_requested{};
    void UpdateCombatUi(double) override { order->emplace_back("update-ui"); }
    void CleanupCombatScriptCache() override {}
    void RequestAlternateFailureState() override {
        failure_requested=true;order->emplace_back("request-game-over");
    }
};

class CombatFrameUpdateServices final : public pal4::ICombatSystemFrameUpdateServices {
public:
    std::vector<std::string>* order{};
    pal4::CombatSystemFrameState* state{};
    bool finish_in_update{true};
    std::uint32_t RandomNumber() override { return 0u; }
    std::uint32_t CreateQuickEndIterator(std::uint32_t) override { return 0u; }
    std::int32_t GetCandidateCount(std::uint32_t) override { return 0; }
    std::uint32_t GetCandidateActor(std::uint32_t) override { return 0u; }
    void RunCandidateAction(std::uint32_t) override {}
    void ReleaseCandidate(std::uint32_t, std::uint32_t) override {}
    void DispatchScriptEvent(std::string_view, std::uint32_t) override {}
    void UpdateTimedEffects(float) override { order->emplace_back("advance-combat"); }
    void UpdateActorData(float) override {}
    void DispatchSystemUpdate(float) override {}
    void UpdateConsoleAnimation(float) override {}
    void UpdateWorldAndInput(float) override {}
    void UpdateGameObject(float) override { if(finish_in_update)state->phase = 7u; }
    void CloseCombatUi(std::uint32_t) override {}
    void EndCombat(std::uint32_t) override {}
};

class SceneResultOwner final : public IChapterSceneResultConsumer {
public:
    ChapterApplicationStates* application{};
    std::vector<std::string>* order{};
    bool consumed{};
    void ConsumeCombatResult(const ChapterSceneResultSnapshot& result) override {
        Check(application->CurrentStateId() == 3u,
              "Scene result was not consumed before state publication");
        Check(result.result == 2u,
              "deferred result did not preserve the raw System +504 value");
        Check(!order->empty() && order->back() == "combat-leave",
              "Scene result was consumed before Combat Leave completed");
        order->emplace_back("consume-combat-result");
        consumed = true;
    }
};

class LogoFixture final : public IChapterState {
public:
    explicit LogoFixture(bool missing=false):missing_(missing){}
    std::uint32_t Id() const noexcept override{return 0u;}
    bool Enter(std::uint32_t previous,std::uint32_t argument) override{
        Check(previous==7u && argument==0u,"Logo did not receive GameOver transition");
        if(missing_)throw std::runtime_error("Logo owner is not bound");
        return true;
    }
    void Leave(std::uint32_t) override{}
    std::uint32_t Update(float) override{return 0u;}
    void Render(std::uint32_t) override{}
    bool NeedsLeave() const noexcept override{return false;}
    bool CanRetire() const noexcept override{return true;}
private:bool missing_;
};

void DefaultApplicationKeepsSceneAndRejectsCombatBeforeTransition() {
    ChapterHost host;
    host.combat_areas.push_back({1u, 0, "M01", "M01"});
    host.floor_attributes = std::make_unique<FloorAttributes>();
    host.application_states = std::make_unique<ChapterApplicationStates>(host);
    host.combat_host = &host.application_states->CombatHost();

    auto& states = *host.application_states;
    bool render_request_rejected{};
    try {(void)states.ActiveRenderRequest();}catch(const std::logic_error&){render_request_rejected=true;}
    Check(render_request_rejected,"inactive chapter render request was exposed");
    Check(states.CombatComposition().States().IsRegistered(
              3u, states.CombatComposition().CombatGeneration()),
          "default application did not register state 3");
    Check(!states.CombatComposition().IsRuntimeBound() &&
              !states.CombatComposition().CombatState().IsRegisteredCombatOwner(
                  states.CombatComposition().CombatGeneration(), 3u),
          "unprepared state 3 advertised Combat readiness");
    Check(states.EnterScene() && states.CurrentStateId() == 1u,
          "default application did not enter the actual Scene state");
    Check(states.StateTimestamp(0x574u) != 0u &&
              states.StateTimestamp(0x574u) == states.StateTimestamp(0x56cu),
          "PALGameIV entry timestamps were not written to their canonical owner");
    Check(states.StateLabelCleanupPending(),
          "PALGameIV state label cleanup registration was not retained");

    host.scene_ui.game_state = 10u;
    const auto frame = states.Update(.25f);
    Check(!frame.camera_frame && !frame.action_completed &&
              host.modal_render_frames == 1u && host.scene_update_frames == 0u,
          "Scene state did not delegate its Update to AdvanceChapterHost");

    host.combat_scripts = std::make_unique<ChapterCombatScripts>(host.trace);
    ChapterCombatHandoff handoff(states.CombatHost());
    host.combat_scripts->BindHandoff(handoff);
    const ScriptCall add{92, 0, {std::int32_t(2579), std::int32_t(1)}};
    const ScriptCall start{96, 0, {std::string("M01")}};
    (void)host.combat_scripts->Invoke({{1, 1}, add});
    bool rejected{};
    try {
        (void)host.combat_scripts->Invoke({{1, 2}, start});
    } catch (const std::logic_error&) {
        rejected = true;
    }
    Check(rejected && host.combat_scripts->PendingMonsters().size() == 1u &&
              !handoff.DocumentOpen() &&
              states.CurrentStateId() == 1u &&
              host.combat_scripts->Configuration().Snapshot().words[2] == 1u &&
              !states.CombatComposition().Requests().AssignedRequest(),
          "unbound Combat runtime did not reject before leaving Scene and preserve the queue/config");
    (void)states.Update(.01f);
    Check(host.modal_render_frames == 2u && states.CurrentStateId() == 1u,
          "unbound request faulted the registered Scene state");
    host.combat_scripts->UnbindHandoff();

    host.game=std::make_unique<ScriptStack>(host.game_globals);
    auto* const game_owner=host.game.get();
    auto* const states_owner=host.application_states.get();
    auto* const combat_owner=host.combat_host;
    host.application_states->CombatComposition().BindScripts(*host.combat_scripts);
    host.script_only_combat_bound=true;
    unsigned combat_stop_calls{};
    host.stop_combat_application=[&]{
        ++combat_stop_calls;
        Check(host.application_states && host.combat_host && host.game,
              "Combat application stop ran after its chapter owners were released");
        Check(!host.script_only_combat_bound && !host.combat_scripts->HandoffBound(),
              "script-only handoff was not released before Combat retirement");
        if(combat_stop_calls==1u)throw std::runtime_error("expected Combat stop failure");
    };
    bool stop_rejected{};
    try{StopGame(host);}catch(const std::runtime_error& error){stop_rejected=std::string_view(error.what())=="expected Combat stop failure";}
    Check(stop_rejected && combat_stop_calls==1u && host.stop_combat_application &&
              host.game.get()==game_owner && host.application_states.get()==states_owner && host.combat_host==combat_owner,
          "failed Combat stop did not preserve its live owners for retry");
    StopGame(host);
    Check(combat_stop_calls==2u && !host.stop_combat_application,
          "Combat application stop was not retired exactly once");
    Check(!host.application_states && !host.combat_host,
          "StopGame did not retire its default application state/combat request owner");
}

void ActualConfigurationTailBindingDoesNotPrepareCombatState() {
    ChapterHost host;
    host.combat_scripts = std::make_unique<ChapterCombatScripts>(host.trace);
    host.application_states = std::make_unique<ChapterApplicationStates>(host);
    auto& states = *host.application_states;
    SystemTail tail;

    unsigned bootstrap_calls{};
    const auto before_bootstrap=host.combat_scripts->Configuration().Snapshot();
    host.prepare_combat_application=[&]{++bootstrap_calls;};
    bool bootstrap_rejected{};
    try{states.CombatHost().SetCombatProperty110(4u);}catch(const std::logic_error&){bootstrap_rejected=true;}
    const auto after_bootstrap=host.combat_scripts->Configuration().Snapshot();
    bool texts_unchanged=true;
    for(std::size_t i=0;i<before_bootstrap.texts.size();++i)
        texts_unchanged=texts_unchanged && before_bootstrap.texts[i].marker==after_bootstrap.texts[i].marker &&
            before_bootstrap.texts[i].value==after_bootstrap.texts[i].value;
    Check(bootstrap_rejected && bootstrap_calls==1u && !states.CombatComposition().IsRuntimeBound() &&
          before_bootstrap.words==after_bootstrap.words && before_bootstrap.flags==after_bootstrap.flags && texts_unchanged,
          "unpublished Combat bootstrap changed configuration or succeeded");
    host.prepare_combat_application={};
    auto& binding=states.CombatConfigurationBinding();
    ChapterCombatPrepareSettings prepare(*host.combat_scripts,binding);
    Check(binding.UsesConfiguration(host.combat_scripts->Configuration()) && !prepare.Available(),
          "prepare settings did not borrow the unbound application configuration");
    states.BindCombatConfigurationOwner(tail);
    Check(states.CombatConfigurationOwnerBound() && prepare.Available() && &binding==&states.CombatConfigurationBinding(),
          "actual System configuration tail did not bind through the application owner");
    Check(tail.snapshot.words == std::array<std::uint32_t, 5>{0u, 0u, 0u, 0u, 1u},
          "binding did not seed the existing script configuration snapshot");
    states.CombatHost().SetCombatProperty110(4u);
    Check(tail.snapshot.words[2] == 4u &&
              host.combat_scripts->Configuration().Snapshot().words[2] == 4u,
          "request property 110 did not reach the live System configuration tail");
    Check(!states.CombatComposition().CombatState().IsRegisteredCombatOwner(
              states.CombatComposition().CombatGeneration(), 3u),
          "configuration-only binding made Combat state 3 ready");

    tail.snapshot.words[2] = 7u;
    states.Shutdown();
    Check(!states.CombatConfigurationOwnerBound() && !prepare.Available() &&
              host.combat_scripts->Configuration().Snapshot().words[2] == 7u,
          "application shutdown did not unbind and retain the last live configuration snapshot");
}

void LazyBootstrapCanBindResultConsumerDuringSceneUpdate(bool fail_bootstrap,bool preexisting=false) {
    ChapterHost host;
    host.game_data="unused-by-lazy-bootstrap-contract";
    host.combat_scripts=std::make_unique<ChapterCombatScripts>(host.trace);
    host.application_states=std::make_unique<ChapterApplicationStates>(host);
    auto& states=*host.application_states;
    host.combat_host=&states.CombatHost();
    Check(states.EnterScene(),"lazy bootstrap test did not enter Scene");
    pal4::CombatSystemFrameState frame_state;
    CombatPlatform platform;
    std::vector<std::string> order;
    platform.application=&states;platform.order=&order;
    host.validate_combat_services=[&]{
        Check(host.application_states.get()==&states && host.combat_host==&states.CombatHost() &&
              host.combat_scripts && platform.application==&states,
              "lazy bootstrap fixture lost its Combat services");
    };
    CombatFrameUpdateServices frame_update;frame_update.order=&order;frame_update.state=&frame_state;
    CombatUpdatePlatform update_platform;update_platform.order=&order;
    ChapterCombatUpdateHost update_host(states,frame_state,update_platform);
    CombatSceneUpdateOwner update_owner(0x2000u,0u,frame_state,frame_update,update_host);
    ChapterCombatSystemOwner system;
    std::unique_ptr<ChapterCombatEndServices> result;
    host.validate_combat_cleanup=[&]{
        Check(!result,"lazy bootstrap fixture retained its result consumer during cleanup");
    };
    SceneResultOwner existing;
    if(preexisting)states.BindSceneResultConsumer(existing);
    bool bound{},rolled_back{},unrelated_rejected{},called{},foreign_unbind_rejected{};
    host.prepare_combat_application=[&]{
        if(preexisting){
            try{states.UnbindSceneResultConsumer(existing);}catch(const std::logic_error&){foreign_unbind_rejected=true;}
            throw std::runtime_error("expected bootstrap failure");
        }
        result=std::make_unique<ChapterCombatEndServices>(host,system);bound=true;
        if(fail_bootstrap){result.reset();rolled_back=true;throw std::runtime_error("expected bootstrap failure");}
        states.BindCombatRuntime(0x2000u,host.game_data,platform,platform,platform,platform,platform,update_owner);
    };
    struct SceneScript final : IScriptContextServices {
        ChapterApplicationStates& states;ChapterHost& host;bool& rejected;bool& called;bool fail;
        SceneScript(ChapterApplicationStates& s,ChapterHost& h,bool& r,bool& c,bool f):states(s),host(h),rejected(r),called(c),fail(f){}
        ScriptResponse Invoke(const ScriptRequest&) override {
            SceneResultOwner other;
            try{states.BindSceneResultConsumer(other);}catch(const std::logic_error&){rejected=true;}
            try{host.combat_host->SetCombatProperty110(4u);called=true;}
            catch(const std::runtime_error& error){if(!fail || std::string_view(error.what())!="expected bootstrap failure")throw;called=true;}
            return {{},false};
        }
    } script(states,host,unrelated_rejected,called,fail_bootstrap);
    host.game=std::make_unique<ScriptStack>(host.game_globals);
    host.game_effect=std::make_unique<ScreenEffectServices>(script);
    host.game->LoadCsb("lazy",LazyBootstrapCsb());
    Check(host.game->Push("lazy","void Main()",script).has_value(),"lazy bootstrap script entry missing");
    for(unsigned frame=0;frame<16u && !called;++frame)(void)states.Update(.016f);
    if(host.game->State()==ScriptState::failed)throw std::runtime_error("lazy bootstrap script failed: "+host.game->Error());
    Check(called && unrelated_rejected && (preexisting?foreign_unbind_rejected:
          (bound && (fail_bootstrap?rolled_back:result!=nullptr))),
          "lazy Scene bootstrap did not bind/rollback safely or accepted unrelated mutation");
    result.reset();host.prepare_combat_application={};
    if(preexisting)states.UnbindSceneResultConsumer(existing);
    SceneResultOwner probe;states.BindSceneResultConsumer(probe);states.UnbindSceneResultConsumer(probe);
    states.Shutdown();host.combat_host=nullptr;host.application_states.reset();
}

void CombatResultIsOwnedAndConsumedAtTheDrainedSceneBoundary(bool frame_tail, bool failure=false, bool missing_logo=false) {
    ChapterHost host;
    const auto trace_path = std::filesystem::temp_directory_path() /
        "pal4-chapter-application-result-contract.log";
    host.trace.open(trace_path, std::ios::out | std::ios::trunc);
    Check(static_cast<bool>(host.trace), "result test could not open its state trace");
    host.game_data = "unused-by-inactive-combat-fixture";
    host.combat_areas.push_back({1u, 0, "M01", "M01"});
    host.floor_attributes = std::make_unique<FloorAttributes>();
    host.combat_scripts = std::make_unique<ChapterCombatScripts>(host.trace);
    host.validate_combat_services = [] {};
    host.validate_combat_cleanup = [] {};
    host.application_states = std::make_unique<ChapterApplicationStates>(host);
    auto& application = *host.application_states;
    host.combat_host = &application.CombatHost();
    Check(application.EnterScene(), "result test did not enter Scene");
    host.scene_ui.OnWorldActorEvent(true);

    std::vector<std::string> order;
    CombatPlatform platform;
    platform.application = &application;
    platform.order = &order;
    pal4::CombatSystemFrameState combat_frame_state;
    combat_frame_state.phase = 1u;
    combat_frame_state.result = failure ? 0u : 2u;
    combat_frame_state.alternate = failure;
    CombatFrameUpdateServices frame_update;
    frame_update.order = &order;
    frame_update.state = &combat_frame_state;
    frame_update.finish_in_update = !frame_tail;
    CombatUpdatePlatform update_platform;
    update_platform.order = &order;
    ChapterCombatUpdateHost update_host(application, combat_frame_state, update_platform);
    CombatSceneUpdateOwner update_owner(0x2000u, 0u, combat_frame_state,
        frame_update, update_host);
    application.BindCombatRuntime(0x2000u, host.game_data, platform, platform,
        platform, platform, platform, update_owner);
    SceneResultOwner result_owner;
    result_owner.application = &application;
    result_owner.order = &order;
    application.BindSceneResultConsumer(result_owner);
    application.CombatComposition().BindScripts(*host.combat_scripts);

    bool logo_requested=false;
    auto over=std::make_shared<ChapterGameOverState>(ChapterGameOverServices{
        [&]{order.emplace_back("reset");},[&]{order.emplace_back("open");},
        [&]{order.emplace_back("load");},[&]{order.emplace_back("close");},
        [&]{order.emplace_back("release");},[&](auto,auto,auto,auto){order.emplace_back("draw");},
        [&]{logo_requested=true;},800u,600u});
    if(failure){(void)application.CombatComposition().States().Register(over);
        (void)application.CombatComposition().States().Register(std::make_shared<LogoFixture>(missing_logo));}

    (void)host.combat_scripts->Invoke({{1u, 1u},
        ScriptCall{92, 0, {std::int32_t(2501), std::int32_t(1)}}});
    (void)host.combat_scripts->Invoke({{1u, 2u},
        ScriptCall{96, 0, {std::string("M01")}}});
    Check(application.CurrentStateId() == 3u,
          "actual request did not enter the registered Combat state");
    Check(!host.scene_ui.hud_visible,
          "Scene Leave must hide the real exploration HUD before Combat Entry");
    const auto first_request=application.CombatComposition().Requests().AssignedRequest();
    const TiXmlElement next_request(application.CombatComposition().Requests().Resolve(first_request));
    if(frame_tail){
        bool rejected=false;
        try{application.CompleteCombatFrame();}catch(const std::logic_error&){rejected=true;}
        Check(rejected && application.CurrentStateId()==3u,"frame-tail handoff must reject an unfinished battle");
    }

    order.clear();
    const auto frame = application.Update(.016f);
    if(frame_tail){
        Check(application.CurrentStateId()==3u && !result_owner.consumed,"Combat must remain active before frame-tail End");
        combat_frame_state.phase=7u;
        application.CompleteCombatFrame();
    }
    if(failure){
        Check(update_platform.failure_requested && application.CurrentStateId()==3u,
              "defeat request must be deferred until Combat dispatch returns");
        application.TransitionCombatToGameOver();
        Check(application.CurrentStateId()==7u && !result_owner.consumed &&
              !application.CombatComposition().Requests().AssignedRequest(),
              "defeat did not retire Combat and enter GameOver");
        Check((order==std::vector<std::string>{"advance-combat","update-ui","request-game-over",
              "combat-leave","reset","open","load","close"}),"defeat lifecycle order changed");
        application.CombatComposition().States().Render(1u);
        (void)application.Update(5.f);
        Check(logo_requested && order.back()=="draw","GameOver frame or Logo request missing");
        bool logo_failed=false;
        try{Check(application.CombatComposition().States().Transition(0u,0u),"Logo rejected transition");}
        catch(const std::runtime_error&){logo_failed=true;}
        Check(logo_failed==missing_logo && over->CanRetire() && order.back()=="release",
              "GameOver Leave did not release its image before Logo");
        application.CombatComposition().UnbindScripts(*host.combat_scripts);
        application.UnbindSceneResultConsumer(result_owner);
        application.Shutdown();host.combat_host=nullptr;host.application_states.reset();
        host.combat_scripts.reset();host.trace.close();
        std::error_code remove_error;std::filesystem::remove(trace_path,remove_error);
        Check(!remove_error,"result test could not remove its temporary trace");
        return;
    }
    Check(application.CurrentStateId() == 1u && result_owner.consumed,
          "deferred Combat result did not return to Scene and reach its owner");
    Check(!frame.camera_frame && !frame.action_completed,
          "Scene result handoff returned a stale Scene frame");
    const std::vector<std::string> expected{
        "advance-combat", "update-ui", "combat-leave",
        "consume-combat-result"};
    Check(order == expected,
          "Combat result delivery or drained Scene transition order changed");
    Check(!application.CombatComposition().Requests().AssignedRequest(),
          "completed Combat retained its dispatch request in Scene");
    bool old_request_rejected=false;
    try{(void)application.CombatComposition().Requests().Resolve(first_request);}
    catch(const std::out_of_range&){old_request_rejected=true;}
    Check(old_request_rejected,"completed Combat document remained readable");

    // A real second dispatch must be admitted after the first Leave/result
    // handoff; neither a stale document nor an application restart may mask it.
    result_owner.consumed=false;combat_frame_state.phase=1u;order.clear();
    application.CombatComposition().Requests().DispatchCombat(3u,next_request);
    Check(application.CurrentStateId()==3u &&
          application.CombatComposition().Requests().AssignedRequest()!=first_request,
          "next encounter did not acquire a fresh registered request");
    order.clear();(void)application.Update(.016f);
    if(frame_tail){combat_frame_state.phase=7u;application.CompleteCombatFrame();}
    Check(application.CurrentStateId()==1u && result_owner.consumed &&
          !application.CombatComposition().Requests().AssignedRequest() && order==expected,
          "second encounter did not retire its request after actual Scene return");
    if(frame_tail){
        bool rejected=false;
        try{application.CompleteCombatFrame();}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"completed frame-tail handoff must not run twice");
    }

    application.CombatComposition().UnbindScripts(*host.combat_scripts);
    application.UnbindSceneResultConsumer(result_owner);
    application.Shutdown();
    host.combat_host = nullptr;
    host.application_states.reset();
    host.combat_scripts.reset();
    host.trace.close();
    std::error_code remove_error;
    std::filesystem::remove(trace_path, remove_error);
    Check(!remove_error, "result test could not remove its temporary trace");
}

void CombatShutdownLeavesThroughOwners(bool faulted) {
    ChapterHost host;
    const auto trace_path = std::filesystem::temp_directory_path() /
        "pal4-chapter-application-shutdown-contract.log";
    host.trace.open(trace_path, std::ios::out | std::ios::trunc);
    Check(static_cast<bool>(host.trace), "shutdown test could not open its trace");
    host.game_data = "unused-by-inactive-combat-fixture";
    host.combat_areas.push_back({1u, 0, "M01", "M01"});
    host.floor_attributes = std::make_unique<FloorAttributes>();
    host.combat_scripts = std::make_unique<ChapterCombatScripts>(host.trace);
    unsigned cleanup_checks{};
    host.validate_combat_services = [] {};
    host.validate_combat_cleanup = [&] { ++cleanup_checks; };
    host.application_states = std::make_unique<ChapterApplicationStates>(host);
    auto& application = *host.application_states;
    host.combat_host = &application.CombatHost();
    Check(application.EnterScene(), "shutdown test did not enter Scene");

    std::vector<std::string> order;
    CombatPlatform platform;
    platform.application = &application;
    platform.order = &order;
    platform.fail_render = faulted;
    pal4::CombatSystemFrameState combat_frame_state;
    combat_frame_state.phase = 1u;
    CombatFrameUpdateServices frame_update;
    frame_update.order = &order;
    frame_update.state = &combat_frame_state;
    frame_update.finish_in_update = false;
    CombatUpdatePlatform update_platform;
    update_platform.order = &order;
    ChapterCombatUpdateHost update_host(application, combat_frame_state, update_platform);
    CombatSceneUpdateOwner update_owner(0x2000u, 0u, combat_frame_state,
        frame_update, update_host);
    application.BindCombatRuntime(0x2000u, host.game_data, platform, platform,
        platform, platform, platform, update_owner);
    application.CombatComposition().BindScripts(*host.combat_scripts);
    (void)host.combat_scripts->Invoke({{1u, 1u},
        ScriptCall{92, 0, {std::int32_t(2501), std::int32_t(1)}}});
    (void)host.combat_scripts->Invoke({{1u, 2u},
        ScriptCall{96, 0, {std::string("M01")}}});
    Check(application.CurrentStateId() == 3u,
          "shutdown test request did not enter Combat");

    if (faulted) {
        bool original_seen{};
        try {
            const Matrix view_projection{};
            application.RenderScene(800, 600, view_projection,
                                    [](RenderDevice&) {});
        } catch (const std::runtime_error& error) {
            original_seen = std::string_view(error.what()) == "expected Combat render fault";
        }
        Check(original_seen && application.CombatComposition().States().Faulted(),
              "Combat render fault was not retained as the first registry failure");
        application.LeaveCombatForShutdown();
        Check(cleanup_checks == 1u,
              "fault retirement did not run the host cleanup verifier");
    } else {
        application.LeaveCombatForShutdown();
        Check(application.CurrentStateId() == 1u &&
              std::find(order.begin(), order.end(), "combat-leave") != order.end(),
              "healthy Combat retirement did not execute actual Leave and enter Scene");
    }

    application.CombatComposition().UnbindScripts(*host.combat_scripts);
    application.Shutdown();
    host.combat_host = nullptr;
    host.application_states.reset();
    host.combat_scripts.reset();
    host.trace.close();
    std::error_code remove_error;
    std::filesystem::remove(trace_path, remove_error);
    Check(!remove_error, "shutdown test could not remove its temporary trace");
}
}

int main() {
    try {
        ValidateCombatReturnMonsterOwner(false,true,true);
        ValidateCombatReturnMonsterOwner(true,false,false);
        for(const auto [verified,empty]:{std::pair{false,true},std::pair{true,false},std::pair{false,false}}){
            bool rejected=false;try{ValidateCombatReturnMonsterOwner(false,verified,empty);}catch(const std::logic_error&){rejected=true;}
            Check(rejected,"unverified or populated scene accepted without its monster owner");
        }
        DefaultApplicationKeepsSceneAndRejectsCombatBeforeTransition();
        ActualConfigurationTailBindingDoesNotPrepareCombatState();
        LazyBootstrapCanBindResultConsumerDuringSceneUpdate(false);
        LazyBootstrapCanBindResultConsumerDuringSceneUpdate(true);
        LazyBootstrapCanBindResultConsumerDuringSceneUpdate(true,true);
        CombatResultIsOwnedAndConsumedAtTheDrainedSceneBoundary(false);
        CombatResultIsOwnedAndConsumedAtTheDrainedSceneBoundary(true);
        CombatResultIsOwnedAndConsumedAtTheDrainedSceneBoundary(true,true);
        CombatResultIsOwnedAndConsumedAtTheDrainedSceneBoundary(true,true,true);
        CombatShutdownLeavesThroughOwners(false);
        CombatShutdownLeavesThroughOwners(true);
        std::cout << "default chapter application state composition passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
