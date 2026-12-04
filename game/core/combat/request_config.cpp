#include "core/combat/request_config.h"
#include "core/combat/combat_monster_creation.h"
#include <tinyxml.h>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
std::int32_t IntAttribute(const TiXmlElement& element, std::string_view key,
                          std::int32_t fallback) {
    const std::string name(key);
    int value{};
    return element.QueryIntAttribute(name.c_str(), &value) == TIXML_SUCCESS ? value : fallback;
}
}
ChapterCombatRequestConfig::ChapterCombatRequestConfig(ChapterCombatRuntime& runtime)
    : runtime_(runtime) {}
std::int32_t ChapterCombatRequestConfig::ChildCount(std::uint32_t config) const {
    std::int32_t count{};
    for (auto* child = runtime_.Resolve(config).FirstChildElement(); child;
         child = child->NextSiblingElement()) {
        if (count == std::numeric_limits<std::int32_t>::max())
            throw std::overflow_error("too many Combat request children");
        ++count;
    }
    return count;
}
std::optional<std::string> ChapterCombatRequestConfig::FindAttributeString(
    std::uint32_t config, std::string_view key) const {
    const std::string name(key);
    const auto* value = runtime_.Resolve(config).Attribute(name.c_str());
    if (!value) return std::nullopt;
    return std::string(value);
}
std::int32_t ChapterCombatRequestConfig::GetConfigInt(
    std::uint32_t config, std::string_view key, std::int32_t fallback) const {
    return IntAttribute(runtime_.Resolve(config), key, fallback);
}
void ChapterCombatRequestConfig::CreateMonsters(
    std::uint32_t config, std::int32_t count, const CreateMonster& create) const {
    if (!create) throw std::invalid_argument("Combat requires a monster actor factory");
    const auto& root = runtime_.Resolve(config);
    class Runtime final : public ICombatMonsterCreationRuntime {
    public:
        Runtime(std::uint32_t config, const TiXmlElement& root,
                const ChapterCombatRequestConfig::CreateMonster& create)
            : config_(config), create_(create) {
            for (auto* child = root.FirstChildElement(); child; child = child->NextSiblingElement())
                children_.push_back(child);
        }
        std::uint32_t GetChildByIndex(std::uint32_t config, std::uint32_t index) override {
            if (config != config_) throw std::invalid_argument("invalid Combat config");
            return index < children_.size() ? index + 1u : 0u;
        }
        std::int32_t GetConfigInt(std::uint32_t child, std::string_view key,
                                  std::int32_t fallback) override {
            if (!child || child > children_.size()) throw std::out_of_range("invalid Combat child");
            return IntAttribute(*children_[child - 1u], key, fallback);
        }
        void CreateMonster(std::int32_t id, std::uint32_t position, std::int32_t state) override {
            create_(id, position, state);
        }
    private:
        std::uint32_t config_;
        const ChapterCombatRequestConfig::CreateMonster& create_;
        std::vector<const TiXmlElement*> children_;
    } services(config, root, create);
    CombatMonsterCreation::Create(config, count, services);
}
}
