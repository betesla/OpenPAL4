#include "core/characters/player_save_document_serializer.h"

#include "core/characters/native_player_field_schema.h"

#include <string>
#include <utility>

namespace pal4 {
namespace {

bool ResolveDocument(std::string_view root_name,
                     const PlayerSaveValueResolver& resolve,
                     BinaryXmlNode& document) {
    if (!resolve) return false;
    const auto fields = root_name == "BASIC"
        ? NativePlayerBasicFieldSchema::Build()
        : NativePlayerFieldSchema::Build();
    document.name = root_name;
    document.attributes.reserve(fields.size());
    for (const auto& field : fields) {
        auto value = resolve(field);
        if (!value ||
            (field.type == 1u && !std::holds_alternative<std::int32_t>(*value)) ||
            (field.type == 2u && !std::holds_alternative<float>(*value)) ||
            (field.type == 3u && !std::holds_alternative<std::string>(*value)))
            return false;
        document.attributes.push_back({field.name, field.type, std::move(*value)});
    }
    return true;
}

}  // namespace

bool PlayerBasicSaveDocumentSerializer::Serialize(
    NativeGameSaveArchiveBuffer& archive,
    const PlayerSaveValueResolver& resolve) {
    BinaryXmlNode document;
    return ResolveDocument("BASIC", resolve, document) &&
           archive.WriteConfig(document);
}

bool PlayerSaveDocumentSerializer::Serialize(
    NativeGameSaveArchiveBuffer& archive,
    const PlayerSaveValueResolver& resolve,
    const std::span<const std::int32_t> forbidden_skills) {
    BinaryXmlNode document;
    if (!ResolveDocument("Player", resolve, document)) return false;
    BinaryXmlNode forbidden;
    forbidden.name = "ForbidenSkill";
    forbidden.children.reserve(forbidden_skills.size());
    for (const auto skill : forbidden_skills) {
        BinaryXmlNode child;
        child.name = std::to_string(skill);
        forbidden.children.push_back(std::move(child));
    }
    document.children.push_back(std::move(forbidden));
    return archive.WriteConfig(document);
}

}  // namespace pal4
