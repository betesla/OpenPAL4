#include "core/characters/monster_collision_callbacks.h"
#include "core/math/game_vector_math.h"
#include "core/characters/monster_combat_parameter_callback.h"
#include "core/characters/pal_actor_control.h"
#include <bit>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
// These are local adapter addresses, never pointers or scene identities.
constexpr std::uint32_t game=0x1000, control=0x2000, movement=0x3000,
    root=0x4000, arena=0x5000, monster=0x6000, hero=0x7000,
    monster_clump=0x8000, hero_clump=0x9000, monster_frame=0xa000,
    hero_frame=0xb000, monster_matrix=0xc000, hero_matrix=0xd000,
    behavior=0xe000, callback=0xf000, document=0x10000, state=0x11000,
    arena_string=0x12000, script_string=0x13000, context=0x14000;
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
const GameMathTables& Math(){static const auto tables=[]{GameMathTables t;(void)t.CalculateSquareRootTable();return t;}();return tables;}
}

struct MonsterCollisionCallbacks::Impl final : IMonsterCombatParameterProcessRuntime {
    explicit Impl(MonsterCollisionServices s):services(std::move(s)) {
        if(!services.registered || !services.prepare || !services.stop_movement ||
           !services.clear_game_state || !services.arena_name || !services.collect ||
           !services.enter_combat || !services.fallback || !services.csb_mode)
            throw std::invalid_argument("monster collision requires live services");
    }
    MonsterSceneActor* Find(std::uint32_t resource){
        MonsterSceneActor* found=nullptr;
        for(std::size_t i=0;i<services.scene.ActorCount();++i){auto& actor=services.scene.Actor(i);
            if(actor.ManagerToken()<=std::numeric_limits<std::uint32_t>::max()-0x6d4u &&
               actor.ManagerToken()+0x6d4u==resource){Require(!found,"duplicate monster callback");found=&actor;}}
        if(found)Require(services.registered(found->ManagerToken()),"monster collision callback is not registered");
        return found;
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==game+396) return services.scratch_document.CurrentStateId()?state:0;
        if(address==callback+8) return monster;
        if(address==control+732 || address==control+736) return services.controller.OriginalState().words[(address-control)/4];
        if(address==movement) return root;
        if(address==arena+8) return arena_string;
        if(address==arena+200) return script_string;
        if(address==arena+212) return context;
        if(address==control+4) return hero;
        if(address==monster+20) return monster_clump;
        if(address==hero+20) return hero_clump;
        if(address==monster_clump+4) return monster_frame;
        if(address==hero_clump+4) return hero_frame;
        if(address==monster+1620) return current->State().words[0x654/4]?behavior:0;
        if(address==behavior+76) return behavior;
        if(address==behavior+64){const auto n=services.scene.Monsters().Source(current->Handle()).values.size();
            Require(n<=static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()),"monster behavior count overflow");return static_cast<std::uint32_t>(n);}
        throw std::logic_error("unknown monster collision word");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        Require(address==root+88 && value==1,"unknown monster collision write");services.stop_movement();
    }
    float ReadFloat(std::uint32_t address) override {
        if(address>=monster+172 && address<=monster+180) return std::bit_cast<float>(current->State().words[(address-monster)/4]);
        const auto player=services.players.ControlledActor();Require(player.active,"controlled actor unavailable");
        if(address>=hero+172 && address<=hero+180) return player.position[(address-hero-172)/4];
        if(address>=monster_matrix+32 && address<=monster_matrix+40){const auto m=services.scene.Monsters().InstanceTransform(current->Handle());return m[8+(address-monster_matrix-32)/4];}
        if(address>=hero_matrix+32 && address<=hero_matrix+40){const auto f=services.players.TargetForward(player.address);return f[(address-hero_matrix-32)/4];}
        throw std::logic_error("unknown monster collision float");
    }
    std::uint32_t GameInstance() override{return game;}
    std::uint32_t ActorControl() override{return control;}
    std::uint32_t MovementAdapter() override{return movement;}
    std::uint32_t ArenaManager() override{return arena;}
    std::uint32_t InvokeGameStateSlot20(std::uint32_t value) override{Require(value==state,"invalid game state");return static_cast<std::uint32_t>(*services.scratch_document.CurrentStateId());}
    void ClearGameState(std::uint32_t value) override{Require(value==game,"invalid game owner");services.clear_game_state();}
    std::uint32_t CreateCombatDocument(std::string_view document_name) override{services.scratch_document.CreateDocument(document_name);return document;}
    void DestroyCombatDocument(std::uint32_t value) override{Require(value==document,"invalid scratch document");(void)services.scratch_document.DestroyDocument();}
    std::string ReadCString(std::uint32_t value) override{if(value==arena_string)return services.arena_name();if(value==script_string)return services.scripts.ArenaScriptPath();throw std::logic_error("invalid collision string");}
    std::string FloorSoundPath(std::string_view base) override{return services.scratch_document.ResolveArenaPath(base);}
    std::uint32_t ObjectTransform(std::uint32_t value) override{if(value==monster_frame)return monster_matrix;if(value==hero_frame)return hero_matrix;throw std::logic_error("invalid collision frame");}
    MonsterCombatVector3 NormalizeDirection(MonsterCombatVector3 value) override{std::array<float,3> v{value.x,value.y,value.z};GameVectorMath::NormalizeAndClamp(v,Math());return {v[0],v[1],v[2]};}
    double AngleFromDot(float dot) override{return Math().ApproximateArccosine(dot);}
    void SetCombatWorld(std::uint32_t value,std::string_view key,std::string_view path,std::uint32_t mode,std::uint32_t count) override{Require(value==document,"invalid scratch document");services.scratch_document.SetCombatWorld(key,path,mode,static_cast<std::int32_t>(count));}
    std::string ReadBehaviorScriptName(std::uint32_t value,std::string_view key) override{
        Require(value==behavior && key=="AAB_MST_ESSBEH_script_func","invalid behavior source");
        const auto* attr=services.scene.Monsters().Source(current->Handle()).cache.Root().FindAttribute(key);
        if(!attr)return {};
        const auto* text=std::get_if<std::string>(&attr->value);Require(text,"invalid behavior script");return *text;
    }
    void InitializeScript() override{services.scripts.InitializeScripts();}
    bool IsCsbMode() override{return services.csb_mode();}
    bool ScriptCacheContains(std::string_view key) override{return services.scripts.ScriptCached(std::string(key));}
    std::uint32_t CreateScriptInterpreter(bool,std::string_view path,std::string_view key,std::string_view function,std::uint32_t value) override{Require(value==context,"invalid script context");module=key;name=function;interpreter=services.scripts.CreateInterpreter(std::string(path),module,name);return interpreter;}
    bool LoadScriptModule(std::uint32_t value) override{return services.scripts.ExecuteInterpreter(value);}
    std::string ScriptFunctionName(std::uint32_t) override{return name;}
    std::string ScriptModulePath(std::uint32_t) override{return module;}
    void PushScriptModule(std::string_view path,std::string_view function) override{Require(path==module && function==name,"invalid script identity");services.scripts.HandleInterpreterError(interpreter);}
    void ReleaseInterpreter(std::uint32_t value) override{services.scripts.ReleaseInterpreter(value);}
    void ShowMissingScriptMessage() override{services.scripts.ShowMissingScriptError();}
    void CleanupAllScripts() override{services.scripts.CleanupScripts();}
    void AddActiveCharacter(std::uint32_t value,std::uint32_t actor,std::uint32_t flag) override{Require(value==arena && actor==monster,"invalid collision actor");services.scripts.ReactivateManager(current->ManagerToken(),flag);}
    void SetClumpRenderCallback(std::uint32_t value,std::uint32_t clump) override{Require(value==root && clump==monster_clump,"invalid collision clump");services.scripts.RestoreRenderCallback(current->ManagerToken());}
    void DispatchCombatPositions(std::uint32_t value,std::uint32_t bits) override{Require(value==monster,"invalid combat actor");services.collect(current->ManagerToken(),std::bit_cast<float>(bits));}
    void InitializeCombatSystem(std::uint32_t value,std::uint32_t mode) override{Require(value==monster,"invalid combat actor");services.enter_combat(current->ManagerToken(),static_cast<std::int32_t>(mode));}
    void Event(std::uint32_t resource,bool entering,std::uint32_t previous){
        Require(!current,"monster collision cannot reenter");auto* actor=Find(resource);
        if(!actor){services.fallback(resource,entering,previous);return;}
        if(!entering)return;
        services.prepare();current=actor;
        struct Scope{Impl& self;~Scope(){self.current=nullptr;self.interpreter=0;self.module.clear();self.name.clear();}} scope{*this};
        try{(void)MonsterCombatParameterCallback::Process(callback,previous,*this);}
        catch(...){try{services.scripts.CleanupScripts();}catch(...){}throw;}
    }
    MonsterCollisionServices services;MonsterSceneActor* current{};std::uint32_t interpreter{};std::string module,name;
};
MonsterCollisionCallbacks::MonsterCollisionCallbacks(MonsterCollisionServices services):impl_(std::make_unique<Impl>(std::move(services))){}
MonsterCollisionCallbacks::~MonsterCollisionCallbacks()=default;
void MonsterCollisionCallbacks::Event(std::uint32_t event_callback,bool entering,std::uint32_t previous){impl_->Event(event_callback,entering,previous);}
}
