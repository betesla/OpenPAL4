#pragma once
#include <array>
#include <functional>
#include <string>
#include <string_view>
namespace pal4::portable {
enum class SystemOverlayPanel : unsigned {info,frame,decorator,toolbar};
struct SystemOverlayEvent {enum class Kind {help,close,toolbar};Kind kind;unsigned index{};};
struct ToolbarPointerEvent {enum class Kind {move,release};Kind kind;unsigned index{};};
struct SystemOverlaySnapshot {
    std::array<bool,4> presented{},document_open{};
    std::array<std::string,5> text;
    std::array<bool,7> enabled{true,true,true,true,true,true,true},selected{},highlighted{};
};
class SystemOverlayView {
public:
    virtual ~SystemOverlayView()=default;
    // Replacing either input owner cancels any held gesture before rebinding.
    virtual void BindDecorations(std::function<void(SystemOverlayEvent)>)=0;
    virtual void BindToolbar(std::function<void(unsigned)>)=0;
    // Pointer moves notify without tracking selection; releases follow activation.
    // All callbacks are synchronous and carry ordinary button indices only.
    virtual void BindToolbarPointer(std::function<void(ToolbarPointerEvent)>)=0;
    virtual void SetPresented(SystemOverlayPanel,bool)=0;
    virtual void SetText(unsigned,std::string_view)=0;
    virtual void SetToolbarEnabled(unsigned,bool)=0;
    virtual void SetToolbarSelected(unsigned,bool)=0;
    virtual void SetToolbarHighlighted(unsigned,bool)=0;
    virtual bool Visible() const noexcept=0;
    virtual SystemOverlaySnapshot Snapshot() const=0;
    virtual std::array<float,4> Rectangle(SystemOverlayPanel,unsigned=0)=0;
    virtual bool Hit(float,float)=0;
    virtual void Update(float)=0;
    virtual void PointerMove(float,float)=0;
    // Source shortcut activation has no pointer move/hover side effects.
    virtual void ActivateToolbar(unsigned)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    // Explicit gesture cancellation may retain the next raw release. Layer/owner
    // changes use the default and invalidate it.
    virtual void PointerCancel(bool allow_raw_release=false)=0;
};
}
