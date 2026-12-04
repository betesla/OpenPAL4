#pragma once
#include "ui/game/dialog_assets.h"
#include <array>
#include <map>
namespace pal4::portable {
struct RoleSelectorPointerEvent {
    enum class Kind {move,activate};Kind kind;
    std::string control;float x{},y{};
};
struct RoleSelectorControl {
    std::optional<std::string> text,image;
    std::optional<bool> visible,selected;
    std::optional<std::array<float,4>> rectangle;
};
struct RoleSelectorSnapshot {bool presented{},document_open{};std::map<std::string,RoleSelectorControl> controls;};
class RoleSelectorView {
public:
    virtual ~RoleSelectorView()=default;
    virtual void BindInput(std::function<void(const RoleSelectorPointerEvent&)>,std::function<void(std::uint32_t)> key)=0;
    // Synchronous source release, independent of successful activation.
    virtual void BindPointerRelease(std::function<void(const RoleSelectorPointerEvent&)>)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented()const noexcept=0;
    virtual void SetText(std::string_view,std::string_view)=0;
    virtual void SetImage(std::string_view,const UiImage&)=0;
    virtual void SetVisible(std::string_view,bool)=0;
    virtual bool IsVisible(std::string_view)=0;
    virtual void SetSelected(std::string_view,bool)=0;
    // Local design pixels and source parent extents convert the original
    // controller's relative units without asking a hidden legacy layout.
    virtual std::array<float,4> LocalRectangle(std::string_view)=0;
    virtual std::array<float,2> ParentExtent(std::string_view)=0;
    virtual void SetPosition(std::string_view,float,float)=0;
    virtual void SetWidth(std::string_view,float)=0;
    virtual std::array<float,4> Rectangle(std::string_view)=0;
    virtual RoleSelectorSnapshot Snapshot()const=0;
    virtual void Key(std::uint32_t)=0;
    virtual void Update(float)=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    // Keyboard-generated source button activation does not move/hover the pointer.
    virtual void Activate(std::string_view control)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel(bool allow_raw_release=false)=0;
};
}
