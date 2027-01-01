#pragma once
#include "core/scripting/script_stack.h"
#include <cstddef>

namespace pal4::portable {
// Only a host-selected and authenticated package may install a spec. Source
// and save data are deliberately separate: a save cannot supply code or a map.
struct StoryBase {
    std::string world,room;
    std::int32_t story{};
    std::vector<std::int32_t> party;
    std::int32_t leader{};
    bool operator==(const StoryBase&) const = default;
};
struct StorySpec {
    std::string package,episode,world,room,entry;
    std::int32_t story{};
    StoryBase challenge;
    std::int32_t monster{};
    std::string line,voice;
};
StorySpec ReadStorySpec(std::string_view text);

enum class StoryWait {loadRoom,dialogue,battle,retry,reward,returnBase};
enum class StoryResult {loaded,advance,won,lost,retry,committed,skip,cancel,failed};
std::string_view StoryWaitName(StoryWait) noexcept;
struct StoryRequest {
    StoryWait wait{};
    StoryBase view;
    std::string line,voice,eventKey;
    std::int32_t monster{};
    std::uint64_t generation{},sequence{},instance{};
    bool operator==(const StoryRequest&) const = default;
};

class LayerStory final:public IScriptEntryGate {
public:
    LayerStory(StorySpec,StoryBase,std::uint64_t generation,std::span<const std::byte> saved={});
    LayerStory(const LayerStory&)=delete;
    LayerStory& operator=(const LayerStory&)=delete;
    std::optional<StoryRequest> Pending() const {return pending_;}
    const StoryBase& View() const noexcept {return away_?spec_.challenge:base_;}
    const StoryBase& Base() const noexcept {return base_;}
    bool Complete(const StoryRequest&,StoryResult);
    bool PresentDialogue(ScriptStack&);
    // An absent result means defer the entire save, not "write an empty layer".
    std::optional<std::vector<std::byte>> Save() const;
    bool Committed() const noexcept {return committed_;}
    bool Finished() const noexcept {return finished_;}
    bool NeedsResume() const noexcept {return needs_resume_;}
    std::string RewardKey() const;
private:
    bool Enter(std::string_view,std::string_view,std::int32_t) override;
    ScriptEntryAction Action() const noexcept override {return action_;}
    void DialogueClosed(bool success) override;
    void Detached(bool handoff) noexcept override;
    void Issue(StoryWait);
    void Return(bool resume);
    void Restore(std::span<const std::byte>);

    StorySpec spec_;
    StoryBase base_;
    std::uint64_t generation_{},sequence_{},instance_{};
    std::optional<StoryRequest> pending_;
    StoryWait reenter_{StoryWait::dialogue};
    ScriptEntryAction action_{ScriptEntryAction::resume};
    bool away_{},resume_{},native_line_{},committed_{},finished_{},needs_resume_{};
};
} // namespace pal4::portable
