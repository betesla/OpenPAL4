#pragma once
#include "core/scripting/script_stack.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace pal4::portable {
class Inventory;
class EquipmentInventory;
class PlayerEquipment;
struct OriginalTable;
struct EquipmentCatalog;
struct TradeProduct { std::uint32_t id{}, category{}, price{}; std::string name; bool eligible{true}; };
struct TradeRow { std::uint32_t id{}, sequence{}, price{}; std::string name; std::uint32_t quantity{}, max_quantity{}; };
struct TradeCatalog { std::vector<TradeProduct> goods, properties; };
TradeCatalog ReadTradeCatalog(const OriginalTable&,const OriginalTable&,const EquipmentCatalog&,const OriginalTable&,const ScriptGlobals&,std::string_view shop);
struct TradeView {
    bool visible{}, list_visible{}, buying{}, quest_visible{};
    std::uint32_t category{}, total_price{};
    std::array<bool,3> categories{};
    std::string shop;
    std::int32_t money{};
    std::vector<TradeRow> rows;
    std::optional<std::size_t> selected;
    std::optional<std::uint32_t> prompt;
};
class TradeOwner final {
public:
    const TradeView& View() const noexcept { return view_; }
    void Open(ScriptToken, std::string shop, Inventory&, EquipmentInventory&, PlayerEquipment&, TradeCatalog, std::string quest);
    bool RequestQuest();
    std::optional<std::string> TakeQuestRequest();
    bool SelectCategory(std::uint32_t category,bool buying);
    bool SelectRow(std::size_t index);
    bool SetQuantity(std::size_t row,std::uint32_t quantity);
    bool RequestConfirm();
    bool Confirm(bool yes);
    bool DismissResult();
    bool Cancel();
    bool Close();
    bool CancelWait(ScriptToken);
    void Reset() noexcept;
    std::optional<ScriptToken> TakeCompletion();
private:
    void Refresh();
    TradeView view_;
    std::optional<ScriptToken> waiting_;
    Inventory* inventory_{};
    EquipmentInventory* equipment_{};
    PlayerEquipment* players_{};
    std::vector<TradeProduct> goods_, properties_;
    std::string quest_;
    std::optional<std::string> quest_request_;
    std::uint32_t category_{};
};
}
