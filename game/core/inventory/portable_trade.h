#pragma once
#include "core/scripting/script_stack.h"
#include "core/inventory/layer_ledger.h"
#include <array>
#include <cstdint>
#include <functional>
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
// Recipe subtype is the page (foundry/strengthening/enchantment), not the
// equipment type. Keep the product ID separate from the purchased recipe ID.
struct TradeProduct { std::uint32_t id{}, category{}, price{}; std::string name; bool eligible{true}; std::uint32_t subtype{}, product_id{}; std::int32_t requirement{}; };
struct TradeRow { std::uint32_t id{}, sequence{}, price{}; std::string name; std::uint32_t quantity{}, max_quantity{}, subtype{}, product_id{}; std::int32_t requirement{}; };
struct TradeCatalog {
    std::vector<TradeProduct> goods, properties;
    bool has_foundry{};
};
TradeCatalog ReadTradeCatalog(const OriginalTable&,const OriginalTable&,const EquipmentCatalog&,const OriginalTable&,const ScriptGlobals&,std::string_view shop,const OriginalTable* prescriptions=nullptr);
struct TradeView {
    bool visible{}, list_visible{}, buying{}, quest_visible{};
    std::uint32_t category{}, total_price{};
    std::array<bool,3> categories{};
    std::string shop;
    std::int32_t money{};
    std::vector<TradeRow> rows;
    std::optional<std::size_t> selected;
    std::optional<std::uint32_t> prompt;
    bool foundry_available{};
    std::uint32_t page{};
    bool multiple_pages{};
};
class TradeOwner final {
public:
    const TradeView& View() const noexcept { return view_; }
    void Open(ScriptToken, std::string shop, Inventory&, EquipmentInventory&, PlayerEquipment&, TradeCatalog, std::string quest);
    // Detached menu owner: no VM waiting token and no script completion.
    bool OpenCatalog(std::string,Inventory&,PlayerEquipment&,TradeCatalog,unsigned category,bool buying);
    bool RequestQuest();
    std::optional<std::string> TakeQuestRequest();
    bool EnterFoundry(bool permitted);
    bool LeaveFoundry() noexcept;
    bool FoundryActive() const noexcept { return foundry_active_; }
    bool SelectCategory(std::uint32_t category,bool buying);
    bool ChangePage(bool forward);
    bool SelectRow(std::size_t index);
    bool SetQuantity(std::size_t row,std::uint32_t quantity);
    bool RequestConfirm();
    bool Confirm(bool yes);
    // Host binds before Open. Context and active layers come from the host,
    // never from package-controlled arguments. Empty binding preserves vanilla.
    void BindLayers(LayerLedger*, std::function<LayerContext()>, std::function<std::set<std::string>()>);
    bool DismissResult();
    bool Cancel();
    bool Close();
    bool CancelWait(ScriptToken);
    void Reset() noexcept;
    std::optional<ScriptToken> TakeCompletion();
private:
    void Refresh(bool forward=true);
    TradeView view_;
    std::optional<ScriptToken> waiting_;
    Inventory* inventory_{};
    EquipmentInventory* equipment_{};
    PlayerEquipment* players_{};
    std::vector<TradeProduct> goods_, properties_;
    std::string quest_;
    std::optional<std::string> quest_request_;
    std::uint32_t category_{};
    bool foundry_active_{};
    LayerLedger* layers_{};
    std::function<LayerContext()> layer_context_;
    std::function<std::set<std::string>()> active_layers_;
};
}
