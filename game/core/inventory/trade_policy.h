#pragma once
#include "core/inventory/layer_ledger.h"
#include <functional>
#include <memory>

namespace pal4::portable {
class TradeOwner;
struct TradePolicy {
    std::int32_t saleDivisor{4};
    std::uint32_t purchaseLimit{99};
    bool allowQuests{true};
    // An extra shop covers only ordinary property purchases. A quote and
    // its settlement never cross over into base inventory or the forge.
    std::string shop;
    std::uint32_t buyPercent{100};
    std::function<LayerProjection(const Inventory&)> project;
    std::function<void(const Inventory&,const LayerDelta&)> purchase;
    std::function<void(const Inventory&,std::string_view)> acceptQuest;
};

// Game-thread registration, separate from ChapterHost and its save layout.
// The bound owner is an identity only; destruction never calls through it.
class TradePolicyBinding {
public:
    TradePolicyBinding(TradeOwner&,TradePolicy);
    ~TradePolicyBinding();
    TradePolicyBinding(const TradePolicyBinding&)=delete;
    TradePolicyBinding& operator=(const TradePolicyBinding&)=delete;
private:
    const TradeOwner* owner_;
    std::shared_ptr<const TradePolicy> rules_;
};
}
