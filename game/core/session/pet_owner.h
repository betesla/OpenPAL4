#pragma once

#include <cstdint>
#include <memory>

namespace pal4::portable {
class ArenaSource;
class ChapterSceneRenderer;
class PlayerRoster;

// Owns the original PetManager state and the optional 339 world actor.
class ChapterPetOwner final {
public:
    ChapterPetOwner();
    ~ChapterPetOwner();
    ChapterPetOwner(const ChapterPetOwner&) = delete;
    ChapterPetOwner& operator=(const ChapterPetOwner&) = delete;
    [[nodiscard]] std::uint32_t Identity() const;
    [[nodiscard]] bool Enabled() const;
    [[nodiscard]] bool Attached() const;
    void SetEnabled(bool enabled);
    void Detach();
    void Update(ArenaSource&, ChapterSceneRenderer&, const PlayerRoster&,
                std::uint32_t control_mode, bool control_active, float elapsed);
    void InitializeStoredData();
    void Render(std::uint32_t camera);
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
