#include "ui/rmlui/views/jump_progress_view.h"
#include "core/characters/jump_hint_progress_bar.h"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::rmlui {
namespace {
constexpr std::string_view mask="ImgProgess"; // Original layout spelling.
}
JumpProgressView::JumpProgressView(std::shared_ptr<portable::ControlPageView> view)
    :view_(std::move(view)){
    if(!view_)throw std::invalid_argument("missing JumpHintWindow view");
    position_=view_->RelativePosition(mask);
    size_=view_->RelativeSize(mask);
    if(!std::isfinite(size_[0]) || size_[0]<=0.f)throw std::logic_error("invalid JumpHintWindow mask width");
    view_->SetAlwaysOnTop("Root",true);
    view_->SetPresented(false);
}
void JumpProgressView::SetCharge(bool visible,float progress){
    if(!visible){
        if(Presented())view_->SetPresented(false);
        return;
    }
    if(!std::isfinite(progress) || progress<0.f || progress>1.f)
        throw std::invalid_argument("invalid JumpHintWindow charge");
    const auto geometry=JumpHintProgressBar::RemainingMask(position_[0],size_[0],progress);
    const auto parent=view_->ParentSize(mask);
    view_->SetSize(mask,{geometry.width*parent[0],size_[1]*parent[1]});
    view_->SetPosition(mask,{geometry.x*parent[0],position_[1]*parent[1]});
    if(!Presented())view_->SetPresented(true);
}
bool JumpProgressView::Presented() const{return view_->Presented();}
void JumpProgressView::Draw(float elapsed){if(Presented())view_->Draw(elapsed);}
}
