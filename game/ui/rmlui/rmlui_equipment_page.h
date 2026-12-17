#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
namespace pal4::portable { struct ChapterHost; class InventoryPageView; class PopupMenuView; }
namespace pal4::sdl_game {
struct EquipmentPreviewSelection {
    std::uint32_t sequence{}, type{};
    std::string model, texture;
    bool property{};
};
struct EquipmentInputObservation {
    unsigned role{},category{},slot_focus{};
    bool open{},slot_mode{},popup{};
    std::size_t rows{};
    int hover{-1};
};
// Page and popup are borrowed System-owned Rml views. No native UI pointers.
class RmlEquipmentPage final {
public:
    RmlEquipmentPage(portable::ChapterHost&,std::shared_ptr<portable::InventoryPageView>,
        std::shared_ptr<portable::PopupMenuView>,std::function<void(std::string_view)> warning,
        std::function<void(std::string_view,std::function<void(bool)>)> confirm);
    ~RmlEquipmentPage();
    void Open();
    void Close();
    // Notification only: the host must defer GPU resource changes to an idle
    // device boundary. A disengaged value retires the page-owned preview.
    void BindPreview(std::function<void(std::optional<EquipmentPreviewSelection>)>);
    bool Key(unsigned);
    bool GamepadKey(unsigned);
    bool CycleCategory(int);
    void Update(float);
    bool Hit(float,float);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
    void Scroll(float);
    bool PopupVisible() const noexcept;
    EquipmentInputObservation ObserveInput() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
