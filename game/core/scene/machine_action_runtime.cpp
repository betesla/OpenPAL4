#include "core/scene/machine_action_runtime.h"
#include "core/characters/actor_playback.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include "core/session/game_data_static_paths.h"
#include "core/base/string_case_utilities.h"
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
void Require(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}
}
struct MachineActionRuntime::Impl {
    ObjectMemory& memory;
    TaskStateViews& views;
    GomTaskBase base;
    std::uint32_t owner;
    ActorPlayback* playback;
    std::function<void(std::string_view)> sound;
    // Only allocation ownership is tracked here; actual task records contain
    // the pointers/lengths consumed by the shared task implementation.
    std::map<std::uint32_t, std::uint32_t> strings;

    Impl(ObjectMemory& m, TaskStateViews& v, ScriptObjectTaskRuntime& t,
         std::uint32_t o, ActorPlayback* p, std::function<void(std::string_view)> s)
        : memory(m), views(v), base(t), owner(o), playback(p), sound(std::move(s)) {
        Require(owner && owner <= 0xfffffe00u && bool(sound),
                "incomplete Machine action services");
        (void)memory.ReadDword(owner + 0x1b0u);
    }
    ActorPlayback& Animation(std::uint32_t address) const {
        Require(address == owner + 0x1dcu, "foreign Machine animation");
        Require(playback != nullptr, "Machine action task requires an authored animation table");
        return *playback;
    }
    std::string CString(std::uint32_t address) {
        std::string text;
        if (!address) return text;
        for (std::uint32_t i = 0; i < 4096; ++i) {
            const auto c = memory.ReadByte(address + i);
            if (!c) return text;
            // Original action identifiers are ASCII. Locale-dependent byte
            // case conversion outside this domain requires separate evidence.
            Require(c < 128, "non-ASCII Machine action identifier");
            text.push_back(static_cast<char>(c));
        }
        throw std::length_error("Machine action identifier budget");
    }
};
MachineActionRuntime::MachineActionRuntime(ObjectMemory& m, TaskStateViews& v,
    ScriptObjectTaskRuntime& t, std::uint32_t o, ActorPlayback* p,
    std::function<void(std::string_view)> s)
    : impl_(std::make_unique<Impl>(m, v, t, o, p, std::move(s))) {}
MachineActionRuntime::~MachineActionRuntime() = default;
void MachineActionRuntime::BaseConstruct(std::uint32_t p) {
    (void)impl_->base.Construct(impl_->views.TaskStateAt(p));
}
std::uint32_t MachineActionRuntime::BaseDestruct(std::uint32_t p) {
    return impl_->base.Destroy(impl_->views.TaskStateAt(p));
}
std::uint32_t MachineActionRuntime::ReadWord(std::uint32_t p) { return impl_->memory.ReadDword(p); }
std::uint8_t MachineActionRuntime::ReadByte(std::uint32_t p) { return impl_->memory.ReadByte(p); }
void MachineActionRuntime::WriteWord(std::uint32_t p, std::uint32_t v) { impl_->memory.WriteDword(p, v); }
void MachineActionRuntime::WriteByte(std::uint32_t p, std::uint8_t v) { impl_->memory.WriteByte(p, v); }
void MachineActionRuntime::InitializeEmptyString(std::uint32_t p) {
    Require(!impl_->strings.contains(p), "live Machine action string overwritten");
    impl_->strings.emplace(p, 0);
    for (auto offset : {0u, 4u, 8u}) WriteWord(p + offset, 0);
}
void MachineActionRuntime::CleanupString(std::uint32_t p) {
    auto& allocation = impl_->strings.at(p);
    Require(ReadWord(p) == allocation, "Machine action string ownership changed");
    if (allocation) (void)impl_->memory.Free(allocation);
    allocation = 0;
    for (auto offset : {0u, 4u, 8u}) WriteWord(p + offset, 0);
    impl_->strings.erase(p);
}
void MachineActionRuntime::InitializeStringFromCString(std::uint32_t p, std::uint32_t source) {
    const auto text = impl_->CString(source);
    CleanupString(p);
    InitializeEmptyString(p);
    if (text.empty()) return;
    const auto size = static_cast<std::uint32_t>(text.size());
    const auto data = impl_->memory.Allocate(size + 1);
    impl_->strings.at(p) = data;
    for (std::uint32_t i = 0; i <= size; ++i) WriteByte(data + i, static_cast<std::uint8_t>(text[i]));
    WriteWord(p, data);
    WriteWord(p + 4, size);
    WriteWord(p + 8, size + 1);
}
std::string MachineActionRuntime::CurrentAnimationName(std::uint32_t p) {
    return std::string(impl_->Animation(p).Action());
}
std::int32_t MachineActionRuntime::CompareCaseInsensitive(std::uint32_t p, std::string_view current) {
    const auto text = impl_->CString(ReadWord(p));
    return StringCaseUtilities::CompareInsensitive(text.c_str(), std::string(current).c_str());
}
void MachineActionRuntime::SetAnimation(std::uint32_t p, std::uint32_t name) {
    // Original virtual Select ignores a missing action's result; Update then
    // completes on name mismatch. Do not turn absence into a fake animation.
    (void)impl_->Animation(p).Select(impl_->CString(name));
}
std::uint32_t MachineActionRuntime::ClearAnimationFlag(std::uint32_t p, std::uint32_t flag) {
    Require(flag <= 1, "non-boolean Machine pause flag");
    impl_->Animation(p).SetPause(flag != 0);
    return flag;
}
void MachineActionRuntime::SetAnimationFlag(std::uint32_t p, std::uint32_t flag) {
    Require(flag <= 1, "non-boolean Machine restart flag");
    impl_->Animation(p).SetRestart(flag != 0);
}
bool MachineActionRuntime::AnimationFlag(std::uint32_t p) {
    return impl_->Animation(p).Completed();
}
float MachineActionRuntime::AnimationLength(std::uint32_t p) {
    return impl_->Animation(p).Duration();
}
void MachineActionRuntime::SetAnimationTime(std::uint32_t p, float time) {
    impl_->Animation(p).Seek(time);
}
std::string MachineActionRuntime::ReadStringRecord(std::uint32_t p) {
    for (const auto path : {GameDataPath::Data, GameDataPath::Sound}) {
        const auto& spec = GameDataStaticPaths::Spec(path);
        if (p == spec.global_address) return std::string(spec.path);
    }
    throw std::invalid_argument("foreign Machine action sound path");
}
bool MachineActionRuntime::AppendSoundSuffix(std::string& path, std::string_view suffix) {
    path.append(suffix); return true;
}
void MachineActionRuntime::PlayMusic(std::string_view path, std::uint32_t mode) {
    Require(mode == 1, "unexpected Machine action sound mode"); impl_->sound(path);
}
} // namespace pal4::portable
