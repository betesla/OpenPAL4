#include "core/characters/player_manager_metadata_save.h"

#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct FixtureRoot {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        "pal4-player-manager-metadata" /
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());

    FixtureRoot() { std::filesystem::create_directories(path / "save"); }
    ~FixtureRoot() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    void Write(const std::vector<std::byte>& bytes) const {
        std::ofstream output(path / "save" / "0.dat",
                             std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        Check(bool(output), "write PlayerManager metadata fixture");
    }
};

PlayerManagerMetadataSaveState Sample() {
    PlayerManagerMetadataSaveState state;
    state.leading = 2u;
    state.leader_position = {-123.5f, -0.0f, 456.75f};
    state.leader_rotation = {1.25f, -2.5f, 3.75f};
    state.valid_words = {0u, 0x80000000u, 0x12345678u, 0xffffffffu};
    state.camera_auto_seek = 1u;
    return state;
}

PlayerManagerMetadataSaveState Read(FixtureRoot& fixture) {
    NativeGameSaveArchiveReader input;
    Check(input.OpenSlot(fixture.path, 0), "open PlayerManager fixture");
    const auto state = ReadPlayerManagerMetadata(input);
    Check(input.Remaining() == 0u, "metadata reader consumes exactly one document");
    return state;
}

void GeneratedRoundtrip() {
    FixtureRoot fixture;
    const auto expected = Sample();
    NativeGameSaveArchiveBuffer output;
    WritePlayerManagerMetadata(output, expected);
    fixture.Write(output.Bytes());
    const auto actual = Read(fixture);
    Check(actual == expected,
          "all 12 P_MGR fields retain their typed values");
    Check(std::bit_cast<std::uint32_t>(actual.leader_position[1]) ==
              std::bit_cast<std::uint32_t>(expected.leader_position[1]),
          "vector components retain exact IEEE float bits");

    BinaryXmlConfig parsed;
    const auto& bytes = output.Bytes();
    std::vector<std::uint8_t> view(bytes.size());
    for (std::size_t i = 0; i < bytes.size(); ++i)
        view[i] = std::to_integer<std::uint8_t>(bytes[i]);
    Check(parsed.Parse(view), "parse emitted P_MGR document");
    const auto rebuilt = BinaryXmlConfig::Serialize(parsed.Root());
    Check(rebuilt.has_value() && rebuilt->size() == bytes.size(),
          "metadata remains a single canonical BinaryXml document");
    for (std::size_t i = 0; i < bytes.size(); ++i)
        Check((*rebuilt)[i] == std::to_integer<std::uint8_t>(bytes[i]),
              "P_MGR XML attributes are emitted in original key order");
}

void CursorAndRejection() {
    FixtureRoot fixture;
    const auto expected = Sample();
    NativeGameSaveArchiveBuffer output;
    Check(output.WriteMarker("P_MGR_SERIALIZE_FLAG"), "write manager marker");
    WritePlayerManagerMetadata(output, expected);
    const std::uint32_t next_section = 3u;
    Check(output.WriteBytes(std::as_bytes(std::span(&next_section, 1))),
          "write following raw arena count");
    fixture.Write(output.Bytes());

    NativeGameSaveArchiveReader input;
    Check(input.OpenSlot(fixture.path, 0), "open generated manager section");
    Check(input.ReadMarker() == "P_MGR_SERIALIZE_FLAG", "manager marker is caller-owned");
    Check(ReadPlayerManagerMetadata(input) == expected,
          "manager metadata is read after the caller consumes the marker");
    std::uint32_t actual_next{};
    Check(input.ReadBytes(std::as_writable_bytes(std::span(&actual_next, 1))) &&
              actual_next == next_section && input.Remaining() == 0u,
          "reader leaves the cursor at the raw arena count");

    auto invalid = expected;
    invalid.leading = 4u;
    bool rejected = false;
    try {
        NativeGameSaveArchiveBuffer bad;
        WritePlayerManagerMetadata(bad, invalid);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected, "writer rejects a leader outside the four-slot roster");

    BinaryXmlNode incomplete;
    incomplete.name = "P_MGR";
    incomplete.attributes.push_back({"Leading", 1u, std::int32_t{0}});
    NativeGameSaveArchiveBuffer malformed;
    Check(malformed.WriteConfig(incomplete), "write incomplete manager XML");
    fixture.Write(malformed.Bytes());
    rejected = false;
    try {
        static_cast<void>(Read(fixture));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected, "reader rejects absent fields instead of inventing defaults");

    NativeGameSaveArchiveBuffer document_only;
    WritePlayerManagerMetadata(document_only, expected);
    auto truncated = document_only.Bytes();
    truncated.pop_back();
    fixture.Write(truncated);
    rejected = false;
    try {
        static_cast<void>(Read(fixture));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Check(rejected, "reader rejects a truncated following section after metadata");
}

}  // namespace

int main() {
    try {
        GeneratedRoundtrip();
        CursorAndRejection();
        std::cout << "PlayerManager metadata values, cursor and malformed XML passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
