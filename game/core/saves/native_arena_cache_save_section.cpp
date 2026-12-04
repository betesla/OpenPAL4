#include "core/scene/native_arena_cache_save_section.h"

#include <cstring>
#include <bit>
#include <limits>

namespace pal4 {
namespace {

class Reader final {
public:
    explicit Reader(const std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    [[nodiscard]] bool Word(std::uint32_t& value) {
        if (bytes_.size() - offset_ < sizeof(value)) return false;
        std::memcpy(&value, bytes_.data() + offset_, sizeof(value));
        offset_ += sizeof(value);
        return true;
    }

    [[nodiscard]] bool Text(std::string& value) {
        std::uint32_t length{};
        if (!Word(length) || length > bytes_.size() - offset_) return false;
        value.assign(reinterpret_cast<const char*>(bytes_.data() + offset_),
                     length);
        offset_ += length;
        return true;
    }

    [[nodiscard]] bool Config(BinaryXmlConfig& value) {
        std::size_t length{};
        if (!value.ParsePrefix(bytes_.subspan(offset_), length) || length == 0u)
            return false;
        offset_ += length;
        return true;
    }

    [[nodiscard]] std::size_t Remaining() const { return bytes_.size() - offset_; }
    [[nodiscard]] std::size_t Position() const { return offset_; }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t offset_ = 0u;
};

bool WriteWord(NativeGameSaveArchiveBuffer& archive, const std::uint32_t value) {
    return archive.WriteBytes(std::as_bytes(std::span(&value, 1u)));
}

}  // namespace

std::optional<NativeArenaCacheSection> NativeArenaCacheSaveSection::ParsePrefix(
    const std::span<const std::uint8_t> bytes, std::size_t& consumed) {
    consumed = 0u;
    Reader reader(bytes);
    std::uint32_t entry_count{};
    if (!reader.Word(entry_count) || entry_count > reader.Remaining() / 20u)
        return std::nullopt;
    NativeArenaCacheSection section;
    section.entries.reserve(entry_count);
    for (std::uint32_t index = 0u; index < entry_count; ++index) {
        NativeArenaCacheEntry entry;
        if (!reader.Text(entry.names[0]) || !reader.Text(entry.names[1]))
            return std::nullopt;
        for (auto& group : entry.groups) {
            std::uint32_t count{};
            //51DEA0 consumes only the ID for negative storage-object tags.
            if (!reader.Word(count) || count > reader.Remaining() / 4u)
                return std::nullopt;
            group.reserve(count);
            for (std::uint32_t child = 0u; child < count; ++child) {
                NativeArenaCacheChild item;
                if (!reader.Word(item.id))
                    return std::nullopt;
                if (std::bit_cast<std::int32_t>(item.id) >= 0 && !reader.Config(item.document))
                    return std::nullopt;
                group.push_back(std::move(item));
            }
        }
        if (!reader.Word(entry.minimap_header)) return std::nullopt;
        const auto element_count = entry.minimap_header & 0xffffu;
        if (element_count > reader.Remaining() / 4u) return std::nullopt;
        entry.minimap_elements.reserve(element_count);
        for (std::uint32_t element = 0u; element < element_count; ++element) {
            std::uint32_t count{};
            if (!reader.Word(count) || count > reader.Remaining() / 4u)
                return std::nullopt;
            std::vector<std::uint32_t> words;
            words.reserve(count);
            for (std::uint32_t word = 0u; word < count; ++word) {
                std::uint32_t value{};
                if (!reader.Word(value)) return std::nullopt;
                words.push_back(value);
            }
            entry.minimap_elements.push_back(std::move(words));
        }
        section.entries.push_back(std::move(entry));
    }
    consumed = reader.Position();
    return section;
}

bool NativeArenaCacheSaveSection::Serialize(
    const NativeArenaCacheSection& section) {
    if (section.entries.size() > std::numeric_limits<std::uint32_t>::max() ||
        !WriteWord(archive_, static_cast<std::uint32_t>(section.entries.size())))
        return false;
    for (const auto& entry : section.entries) {
        for (const auto& name : entry.names)
            if (!archive_.WriteMarker(name)) return false;
        for (const auto& group : entry.groups) {
            if (group.size() > std::numeric_limits<std::uint32_t>::max() ||
                !WriteWord(archive_, static_cast<std::uint32_t>(group.size())))
                return false;
            for (const auto& child : group) {
                if (std::bit_cast<std::int32_t>(child.id) < 0) {
                    if (!WriteWord(archive_, child.id)) return false;
                    continue;
                }
                const auto document = child.document.Serialize();
                if (!document || !WriteWord(archive_, child.id) ||
                    !archive_.WriteBytes(std::as_bytes(std::span(*document))))
                    return false;
            }
        }
        if ((entry.minimap_header & 0xffffu) !=
                entry.minimap_elements.size() ||
            !WriteWord(archive_, entry.minimap_header))
            return false;
        for (const auto& element : entry.minimap_elements) {
            if (element.size() > std::numeric_limits<std::uint32_t>::max() ||
                !WriteWord(archive_, static_cast<std::uint32_t>(element.size())) ||
                !archive_.WriteBytes(std::as_bytes(std::span(element))))
                return false;
        }
    }
    return true;
}

}  // namespace pal4
