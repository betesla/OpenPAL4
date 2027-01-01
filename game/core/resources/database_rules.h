#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace pal4::portable {
// A frozen generation of typed writes. No JSON, guest dispatch or filesystem
// access while decoding the original tables. Only the chapter thread mounts it.
struct DatabaseEdit {
    using Value=std::variant<std::uint32_t,std::string,float>;
    std::string owner,table,key;
    std::uint32_t id{};
    std::optional<std::uint32_t> clone;
    std::map<std::string,Value> writes;
    std::map<std::string,std::uint32_t> prefixBytes;
    // A branch-owned ruleset supplies the native combat baseline *inside its
    // isolated save tree*. Overlay edits still accrue detachable receipts.
    bool branchOwned{};
    bool operator==(const DatabaseEdit&) const=default;
};
struct DatabasePlan {
    std::string bulkOwner;
    std::map<std::string,std::vector<DatabaseEdit>> tables;
    std::map<std::string,std::vector<std::uint32_t>> layouts;
    std::map<std::string,std::uint32_t> symbols;
    bool operator==(const DatabasePlan&) const=default;
};
struct DatabaseProjection {
    // Original source slot and new target slot in this private save branch.
    std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>> categories;
    std::map<std::uint32_t,std::uint32_t> original;
    std::map<std::string,std::map<std::uint32_t,std::int64_t>> deltas;
};
inline thread_local std::shared_ptr<const DatabasePlan> databasePlan;
inline thread_local DatabaseProjection databaseProjection;
inline const std::map<std::uint32_t,std::uint32_t>& OriginalMonsterExperience(){
    return databaseProjection.original;
}
inline const std::map<std::string,std::map<std::uint32_t,std::int64_t>>& MonsterExperienceDeltas(){
    return databaseProjection.deltas;
}
inline void MountDatabasePlan(std::shared_ptr<const DatabasePlan> plan){
    // Unrelated dev reloads keep the same live catalog and settlement data.
    if(plan && databasePlan && *databasePlan==*plan)return;
    databasePlan=std::move(plan);
    databaseProjection={};
}
} // namespace pal4::portable
