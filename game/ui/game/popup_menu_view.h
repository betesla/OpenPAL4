#pragma once
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace pal4::portable {
struct PopupMenuEntry {std::string text;bool enabled{true},highlighted{};};
struct PopupMenuSnapshot {bool presented{},document_open{};float x{},y{},height{};std::vector<PopupMenuEntry> entries;};
// The command owner retains payloads and the original close-before-dispatch policy.
// This view clones the source BtnModel and uses original PanelMenu frame assets.
class PopupMenuView {
public:
    virtual ~PopupMenuView()=default;
    virtual void BindInput(std::function<void(std::optional<unsigned>)>,std::function<void(unsigned)>)=0;
    virtual void SetEntries(const std::vector<PopupMenuEntry>&)=0;
    virtual void SetHeight(float)=0;
    virtual void SetPosition(float,float)=0;
    virtual void SetHighlighted(unsigned,bool)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented()const noexcept=0;
    virtual PopupMenuSnapshot Snapshot()const=0;
    virtual std::array<float,4> Rectangle(std::optional<unsigned>)=0;
    // Original design-local rectangle, before runtime panel positioning.
    virtual std::array<float,4> SourceRectangle(std::string_view)=0;
    virtual void Key(unsigned)=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    // Keyboard-generated source button activation does not move/hover the pointer.
    virtual void Activate(unsigned entry)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
};
}
