#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace pal4::portable {
class IChapterPalObject {
public:
    virtual ~IChapterPalObject() = default;
    [[nodiscard]] virtual std::uint32_t Identity() const noexcept = 0;
    virtual void Render(std::uint32_t camera) = 0;
    virtual void Update(float elapsed) = 0;
};

// Owns registered objects and dispatches original virtual slots 8 and 12.
class ChapterPalObjectOwner final {
public:
    ChapterPalObjectOwner();
    ~ChapterPalObjectOwner();
    ChapterPalObjectOwner(const ChapterPalObjectOwner&) = delete;
    ChapterPalObjectOwner& operator=(const ChapterPalObjectOwner&) = delete;
    bool Register(std::string_view name, std::unique_ptr<IChapterPalObject>);
    bool Remove(std::string_view name);
    [[nodiscard]] std::uint32_t Find(std::string_view name) const;
    [[nodiscard]] std::size_t Size() const;
    [[nodiscard]] std::uint32_t Identity() const;
    void Render(std::uint32_t camera);
    void Update(float elapsed);
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
