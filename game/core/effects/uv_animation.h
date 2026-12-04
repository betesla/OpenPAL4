#pragma once
#include "core/scene/scene.h"
#include <memory>
#include <span>
#include <functional>

namespace pal4::portable {
using UvAnimationSlots=std::array<std::string,8>;
struct UvMaterialAnimationState {
    UvAnimationSlots slots;
    std::array<float,8> times{};
    std::array<UvTransform,2> matrices{kIdentityUv,kIdentityUv};
    bool operator==(const UvMaterialAnimationState&)const=default;
};
struct UvAnimationPlaybackState {
    // Immutable CPU asset identity, valid across graphics engine generations.
    std::shared_ptr<const std::vector<std::uint8_t>> source;
    std::vector<UvMaterialAnimationState> materials;
    bool operator==(const UvAnimationPlaybackState& other)const {
        return materials==other.materials && bool(source)==bool(other.source) && (!source||*source==*other.source);
    }
};
class UvAnimationPlayback;
// Owns decoded animation data, never an extracted file. NULL owns a CPU engine;
// GL3 borrows the device's started engine and must be destroyed before it stops.
class UvAnimationDictionary {
public:
    explicit UvAnimationDictionary(std::span<const std::uint8_t> bytes);
    explicit UvAnimationDictionary(std::shared_ptr<const std::vector<std::uint8_t>> bytes);
    ~UvAnimationDictionary();
    UvAnimationDictionary(const UvAnimationDictionary&)=delete;
    UvAnimationDictionary& operator=(const UvAnimationDictionary&)=delete;
    // Return one appearance per original draw, preserving material colors.
    // Missing bound animations fail explicitly instead of substituting a dummy.
    std::vector<DrawAppearance> Evaluate(const Scene& scene,float seconds) const;
    std::unique_ptr<UvAnimationPlayback> Bind(std::span<const UvAnimationSlots>)const;
    // Library stream-reader scope. Callback must not re-enter this adapter.
    // Validate all material names first, so streaming cannot create dummy keys.
    void WithCurrent(std::span<const UvAnimationSlots>,const std::function<void()>& read)const;
private:
    friend class UvAnimationPlayback;
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
// One actual material per entry, never merged by animation name. Advance and
// Apply are separate to preserve the game's update order. Draw only reads data.
class UvAnimationPlayback final {
public:
    ~UvAnimationPlayback();
    UvAnimationPlayback(const UvAnimationPlayback&)=delete;
    UvAnimationPlayback& operator=(const UvAnimationPlayback&)=delete;
    void Advance(std::size_t material,float elapsed);
    void ValidateAdvance(std::size_t material,float elapsed)const;
    void Apply(std::size_t material);
    std::array<UvTransform,2> Matrices(std::size_t material)const;
    UvAnimationPlaybackState Capture()const;
    void Restore(const UvAnimationPlaybackState&);
private:
    friend class UvAnimationDictionary;
    struct Impl;std::unique_ptr<Impl> impl_;
    explicit UvAnimationPlayback(std::unique_ptr<Impl>);
};
}
