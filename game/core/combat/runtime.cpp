#include "core/combat/runtime.h"
#include <tinyxml.h>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct ChapterCombatRuntime::Impl {
    State state;
    Arena arena;
    Property property;
    Dispatch dispatch;
    std::unique_ptr<TiXmlElement> temporary;
    std::unique_ptr<TiXmlElement> assigned;
    std::uint32_t temporary_handle{}, assigned_handle{}, next_handle{1};

    std::uint32_t NextHandle() {
        if (!next_handle) throw std::overflow_error("Combat XML handle space exhausted");
        return next_handle++;
    }
};

ChapterCombatRuntime::ChapterCombatRuntime(State state, Arena arena, Property property,
                                           Dispatch dispatch)
    : impl_(std::make_unique<Impl>()) {
    if (!state || !arena || !property || !dispatch)
        throw std::invalid_argument("Chapter Combat requires all host bindings");
    impl_->state = std::move(state);
    impl_->arena = std::move(arena);
    impl_->property = std::move(property);
    impl_->dispatch = std::move(dispatch);
}
ChapterCombatRuntime::~ChapterCombatRuntime() = default;
std::optional<std::int32_t> ChapterCombatRuntime::CurrentStateId() { return impl_->state(); }
std::string ChapterCombatRuntime::ResolveArenaPath(std::string_view arena) { return impl_->arena(arena); }
void ChapterCombatRuntime::SetCombatProperty110(std::uint32_t value) { impl_->property(value); }
void ChapterCombatRuntime::DispatchCombat(std::uint32_t state, const TiXmlElement& request) {
    if (state != 3 || impl_->temporary || impl_->assigned)
        throw std::logic_error("invalid or overlapping Chapter Combat dispatch");
    auto temporary = std::make_unique<TiXmlElement>(request);
    const auto handle = impl_->NextHandle();
    impl_->temporary = std::move(temporary);
    impl_->temporary_handle = handle;
    struct Cleanup {
        Impl& impl;
        ~Cleanup() { impl.temporary.reset(); impl.temporary_handle = 0; }
    } cleanup{*impl_};
    impl_->dispatch(state, impl_->temporary_handle);
    if (!impl_->assigned)
        throw std::logic_error("PALIV_COMBAT did not assign its request synchronously");
}
void ChapterCombatRuntime::AssignRequest(std::uint32_t handle) {
    if (!impl_->temporary || handle != impl_->temporary_handle || impl_->assigned)
        throw std::logic_error("invalid PALIV_COMBAT request assignment");
    auto copy = std::make_unique<TiXmlElement>(*impl_->temporary);
    const auto assigned_handle = impl_->NextHandle();
    impl_->assigned = std::move(copy);
    impl_->assigned_handle = assigned_handle;
}
std::uint32_t ChapterCombatRuntime::AssignedRequest() const noexcept { return impl_->assigned_handle; }
const TiXmlElement& ChapterCombatRuntime::Resolve(std::uint32_t handle) const {
    if (handle && handle == impl_->temporary_handle) return *impl_->temporary;
    if (handle && handle == impl_->assigned_handle) return *impl_->assigned;
    throw std::out_of_range("unknown Combat XML handle");
}
void ChapterCombatRuntime::ClearAssignedRequest() {
    if (impl_->temporary) throw std::logic_error("cannot clear Combat request during dispatch");
    impl_->assigned.reset();
    impl_->assigned_handle = 0;
}
}
