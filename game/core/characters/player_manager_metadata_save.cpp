#include "core/characters/player_manager_metadata_save.h"

#include "core/resources/binary_xml_config.h"

#include <bit>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4::portable {
namespace {

constexpr std::string_view kRoot = "P_MGR";

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

const BinaryXmlAttribute& RequireAttribute(const BinaryXmlNode& root,
                                           const std::string_view name,
                                           const std::uint32_t type) {
    const auto* attribute = root.FindAttribute(name);
    Require(attribute != nullptr, "P_MGR metadata field is missing");
    Require(attribute->type == type, "P_MGR metadata field has wrong type");
    return *attribute;
}

std::uint32_t ReadInteger(const BinaryXmlNode& root,
                          const std::string_view name) {
    const auto& attribute = RequireAttribute(root, name, 1u);
    const auto* value = std::get_if<std::int32_t>(&attribute.value);
    Require(value != nullptr, "P_MGR integer field has invalid storage");
    return std::bit_cast<std::uint32_t>(*value);
}

float ReadFloat(const BinaryXmlNode& root, const std::string_view name) {
    const auto& attribute = RequireAttribute(root, name, 2u);
    const auto* value = std::get_if<float>(&attribute.value);
    Require(value != nullptr, "P_MGR vector field has invalid storage");
    return *value;
}

void AddInteger(BinaryXmlNode& root, std::string name,
                const std::uint32_t value) {
    root.attributes.push_back({std::move(name), 1u,
        std::bit_cast<std::int32_t>(value)});
}

}  // namespace

PlayerManagerMetadataSaveState ReadPlayerManagerMetadata(
    NativeGameSaveArchiveReader& input) {
    BinaryXmlConfig document;
    Require(input.ReadConfig(document), "P_MGR metadata XML is invalid or truncated");
    Require(document.MajorVersion() == 1u && document.MinorVersion() == 1u &&
                document.Root().name == kRoot,
            "P_MGR metadata XML version or root is invalid");
    const auto& root = document.Root();
    Require(root.children.empty() && root.attributes.size() == 12u,
            "P_MGR metadata field set is incomplete or has extras");

    PlayerManagerMetadataSaveState state;
    state.leading = ReadInteger(root, "Leading");
    for (std::size_t axis = 0; axis < 3u; ++axis) {
        const auto suffix = std::string("_") + "XYZ"[axis];
        state.leader_position[axis] = ReadFloat(root, "LeaderPos" + suffix);
        state.leader_rotation[axis] = ReadFloat(root, "LeaderRot" + suffix);
    }
    for (std::uint32_t index = 0u; index < state.valid_words.size(); ++index)
        state.valid_words[index] = ReadInteger(root, "Valid" + std::to_string(index));
    state.camera_auto_seek = ReadInteger(root, "CameraAutoSeek");
    Require(state.leading < 4u, "P_MGR leader index is outside the roster");
    return state;
}

void WritePlayerManagerMetadata(
    NativeGameSaveArchiveBuffer& output,
    const PlayerManagerMetadataSaveState& state) {
    Require(state.leading < 4u, "P_MGR leader index is outside the roster");
    BinaryXmlNode root;
    root.name = std::string(kRoot);
    AddInteger(root, "Leading", state.leading);
    for (std::size_t axis = 0; axis < 3u; ++axis) {
        const auto suffix = std::string("_") + "XYZ"[axis];
        root.attributes.push_back({"LeaderPos" + suffix, 2u,
                                   state.leader_position[axis]});
        root.attributes.push_back({"LeaderRot" + suffix, 2u,
                                   state.leader_rotation[axis]});
    }
    for (std::uint32_t index = 0u; index < state.valid_words.size(); ++index)
        AddInteger(root, "Valid" + std::to_string(index), state.valid_words[index]);
    AddInteger(root, "CameraAutoSeek", state.camera_auto_seek);
    Require(output.WriteConfig(root), "P_MGR metadata XML write failed");
}

}  // namespace pal4::portable
