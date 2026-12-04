#pragma once
#include "ui/game/dialog_assets.h"
#include "ui/game/ui_caption_appearance.h"
#include <array>
#include <functional>
#include <map>
#include <memory>
namespace pal4::portable {
struct RoleStatePointerEvent {
    enum class Kind { move,leave,activate } kind;
    std::string control;
    float x{},y{};
};
struct RoleStateControl {
    std::optional<std::string> text,image,font;
    std::optional<bool> visible,enabled;
    std::optional<float> width;
    std::optional<UiCaptionAppearance> caption_appearance;
    unsigned horizontal{2},vertical{2};
    std::optional<unsigned> variant;
    std::optional<int> level;
};
struct RoleStateSnapshot {
    bool presented{},document_open{};
    std::map<std::string,RoleStateControl> controls;
};
// Presentation only: roster ordering, stats, selection and swaps belong to the
// original shared RoleStateWindow services. Names are source XML control names.
class RoleStateView {
public:
    virtual ~RoleStateView()=default;
    virtual void BindInput(std::function<void(const RoleStatePointerEvent&)>)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented()const noexcept=0;
    virtual void SetText(std::string_view,std::string_view)=0;
    virtual void SetLevel(std::string_view name,int value) { SetText(name,std::to_string(value)); }
    virtual void SetImage(std::string_view,std::optional<UiImage>)=0;
    virtual void SetVariant(std::string_view,unsigned) {}
    virtual void SetCaptionAppearance(std::string_view,UiCaptionAppearance) {}
    virtual void SetVisible(std::string_view,bool)=0;
    virtual bool IsVisible(std::string_view,bool recursive)=0;
    virtual void SetEnabled(std::string_view,bool)=0;
    virtual float SourceWidth(std::string_view)=0;
    virtual void SetWidth(std::string_view,float)=0;
    virtual void SetFont(std::string_view,std::string_view)=0;
    virtual void SetFormatting(std::string_view,unsigned,unsigned)=0;
    virtual RoleStateSnapshot Snapshot()const=0;
    virtual std::array<float,4> Rectangle(std::string_view)=0;
    virtual std::string HitControl(float,float)=0;
    virtual std::string CapturedControl()const=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
};
}
