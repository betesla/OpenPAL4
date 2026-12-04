#include "core/scripting/native_script_event_router.h"
#include <algorithm>
#include <list>
#include <map>
#include <unordered_map>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4 {
class NativeScriptEventRouter::Impl {
public:
    struct Entry { std::uint32_t handle, mode; Callback callback; bool active = true; };
    struct Group { std::list<Entry> entries; std::uint32_t count{}; };
    struct Position { Group* group; std::list<Entry>::iterator entry; };
    std::map<std::string, std::uint32_t, std::less<>> names;
    std::map<std::uint32_t, Group> groups;
    std::unordered_map<std::uint32_t, Position> handles;
    std::uint32_t next_handle = 1u;
    unsigned dispatch_depth{};
    bool paused{};
    std::map<const void*, const void*> typed_owners;
    std::map<const void*, unsigned> active_typed_owners;
    const void* current_typed_owner{};
    void Collect() noexcept {
        if (dispatch_depth) return;
        for (auto& [key, group] : groups)
            group.entries.remove_if([](const Entry& e) { return !e.active; });
    }
    struct DispatchScope {
        Impl& owner;
        explicit DispatchScope(Impl& p) : owner(p) { ++owner.dispatch_depth; }
        ~DispatchScope() { --owner.dispatch_depth; owner.Collect(); }
    };
};
NativeScriptEventRouter::NativeScriptEventRouter() : impl_(std::make_unique<Impl>()) {}
NativeScriptEventRouter::~NativeScriptEventRouter() = default;
std::uint32_t NativeScriptEventRouter::Key(std::string_view name) {
    if (name.empty() || name.find('\0') != std::string_view::npos)
        throw std::invalid_argument("PAL4 event name");
    auto& p = *impl_;
    const auto found = p.names.find(name);
    if (found != p.names.end()) return found->second;
    if (p.names.size() >= std::numeric_limits<std::uint32_t>::max())
        throw std::overflow_error("PAL4 event key space exhausted");
    const auto key = static_cast<std::uint32_t>(p.names.size() + 1u);
    p.names.emplace(std::string(name), key);
    return key;
}
std::uint32_t NativeScriptEventRouter::Subscribe(std::uint32_t key,
    std::uint32_t mode, Callback callback) {
    auto& p = *impl_;
    if (!key || key > p.names.size() || !callback)
        throw std::invalid_argument("PAL4 event subscription");
    if (!p.next_handle) throw std::overflow_error("PAL4 event handle space exhausted");
    auto& group = p.groups[key];
    const auto position = std::find_if(group.entries.begin(), group.entries.end(),
        [mode](const Impl::Entry& e) { return e.mode >= mode; });
    const auto handle = p.next_handle++;
    auto entry = group.entries.insert(position, {handle, mode, std::move(callback)});
    try { p.handles.emplace(handle, Impl::Position{&group, entry}); }
    catch (...) { group.entries.erase(entry); throw; }
    ++group.count;
    return handle;
}
bool NativeScriptEventRouter::Unsubscribe(std::uint32_t handle) noexcept {
    auto& p = *impl_;
    const auto found = p.handles.find(handle);
    if (found == p.handles.end()) return false;
    auto& group = *found->second.group;
    auto entry = found->second.entry;
    entry->active = false;
    --group.count;
    p.handles.erase(found);
    if (!p.dispatch_depth) group.entries.erase(entry);
    return true;
}
std::uint32_t NativeScriptEventRouter::Dispatch(std::uint32_t key, std::uint32_t payload) {
    return DispatchImpl(key,payload,nullptr);
}
std::uint32_t NativeScriptEventRouter::DispatchImpl(std::uint32_t key,std::uint32_t payload,const void* typed_owner) {
    auto& p = *impl_;
    if (p.paused) return 0u;
    const auto found = p.groups.find(key);
    if (found == p.groups.end()) return 0u;
    auto& group = found->second;
    Impl::DispatchScope scope(p);
    if(typed_owner)++p.active_typed_owners[typed_owner];
    const auto previous=p.current_typed_owner;p.current_typed_owner=typed_owner;
    struct Restore {Impl& owner;const void* value;const void* typed;~Restore(){if(typed && !--owner.active_typed_owners[typed])owner.active_typed_owners.erase(typed);owner.current_typed_owner=value;}} restore{p,previous,typed_owner};
    for (auto it = group.entries.begin(); it != group.entries.end(); ++it) {
        if (!it->active) continue;
        // Hold a callable copy across removal/clear by its own callback.
        auto callback = it->callback;
        callback(payload);
    }
    return group.count;
}
void NativeScriptEventRouter::ClaimTypedPayloadOwner(const void* owner){
    static const int default_domain{};
    ClaimTypedPayloadOwner(owner,&default_domain);
}
void NativeScriptEventRouter::ClaimTypedPayloadOwner(const void* owner,const void* domain){
    if(!owner || !domain || impl_->typed_owners.contains(owner) ||
       std::any_of(impl_->typed_owners.begin(),impl_->typed_owners.end(),[domain](const auto& entry){return entry.second==domain;}))
        throw std::logic_error("PAL4 typed event owner already claimed");
    impl_->typed_owners.emplace(owner,domain);
}
void NativeScriptEventRouter::ReleaseTypedPayloadOwner(const void* owner){
    if(!owner || !impl_->typed_owners.contains(owner) || impl_->active_typed_owners.contains(owner))
        throw std::logic_error("PAL4 typed event owner cannot be released");
    impl_->typed_owners.erase(owner);
}
std::uint32_t NativeScriptEventRouter::DispatchTyped(std::string_view name,std::uint32_t payload,const void* owner){
    auto& p=*impl_;if(!owner || !p.typed_owners.contains(owner))throw std::logic_error("foreign PAL4 typed event owner");
    const auto named=p.names.find(name);if(named==p.names.end())return 0;
    return DispatchImpl(named->second,payload,owner);
}
const void* NativeScriptEventRouter::CurrentTypedPayloadOwner() const noexcept{return impl_->current_typed_owner;}
std::uint32_t NativeScriptEventRouter::Dispatch(std::string_view name, std::uint32_t payload) {
    const auto found = impl_->names.find(name);
    return found == impl_->names.end() ? 0u : Dispatch(found->second, payload);
}
void NativeScriptEventRouter::Pause(bool paused) noexcept { impl_->paused = paused; }
bool NativeScriptEventRouter::Paused() const noexcept { return impl_->paused; }
void NativeScriptEventRouter::Clear() noexcept {
    auto& p = *impl_;
    p.handles.clear();
    if (!p.dispatch_depth) { p.groups.clear(); return; }
    for (auto& [key, group] : p.groups) {
        group.count = 0u;
        for (auto& entry : group.entries) entry.active = false;
    }
}
std::uint32_t NativeScriptEventRouter::SubscriptionCount() const noexcept {
    return static_cast<std::uint32_t>(impl_->handles.size());
}
bool NativeScriptEventRouter::Contains(std::uint32_t handle) const noexcept {
    return impl_->handles.contains(handle);
}
bool NativeScriptEventRouter::SubscriptionMatches(std::uint32_t handle,
    std::string_view name,std::uint32_t mode) const noexcept {
    const auto& p=*impl_;
    const auto named=p.names.find(name);
    const auto subscription=p.handles.find(handle);
    if(named==p.names.end() || subscription==p.handles.end())return false;
    const auto group=p.groups.find(named->second);
    return group!=p.groups.end() && subscription->second.group==&group->second &&
        subscription->second.entry->active && subscription->second.entry->mode==mode;
}
}
