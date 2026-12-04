#include "core/scene/scene_player_skill_execution.h"
#include "core/characters/player.h"
#include "core/combat/combat_action_effects.h"
#include "core/combat/combat_event_property.h"
#include "core/characters/native_player_field_schema.h"
#include "core/combat/native_skill_numeric.h"
#include <bit>
#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
ScenePlayerSkillPropertyHost::ScenePlayerSkillPropertyHost(PlayerRoster& players,std::uint32_t index)
    :players_(players),index_(index){
    if(!players_.Prepared() || index_>=players_.slots_.size() || !players_.slots_[index_].combat_source.Ready())
        throw std::logic_error("Scene Player skill property owner is not ready");
}
std::uint32_t ScenePlayerSkillPropertyHost::ScriptToken()const {
    if(!players_.Prepared() || !players_.slots_[index_].combat_source.Ready())
        throw std::logic_error("Scene Player skill property owner retired");
    return players_.ActorIdentity(index_)+1620u;
}
GameManagerPropertyState ScenePlayerSkillPropertyHost::ReadProperties()const {
    (void)ScriptToken();const auto& source=players_.slots_[index_].combat_source.state_;
    GameManagerPropertyState result;
    std::copy(source.base.begin(),source.base.end(),result.words.begin()+1);
    std::copy_n(source.current.begin(),result.words.size()-85u,result.words.begin()+85);
    return result;
}
void ScenePlayerSkillPropertyHost::WriteProperties(const GameManagerPropertyState& state){
    (void)ScriptToken();auto& source=players_.slots_[index_].combat_source.state_;
    std::copy_n(state.words.begin()+1,84,source.base.begin());
    std::copy(state.words.begin()+85,state.words.end(),source.current.begin());
}
std::vector<PlayerSkillContext>& ScenePlayerSkillPropertyHost::Timed(){
    (void)ScriptToken();return players_.slots_[index_].combat_source.state_.timed;
}
std::vector<PlayerSkillContext>& ScenePlayerSkillPropertyHost::Permanent(){
    (void)ScriptToken();return players_.slots_[index_].combat_source.state_.permanent;
}
ScenePlayerSkillExecution::ScenePlayerSkillExecution(CombatSkillSystemOwner& system,IScenePlayerSkillPropertyHost& host)
    :system_(system),host_(host),token_(host.ScriptToken()) {
    if(!token_)throw std::invalid_argument("Scene Player script token is zero");
    system_.BindExecution(*this);
    try {system_.RegisterExecutionToken(*this,token_);}
    catch(...) {system_.UnbindExecution(*this);throw;}
}
ScenePlayerSkillExecution::~ScenePlayerSkillExecution(){
    system_.UnregisterExecutionToken(*this,token_);system_.UnbindExecution(*this);
}
void ScenePlayerSkillExecution::Check(std::uint32_t token)const {
    if(token!=token_ || host_.ScriptToken()!=token_)throw std::invalid_argument("foreign Scene Player script token");
}
void ScenePlayerSkillExecution::Process(std::uint32_t skill) {
    Check(token_);system_.ProcessSkillRecord(skill,token_,token_,token_);
}
void ScenePlayerSkillExecution::ActorEvent(std::uint32_t slot,std::uint32_t actor,
    std::uint32_t,std::uint32_t,std::uint32_t target){
    Check(actor);Check(target);
    if(slot!=288u && slot!=292u)throw std::logic_error("unexpected Scene Player actor event");
}
void ScenePlayerSkillExecution::TargetEvent(std::uint32_t slot,std::uint32_t target,
    std::uint32_t actor,std::uint32_t,std::uint32_t){
    Check(target);Check(actor);
    if(slot!=316u && slot!=320u)throw std::logic_error("unexpected Scene Player target event");
}
void ScenePlayerSkillExecution::InvokeCallback(std::uint32_t callback,std::uint32_t skill,
    std::uint32_t context,std::uint32_t actor,std::uint32_t target){
    Check(context);Check(actor);Check(target);
    class Effects final:public ICombatScalarEffectsRuntime {
    public:
        Effects(CombatSkillSystemOwner& s,IScenePlayerSkillPropertyHost& h,std::uint32_t t):system(s),host(h),token(t){}
        std::uint32_t ReadWord(std::uint32_t address) override{return system.ReadSkillWord(address);}
        std::int64_t FloatToInt(float value) override{return TruncateSkillFloat(value);}
        std::int32_t SetProperty(std::uint32_t target,std::uint32_t kind,std::uint32_t bits) override {
            if(target!=token || host.ScriptToken()!=token)throw std::invalid_argument("foreign Scene Player property target");
            auto state=host.ReadProperties();
            (void)GameManagerPropertyAccess::SetFloatGroup4(state,static_cast<std::int32_t>(kind),std::bit_cast<float>(bits));
            host.WriteProperties(state);return static_cast<std::int32_t>(kind);
        }
        CombatSkillSystemOwner& system;IScenePlayerSkillPropertyHost& host;std::uint32_t token;
    } effects(system_,host_,token_);
    if(CombatActionEffects::TryScalarCallback(callback,skill,target,effects) || callback==0x7e1840u)return;
    if(callback==0x580550u){
        class Indexed final : public ICombatIndexedEffectsRuntime, public ICombatEventPropertyRuntime {
        public:
            Indexed(CombatSkillSystemOwner& s,IScenePlayerSkillPropertyHost& h,std::uint32_t t)
                :system(s),host(h),token(t),bindings(NativePlayerFieldSchema::ScriptBindings()){}
            std::uint32_t ReadWord(std::uint32_t address) override{return system.ReadSkillWord(address);}
            void WriteWord(std::uint32_t,std::uint32_t) override{throw std::logic_error("Scene indexed event cannot write descriptors");}
            std::uint8_t ReadByte(std::uint32_t address) override{return system.ReadSkillByte(address);}
            void WriteByte(std::uint32_t,std::uint8_t) override{throw std::logic_error("Scene indexed event cannot write guards");}
            std::int64_t FloatToInt(float value) override{return TruncateSkillFloat(value);}
            std::uint32_t LookupEvent(std::int32_t index) override{return system.PropertyEvent(static_cast<std::uint32_t>(index));}
            std::int32_t DispatchEvent(std::uint32_t event,std::uint32_t actor,std::uint32_t bits) override{
                return CombatEventProperty::IncrementFloatProperty(event,actor,std::bit_cast<float>(bits),*this);
            }
            std::uint32_t Index(EventAttributeValue& value,std::uint32_t property) const {
                if(value.value_bits!=token || host.ScriptToken()!=token || property<2000u || property-2000u>=bindings.size())
                    throw std::invalid_argument("foreign Scene indexed event property");
                const auto& binding=bindings[property-2000u];
                if(binding.getter_callback!=0x588c00u || binding.setter_callback!=0x588c70u || binding.callback_index>=7u)
                    throw std::logic_error("Scene indexed event is not a race attack property");
                return binding.callback_index;
            }
            float GetAsAttribute(EventAttributeValue& value,std::uint32_t property) override{
                return static_cast<float>(GameManagerPropertyAccess::GetFloatGroup5(host.ReadProperties(),Index(value,property)));
            }
            int SetFromAttribute(EventAttributeValue& value,std::uint32_t property,std::uint32_t bits) override{
                const auto index=Index(value,property);auto state=host.ReadProperties();
                (void)GameManagerPropertyAccess::SetFloatGroup5(state,index,std::bit_cast<float>(bits));
                host.WriteProperties(state);return static_cast<int>(index);
            }
            bool ResetWaitable(std::uint32_t) override{throw std::logic_error("Scene indexed event has no waitable owner");}
            CombatSkillSystemOwner& system;IScenePlayerSkillPropertyHost& host;std::uint32_t token;
            std::vector<ScriptBindingSpec> bindings;
        } indexed(system_,host_,token_);
        (void)CombatActionEffects::DispatchIndexed(skill,target,indexed);return;
    }
    throw std::logic_error("Scene Player skill callback is not bound: "+std::to_string(callback));
}
}
