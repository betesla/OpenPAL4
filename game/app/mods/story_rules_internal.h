#pragma once
#include "content_provider.h"
#include "core/scripting/script_stack.h"
#include <filesystem>
#include <map>

namespace pal4::mods::story_rules {
struct Plan {
    TextContent base;
    std::optional<TextContent> replacement;
    std::map<std::string,TextContent> patches{};
    std::map<std::string,TextContent> nodes{};
    std::string Revision() const;
};
std::optional<Plan> Active();
std::vector<std::uint8_t> Read(const std::filesystem::path& archive,const std::string& module);
struct Compiled {
    std::vector<portable::ScriptRootRule> roots;
    portable::ScriptModuleImporter importer;
};
Compiled Compile(const Plan&,const std::filesystem::path& archive);
}
