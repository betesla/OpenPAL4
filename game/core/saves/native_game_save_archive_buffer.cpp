#include "core/saves/native_game_save_archive_buffer.h"

#include <cstring>
#include <limits>
#include <stdexcept>

namespace pal4 {
namespace {
constexpr std::uint32_t kStreamHandle = 1u;
constexpr std::uint32_t kMarkerToken = 1u;
}

bool NativeGameSaveArchiveBuffer::WritePrefix(
    const std::string_view marker, const GameSaveHeader& header) {
    bytes_.clear();
    if (!WriteMarker(marker) ||
        !WriteBytes(std::as_bytes(std::span(&header, 1u)))) {
        bytes_.clear();
        return false;
    }
    return true;
}

bool NativeGameSaveArchiveBuffer::WriteMarker(
    const std::string_view marker) {
    if (marker.size() > std::numeric_limits<std::uint32_t>::max())
        return false;
    ArchiveStreamAdapter adapter(*this);
    ArchiveStreamAdapterState stream{};
    adapter.Construct(stream, kStreamHandle, 0u);
    ArchiveTextWriter text(adapter, *this);
    marker_source_ = marker;
    struct ResetSource { std::string_view& source; ~ResetSource(){source={};} } reset{marker_source_};
    const ArchiveTextRecordState record{
        0u, marker.empty()?0u:kMarkerToken, static_cast<std::uint32_t>(marker.size())};
    return text.Write(stream, record) != 0u;
}

bool NativeGameSaveArchiveBuffer::WriteConfig(const BinaryXmlNode& root) {
    const auto encoded = BinaryXmlConfig::Serialize(root);
    return encoded && WriteBytes(std::as_bytes(std::span(*encoded)));
}

bool NativeGameSaveArchiveBuffer::WriteBytes(
    const std::span<const std::byte> bytes) {
    if (bytes.size() > std::numeric_limits<std::uint32_t>::max())
        return false;
    ArchiveStreamAdapter adapter(*this);
    ArchiveStreamAdapterState stream{};
    adapter.Construct(stream, kStreamHandle, 0u);
    return adapter.Write(stream, bytes.data(),
                         static_cast<std::uint32_t>(bytes.size())) != 0u;
}

std::uint32_t NativeGameSaveArchiveBuffer::InvokeVirtual(
    const std::uint32_t stream, const std::uint32_t slot_offset,
    const std::uintptr_t buffer, const std::uint32_t bytes) {
    if (stream != kStreamHandle || slot_offset != 16u ||
        bytes > bytes_.max_size() - bytes_.size() ||
        (bytes != 0u && buffer == 0u))
        return 0u;
    const auto old_size = bytes_.size();
    bytes_.resize(old_size + bytes);
    if (bytes != 0u)
        std::memcpy(bytes_.data() + old_size,
                    reinterpret_cast<const void*>(buffer), bytes);
    return 1u;
}

const void* NativeGameSaveArchiveBuffer::DataAt(
    const std::uint32_t address) {
    if(address!=kMarkerToken || marker_source_.empty())
        throw std::out_of_range("save marker source token");
    return marker_source_.data();
}

const void* NativeGameSaveArchiveBuffer::EmptyData() { return ""; }

}  // namespace pal4
