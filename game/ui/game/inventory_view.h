#pragma once
#include "ui/game/dialog_assets.h"
#include <array>
#include <functional>
#include <optional>
#include <span>
#include <map>

namespace pal4::portable {
struct InventoryRow {
    std::uint32_t sequence{};
    std::string name, right_text;
    bool disabled{},equipped{};
};
struct InventoryPointerEvent {
    enum class Kind { category, hover, activate, category_hover, control_move, control_activate };
    Kind kind;
    int index{-1};
    float x{}, y{};
    std::string control;
};
struct InventoryControl {
    std::optional<bool> visible,enabled,selected,highlighted;
    std::optional<std::string> image,text,font;
    unsigned horizontal{},vertical{};
    std::optional<std::array<float,4>> colour;
    std::optional<unsigned> variant;
};
struct InventoryPageSnapshot {
    bool presented{}, document_open{};
    std::vector<InventoryRow> rows;
    std::string description, effect;
    int hover{-1}, selected{-1};
    float scroll{}, maximum{}, row_height{}, page_size{};
    // Original DLL Rect order: top, bottom, left, right.
    std::array<float,4> area{};
    std::array<float,2> columns{};
    std::map<std::string,InventoryControl> controls;
};
// Inventory sorting, action dispatch and preview ownership belong to the game.
// This boundary contains values/sequence keys, never legacy list-item pointers.
class InventoryPageView {
public:
    virtual ~InventoryPageView()=default;
    virtual void BindInput(std::function<void(const InventoryPointerEvent&)>)=0;
    // Optional synchronous source release, separate from successful activation.
    // Rebinding cancels the held gesture; indices/names are ordinary values.
    virtual void BindPointerRelease(std::function<void(const InventoryPointerEvent&)>)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented() const noexcept=0;
    virtual void SetRows(std::span<const InventoryRow>)=0;
    virtual void SetHover(int,bool ensure_visible)=0;
    virtual void SetScroll(float)=0;
    virtual std::optional<std::uint32_t> HoveredSequence() const=0;
    virtual void SetText(std::string_view,std::string_view)=0;
    virtual void SetVariant(std::string_view,unsigned) {}
    virtual void SetImage(std::string_view,std::optional<UiImage>)=0;
    virtual void SetVisible(std::string_view,bool)=0;
    virtual bool IsVisible(std::string_view,bool recursive)=0;
    virtual void SetEnabled(std::string_view,bool)=0;
    virtual bool IsEnabled(std::string_view)=0;
    virtual void SetFont(std::string_view,std::string_view)=0;
    virtual void SetFormatting(std::string_view,unsigned horizontal,unsigned vertical)=0;
    virtual void SetImageColour(std::string_view,std::array<float,4>)=0;
    virtual std::string HitControl(float,float)=0;
    virtual void SetSelected(std::string_view,bool)=0;
    virtual void SetHighlighted(std::string_view name,bool v){SetSelected(name,v);}
    virtual std::array<float,4> Rectangle(std::string_view)=0;
    virtual InventoryPageSnapshot Snapshot() const=0;
    virtual void Update(float)=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel(bool allow_raw_release=false)=0;
    virtual void Scroll(float)=0;
};
}
