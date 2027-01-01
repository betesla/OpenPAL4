#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace pal4::portable {
class Inventory;

// Only a trusted host creates a context. A package must not be allowed to
// supply or change owner, operation or dependencies directly.
struct LayerContext {
    std::string owner, operation;
    std::set<std::string> dependencies;
    std::string world, action;
    std::uint64_t generation{};
};
struct LayerDelta {
    std::int64_t money{};
    std::map<std::uint32_t, std::int64_t> items;
    bool operator==(const LayerDelta&) const = default;
};
struct LayerProjection {
    std::int64_t money{};
    std::map<std::uint32_t, std::int64_t> items;
    std::set<std::string> suspended;
};

class LayerLedger {
public:
    [[nodiscard]] std::size_t ReceiptCount(const std::string& owner) const noexcept {
        const auto found=layers_.find(owner);
        return found==layers_.end()?0:found->second.size();
    }
    // Positive/negative deltas cover purchases, sales, consumption, recipes,
    // drops and rewards. The complete action must be submitted in one delta.
    // False means the same operation was already committed, not a failure.
    bool Commit(const Inventory& base, const LayerContext&, const LayerDelta&,
                const std::set<std::string>& active);
    [[nodiscard]] LayerProjection Project(const Inventory& base,
                                           const std::set<std::string>& active) const;
    [[nodiscard]] std::vector<std::byte> ExportLayer(std::string_view owner) const;
    [[nodiscard]] bool HasReceipt(std::string_view owner, std::string_view operation,
                                 std::string_view world, std::string_view action, const LayerDelta&) const;
    // Reject invalid data without modifying the existing ledger.
    void ImportLayer(std::string_view owner, std::span<const std::byte>);
    // Accounts distinguish several projections belonging to one signer.
    // On disk each payload still has to authenticate the original package
    // (including legacy P4L2); the alias never comes from a save or a guest.
    void ImportAccount(const std::string& account,const std::string& owner,std::span<const std::byte> bytes) {
        LayerLedger checked;
        checked.ImportLayer(owner,bytes);
        layers_[account]=std::move(checked.layers_.at(owner));
    }
    [[nodiscard]] std::vector<std::byte> ExportAccount(const std::string& account,const std::string& owner) const {
        LayerLedger wire;
        if(auto it=layers_.find(account);it!=layers_.end())wire.layers_[owner]=it->second;
        return wire.ExportLayer(owner);
    }
    // Detach only the live projection. The opaque save owner remains intact.
    void Unmount(const std::string& owner) { layers_.erase(owner); }
    [[nodiscard]] bool DebitsOnly(const std::string& owner,const std::string& world) const {
        auto it=layers_.find(owner);
        if(it==layers_.end())return true;
        for(const auto& record:it->second)
            if(record.world!=world || record.action.empty() || record.delta.money>=0 ||
               record.delta.money< -500000 || !record.delta.items.empty() || !record.dependencies.empty())
                return false;
        return true;
    }
    [[nodiscard]] bool HasOperation(const std::string& owner,const std::string& operation) const {
        auto it=layers_.find(owner);
        if(it!=layers_.end())for(const auto& row:it->second)if(row.operation==operation)return true;
        return false;
    }
private:
    struct Record { std::string operation; std::set<std::string> dependencies; LayerDelta delta; std::string world,action;std::uint64_t generation{}; };
    std::map<std::string, std::vector<Record>> layers_;
};
}
