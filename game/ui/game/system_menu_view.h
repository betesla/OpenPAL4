#pragma once
#include "ui/game/dialog_assets.h"
#include <array>
#include <memory>
#include <functional>
#include <string>
#include <string_view>
namespace pal4::portable {
class SlotListView;
struct SystemMenuSnapshot {
    bool presented{},document_open{},options{};
    unsigned storage{}; // 0=main/options, 1=save, 2=load.
    std::array<bool,10> option_selected{},option_highlighted{};
    std::array<bool,2> slider_highlighted{};
    std::array<float,2> slider_values{};
    std::array<std::string,14> stats;
    std::array<bool,4> enabled{true,true,true,true},selected{},highlighted{};
};
// Source SystemSetting main/options presentation. Embedded storage is still a
// separate consumer until its list/service contract is migrated.
class SystemMenuView {
public:
    virtual ~SystemMenuView()=default;
    virtual void BindInput(std::function<void(unsigned)>)=0;
    virtual void BindOptions(std::function<void(unsigned)>,std::function<void(unsigned,float,bool)>)=0;
    virtual void SetSourceVisible(std::string_view,bool)=0;
    virtual void SetSourceImage(std::string_view,const UiImage&)=0;
    virtual void SetOptions(bool)=0;
    virtual void SetStorage(bool load)=0;
    virtual std::shared_ptr<SlotListView> StorageList()=0;
    virtual void SetOptionSelected(unsigned,bool)=0;
    virtual void SetOptionHighlighted(unsigned,bool)=0;
    virtual void SetSliderHighlighted(unsigned,bool)=0;
    virtual void SetSliderValue(unsigned,float)=0;
    virtual void SetStat(unsigned,std::string_view)=0;
    // Geometry and pointer input share original 800x600 design coordinates.
    // Backend viewport scaling/letterboxing never escapes this interface.
    virtual std::array<float,4> OptionRectangle(unsigned)=0;
    virtual std::array<float,4> SliderRectangle(unsigned)=0;
    virtual std::array<float,4> ThumbRectangle(unsigned)=0;

    virtual void SetPresented(bool)=0;
    virtual bool Presented()const noexcept=0;
    virtual void SetEnabled(unsigned,bool)=0;
    virtual void SetSelected(unsigned,bool)=0;
    virtual void SetHighlighted(unsigned,bool)=0;
    virtual SystemMenuSnapshot Snapshot()const=0;
    virtual std::array<float,4> ButtonRectangle(unsigned)=0;
    virtual void Draw(float)=0;
    // Cache the latest pointer position even while another page owns hit testing,
    // so hover refresh after presenting the system page uses the live pointer.
    virtual void SetPointer(float,float){}
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
};
}
