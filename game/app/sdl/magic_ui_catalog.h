#pragma once

#include "core/combat/magic_window_skill_catalog.h"
#include "core/combat/magic_window_stunt_image_updater.h"
#include <cstdint>
#include <string>
#include <vector>

namespace pal4::portable { struct OriginalTable; }

// Owns the original Magic table values and stable logical text tokens. Tokens
// are indices, never pointers truncated to the original 32-bit ABI.
class ChapterMagicUiCatalog final {
public:
    explicit ChapterMagicUiCatalog(const pal4::portable::OriginalTable&);
    const std::vector<pal4::MagicDbSkillRecord>& Records() const noexcept;
    const std::string& Name(std::uint32_t token) const;
    const std::string& Description(std::uint32_t key) const;
    const std::string& Property(std::uint32_t key) const;
private:
    struct Text { std::string name, description, property; };
    const Text& Find(std::uint32_t key) const;
    std::vector<pal4::MagicDbSkillRecord> records_;
    std::vector<Text> texts_;
};

class ChapterStuntUiCatalog final {
public:
    explicit ChapterStuntUiCatalog(const pal4::portable::OriginalTable&);
    const pal4::MagicDbStuntRecord* Find(std::uint32_t key) const noexcept;
    const std::string& Name(std::uint32_t token) const;
    const std::string& Description(std::uint32_t key) const;
    const std::string& Property(std::uint32_t key) const;
private:
    struct Text { std::string name, description, property; };
    std::size_t Index(std::uint32_t key) const;
    std::vector<pal4::MagicDbStuntRecord> records_;
    std::vector<Text> texts_;
};
