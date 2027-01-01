#pragma once

#include "ui/game/control_page_view.h"
#include "item_details.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Rml { class Context; }
namespace pal4::portable { struct ChapterHost; class QuestDialog; }
namespace pal4::sdl_game {

// Presentation values and events contain no inventory or transaction authority.
enum class StorePage { closed, selector, trade };
struct StorePresentationFrame {
    StorePage page{StorePage::closed};
    std::uint64_t revision{}; // Owner increments whenever visible values change.
    std::array<bool,8> selector_enabled{};
    std::array<std::string,8> selector_labels{};
    std::string money,total;
    std::vector<portable::ControlListColumn> columns;
    std::vector<portable::ControlListRow> rows;
    int selected{-1};
    std::optional<std::string> confirmation;
    bool result_prompt{};
    std::uint32_t caption{};
    bool buying{}, multiple_pages{};
    std::uint32_t column_layout{};
};
struct StorePresentationCallbacks {
    // Return only the page and revision when unchanged; details can still
    // change on hover without rebuilding all cells or changing the sale.
    std::function<StorePresentationFrame(StorePage,std::optional<std::uint64_t>)> observe;
    std::function<StoreSelection(int)> details;
    std::function<void(StorePage,const portable::ControlPointerEvent&)> pointer;
    std::function<void(const portable::ControlQuantityEvent&)> quantity;
    std::function<bool(std::uint32_t)> key;
    std::function<void(bool)> confirm;
};
StorePresentationCallbacks MakeStorePresentationCallbacks(portable::ChapterHost&,
    std::function<void()> requestFoundry = {});

// Sync only at the host frame boundary. Input callbacks may change the owner,
// but must not synchronously close a document while Rml is dispatching it.
class RmlStorePresentation final {
public:
    RmlStorePresentation(Rml::Context&,std::string,portable::UiReader,StorePresentationCallbacks);
    ~RmlStorePresentation();
    RmlStorePresentation(const RmlStorePresentation&)=delete;
    RmlStorePresentation& operator=(const RmlStorePresentation&)=delete;
    void Sync();
    void SetGamepadHints(bool);
    bool Active() const noexcept;
    StorePage Page() const noexcept;
    const std::optional<StorePreview>& PreviewState() const noexcept;
    std::optional<std::array<float,2>> ControlCenter(std::string_view) const;
    std::optional<std::array<float,2>> ListRowCenter(unsigned,bool increase=false) const;
    std::optional<std::array<float,2>> ListScrollRange() const;
    std::optional<unsigned> QuantityRow() const;
    void StepQuantity(unsigned row,bool increase);
    void Draw(float);
    bool Key(std::uint32_t);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
    void Scroll(float);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class RmlQuestDialog final {
public:
    RmlQuestDialog(Rml::Context&,std::string,portable::UiReader,portable::QuestDialog&);
    ~RmlQuestDialog();
    RmlQuestDialog(const RmlQuestDialog&)=delete;
    RmlQuestDialog& operator=(const RmlQuestDialog&)=delete;
    void Sync();
    bool Active() const noexcept;
    bool Key(std::uint32_t);
    void Draw(float);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
