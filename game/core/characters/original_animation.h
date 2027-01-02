#pragma once
#include "core/characters/actor.h"
#include <span>
#include <functional>
#include <map>
#include <memory>
#include <string_view>
namespace pal4::portable {
// Match the three scene/character retention budgets: backing ANM, decoded
// tracks and their key arrays. Count reserved storage, not just live keys.
inline std::size_t OriginalClipStorageBytes(const AnimationClip& clip) noexcept {
    auto bytes=clip.tracks.capacity()*sizeof(AnimationTrack);
    if(clip.original_bytes)bytes+=clip.original_bytes->capacity();
    for(const auto& track:clip.tracks)bytes+=track.keys.capacity()*sizeof(AnimationKey);
    return bytes;
}

// Validate a real ANM even when its clump has no bindable HAnim hierarchy.
void ValidateOriginalAnimation(std::span<const std::uint8_t> bytes,std::string_view name);
// Node order matches the DFF HAnim hierarchy; values index the DFF frame list.
std::vector<std::uint32_t> ReadDffAnimationHierarchy(std::span<const std::uint8_t> dff);
AnimationClip ReadOriginalAnimation(std::span<const std::uint8_t> anm,std::string_view name,
                                    std::span<const std::uint32_t> hierarchy);
// 调用方负责读取器依赖的生命周期；本对象只弱引用已解析动作，供同一线程使用。
class OriginalAnimationStore {
public:
    // Optional index-only admission check from the same mounted package as
    // read_. Custom readers without a size contract are never speculated on.
    using MemberFits=std::function<bool(std::string_view,std::size_t)>;
    OriginalAnimationStore(std::vector<std::uint32_t> hierarchy,std::vector<std::string> names,
                           std::function<std::vector<std::uint8_t>(std::string_view)> read,
                           MemberFits fits={});
    bool CanWarm(std::string_view name,std::size_t limit) const {
        return fits_ && clips_.contains(name) && fits_(name,limit);
    }
    std::shared_ptr<const AnimationClip> Get(std::string_view name);
    std::shared_ptr<const AnimationClip> Resident(std::string_view name) const {
        const auto it=clips_.find(name);
        return it==clips_.end() ? nullptr : it->second.lock();
    }
private:
    std::vector<std::uint32_t> hierarchy_;
    std::map<std::string,std::weak_ptr<const AnimationClip>,std::less<>> clips_;
    std::function<std::vector<std::uint8_t>(std::string_view)> read_;
    MemberFits fits_;
};
// Named target for the lazy CPK reader. Only this loader supports warming an
// immutable clip without running an arbitrary actor's selection callbacks.
struct OriginalAnimationLoader {
    std::shared_ptr<OriginalAnimationStore> store;
    std::shared_ptr<const AnimationClip> operator()(std::string_view name) const {
        return store->Get(name);
    }
};
// Replaces the existing clip set atomically, retaining its names and frame contract.
void LoadOriginalAnimations(Actor& actor,std::span<const std::uint8_t> dff,
                            const std::function<std::vector<std::uint8_t>(std::string_view)>& read);
}
