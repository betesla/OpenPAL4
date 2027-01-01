#pragma once
#include <filesystem>
#include <memory>
#include <string>

namespace pal4::portable {struct ChapterHost;class TradePolicyBinding;}
namespace pal4::mods {
class EconomyRules {
public:
    EconomyRules();
    ~EconomyRules();
    EconomyRules(const EconomyRules&)=delete;
    EconomyRules& operator=(const EconomyRules&)=delete;
    // Retain this registration for the lifetime of a chapter. Re-install at
    // generation boundaries; an open shop defers replacement until closed.
    bool Install(portable::ChapterHost&);
private:
    std::unique_ptr<portable::TradePolicyBinding> current_;
};
std::string ReplayEconomyRules(const std::filesystem::path& gameData);
}
