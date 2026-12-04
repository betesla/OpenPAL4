#pragma once

#include <cstdint>
#include <memory>

namespace pal4::portable {
// Live session owner for the original PetManager and its constructed base
// members. Loading and rendering a populated pet require additional owners.
class ChapterPetOwner final {
public:
    ChapterPetOwner();
    ~ChapterPetOwner();
    ChapterPetOwner(const ChapterPetOwner&) = delete;
    ChapterPetOwner& operator=(const ChapterPetOwner&) = delete;
    [[nodiscard]] std::uint32_t Identity() const;
    [[nodiscard]] bool Enabled() const;
    void InitializeStoredData();
    void Render(std::uint32_t camera);
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
