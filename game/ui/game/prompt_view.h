#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>
#include <string>
namespace pal4::portable {
enum class PromptKind { common,yes_no };
// Adapter-local control identities; these are never DLL window addresses.
enum class PromptControl:std::uint32_t {root=1,ok,yes,no,message,message_frame,button_frame};
class PromptView {
public:
    using Input=std::function<void(bool key,std::uint32_t control_or_scan)>;
    virtual ~PromptView()=default;
    virtual void BindInput(Input)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented() const noexcept=0;
    virtual std::uint64_t Order() const noexcept=0;
    virtual void SetVisible(PromptControl,bool)=0;
    virtual bool Visible(PromptControl) const=0;
    virtual bool Disabled(PromptControl) const=0;
    virtual void SetSelected(PromptControl,bool)=0;
    virtual void SetText(std::string_view utf8)=0;
    virtual float TextHeight() const=0;
    virtual std::array<float,4> Geometry(PromptControl) const=0;
    virtual std::array<float,2> ParentExtent(PromptControl) const=0;
    virtual void SetGeometry(PromptControl,std::array<float,4>)=0;
    virtual void Activate(PromptControl)=0;
    virtual void Key(std::uint32_t)=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
};
std::string_view PromptControlName(PromptControl);
PromptControl PromptControlFromName(std::string_view);
// Ordinary prompts center the complete message and button stack. Scripted
// prompts retain the original normalized anchor for the button row.
void LayoutGamePrompt(PromptView&);
void LayoutGamePrompt(PromptView&,std::array<float,2> button_anchor);
}
