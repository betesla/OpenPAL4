#include "core/combat/combat_actor_registry.h"
#include <map>
#include <limits>
#include <stdexcept>
#include <variant>

namespace pal4::portable {
struct CombatActorRegistry::Impl {
    using Model=std::variant<CombatMonsterModel*,CombatPlayerModel*>;
    struct Entry {Model model;std::size_t leases{};};
    std::map<std::uint32_t,Entry> actors;
    std::uint32_t next{1};

    template<class T> std::optional<std::uint32_t> Find(const T& model) const noexcept {
        for(const auto& [identity,entry]:actors)
            if(const auto* value=std::get_if<T*>(&entry.model);value && *value==&model)return identity;
        return {};
    }
    template<class T> std::uint32_t Register(T& model) {
        if(Find(model))throw std::logic_error("Combat actor already registered");
        if(!next)throw std::overflow_error("Combat actor identity space exhausted");
        const auto identity=next;
        actors.emplace(identity,Entry{&model,0});
        ++next;
        return identity;
    }
    const Model& Resolve(std::uint32_t identity) const {
        const auto it=actors.find(identity);
        if(it==actors.end())throw std::out_of_range("unknown Combat actor identity");
        return it->second.model;
    }
    template<class T> T& ResolveAs(std::uint32_t identity) const {
        const auto* value=std::get_if<T*>(&Resolve(identity));
        if(!value)throw std::invalid_argument("Combat actor identity has another kind");
        return **value;
    }
};
CombatActorRegistry::CombatActorRegistry():impl_(std::make_unique<Impl>()){}
CombatActorRegistry::~CombatActorRegistry(){
    for(const auto& [identity,entry]:impl_->actors){(void)identity;if(entry.leases)std::terminate();}
}
std::uint32_t CombatActorRegistry::Register(CombatMonsterModel& model){return impl_->Register(model);}
std::uint32_t CombatActorRegistry::Register(CombatPlayerModel& model){return impl_->Register(model);}
void CombatActorRegistry::Unregister(std::uint32_t identity){
    const auto it=impl_->actors.find(identity);
    if(it==impl_->actors.end())throw std::out_of_range("unknown Combat actor retirement");
    if(it->second.leases)throw std::logic_error("Combat actor has active owners");
    impl_->actors.erase(it);
}
CombatActorRegistry::Lease CombatActorRegistry::Retain(std::uint32_t identity){
    const auto it=impl_->actors.find(identity);
    if(it==impl_->actors.end())throw std::out_of_range("unknown Combat actor lease");
    if(it->second.leases==std::numeric_limits<std::size_t>::max())throw std::overflow_error("Combat actor lease count exhausted");
    ++it->second.leases;return Lease(*this,identity);
}
void CombatActorRegistry::Release(std::uint32_t identity) noexcept{
    const auto it=impl_->actors.find(identity);
    if(it==impl_->actors.end() || !it->second.leases)std::terminate();
    --it->second.leases;
}
CombatActorRegistry::Lease::~Lease(){Reset();}
CombatActorRegistry::Lease::Lease(Lease&& other) noexcept:owner_(other.owner_),identity_(other.identity_){other.owner_=nullptr;other.identity_=0;}
CombatActorRegistry::Lease& CombatActorRegistry::Lease::operator=(Lease&& other) noexcept{
    if(this!=&other){Reset();owner_=other.owner_;identity_=other.identity_;other.owner_=nullptr;other.identity_=0;}return *this;
}
void CombatActorRegistry::Lease::Reset() noexcept{if(owner_){owner_->Release(identity_);owner_=nullptr;identity_=0;}}
bool CombatActorRegistry::Contains(std::uint32_t identity) const noexcept{return impl_->actors.contains(identity);}
std::size_t CombatActorRegistry::BorrowCount(std::uint32_t identity) const {
    const auto it=impl_->actors.find(identity);
    if(it==impl_->actors.end())throw std::out_of_range("unknown Combat actor identity");
    return it->second.leases;
}
CombatActorKind CombatActorRegistry::Kind(std::uint32_t identity) const {
    return std::holds_alternative<CombatMonsterModel*>(impl_->Resolve(identity))?CombatActorKind::monster:CombatActorKind::player;
}
CombatMonsterModel& CombatActorRegistry::Monster(std::uint32_t identity) const{return impl_->ResolveAs<CombatMonsterModel>(identity);}
CombatPlayerModel& CombatActorRegistry::Player(std::uint32_t identity) const{return impl_->ResolveAs<CombatPlayerModel>(identity);}
std::optional<std::uint32_t> CombatActorRegistry::Find(const CombatMonsterModel& model) const noexcept{return impl_->Find(model);}
std::optional<std::uint32_t> CombatActorRegistry::Find(const CombatPlayerModel& model) const noexcept{return impl_->Find(model);}
std::size_t CombatActorRegistry::Size() const noexcept{return impl_->actors.size();}
std::vector<std::uint32_t> CombatActorRegistry::ActorIds() const {
    std::vector<std::uint32_t> result;
    result.reserve(impl_->actors.size());
    for (const auto& [identity, entry] : impl_->actors) {
        (void)entry;
        result.push_back(identity);
    }
    return result;
}
}
