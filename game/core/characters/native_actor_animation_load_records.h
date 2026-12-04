#pragma once

#include "core/objects/native_base_object_memory.h"
#include "core/characters/native_animation_event_storage.h"
#include <memory>
#include <string_view>

namespace pal4 {

// The actual TAB and clip records used while SDK clips load, then adopted by
// the game object's animation state. The supplied memory must outlive both.
class NativeActorAnimationLoadRecords final {
public:
    class Clip final {
    public:
        ~Clip();
        [[nodiscard]] std::string_view Path() const;
    private:
        friend class NativeActorAnimationLoadRecords;
        struct Impl;
        explicit Clip(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> impl_;
    };
    NativeActorAnimationLoadRecords(IStringBufferStorageRuntime& memory,
        std::string_view base_path, std::string_view model);
    ~NativeActorAnimationLoadRecords();
    NativeActorAnimationLoadRecords(const NativeActorAnimationLoadRecords&) = delete;
    NativeActorAnimationLoadRecords& operator=(const NativeActorAnimationLoadRecords&) = delete;
    [[nodiscard]] std::string_view TablePath() const;
    void AppendAction(std::string_view action, std::string_view suffix);
    void AllocateClips();
    [[nodiscard]] std::unique_ptr<Clip> BeginClip(std::uint32_t index);
    void SetAnimation(std::uint32_t index, std::uint32_t animation);
    void LoadEvents(std::uint32_t index, const NativeAnimationEventStorage::Reader& reader);
    void Finish();
    void AdoptInto(IStringBufferStorageRuntime& memory, std::uint32_t object);
    [[nodiscard]] std::uint32_t Records() const;
    // Existing mode-string fields; does not change plain LoadClump buffers.
    static void AssignText(IStringBufferStorageRuntime& memory, std::uint32_t field,
                           std::string_view text);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4
