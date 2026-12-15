#include "rmlui_title_cast.h"
#include <stdexcept>
#include <utility>
using namespace pal4;
using namespace pal4::portable;
RmlTitleCast::RmlTitleCast(std::shared_ptr<ControlPageView> view,std::span<const OriginalIntroduction> records):view_(std::move(view)) {
    if(!view_)throw std::invalid_argument("Cast requires a view");
    for(const auto& r:records)if(r.id==17 || r.id==18)
        if(!records_.emplace(r.id,r.text).second)throw std::runtime_error("duplicate Cast record");
    if(records_.size()!=2)throw std::runtime_error("Cast source records 17 and 18 required");
    state_.Write(0x40,4);state_.Write(0x44,3);state_.Write(0x48,1);state_.Write(0x4c,2);state_.Write(0x50,5);
    view_->BindInput([this](const auto& e){Input(e);});
    view_->BindPointerRelease([this](const auto& e){if(!captured_)Release(e.control);});
    view_->BindGestureInput([this](const auto& e){if(e.control!="BtnCast" && e.control!="BtnWebsite")return;
        captured_=e.phase==ControlGestureEvent::Phase::press;
        if(e.phase==ControlGestureEvent::Phase::release)Release(e.control);});
}
RmlTitleCast::~RmlTitleCast(){view_->BindInput({});view_->BindPointerRelease({});view_->BindGestureInput({});view_->SetPresented(false);}
std::string_view RmlTitleCast::Name(unsigned id){switch(id){case 1:return "BtnCast";case 2:return "BtnWebsite";case 3:return "BtnClose";case 4:return "EditInfo";case 5:return "PanelInfo";default:throw std::out_of_range("Cast control");}}
void RmlTitleCast::Open(){view_->SetPresented(true);HidePanel();index_=0;(void)UiNavigationList::SelectCurrent(nav,*this);Select(1);}
void RmlTitleCast::Select(unsigned id){record_=WindowUserId(id);(void)UiObjectTextDisplay::SetTextAndVisibility(state_,owner,id,*this);}
void RmlTitleCast::Input(const ControlPointerEvent& e){
    if(e.kind==ControlPointerEvent::Kind::activate){if(e.control=="BtnClose")close_=true;
        else if(e.control=="BtnCast")Select(1);else if(e.control=="BtnWebsite")Select(2);}
}
void RmlTitleCast::Release(std::string_view name){if(name=="BtnCast")index_=0;else if(name=="BtnWebsite")index_=1;}
void RmlTitleCast::Key(unsigned code){if(panel_){(void)UiObjectPanelInput::Handle(code,*this);return;}
    if(code==1){close_=true;return;}code_=code;(void)UiNavigationList::HandleKey(nav,event,*this);}
void RmlTitleCast::HidePanel(){panel_=false;view_->SetVisible("PanelInfo",false);view_->SetEnabled("BtnCast",true);view_->SetEnabled("BtnWebsite",true);}
void RmlTitleCast::SetEnabled(unsigned id,bool value){view_->SetEnabled(Name(id),value);}
void RmlTitleCast::SetVisible(unsigned id,bool value){view_->SetVisible(Name(id),value);}
unsigned RmlTitleCast::WindowUserId(unsigned id){if(id==1)return 17;if(id==2)return 18;throw std::out_of_range("Cast record button");}
unsigned RmlTitleCast::TriggerRecord(unsigned member,unsigned id){if(member!=0x34 || !records_.contains(id))throw std::out_of_range("Cast record");return id;}
std::string_view RmlTitleCast::TriggerText(unsigned id){return records_.at(id);}
unsigned RmlTitleCast::BuildCeguiString(std::string_view text,unsigned size){if(text.size()!=size)throw std::logic_error("Cast text length");temporary_=text;return 1;}
void RmlTitleCast::SetText(unsigned id,unsigned token){if(token!=1)throw std::logic_error("Cast text token");view_->SetText(Name(id),temporary_);}
void RmlTitleCast::DestroyCeguiString(unsigned token){if(token!=1)throw std::logic_error("Cast text token");temporary_.clear();}
int RmlTitleCast::InsertActive(unsigned array,unsigned member){if(array!=0x134 || member!=owner+0x54)throw std::logic_error("Cast activity");panel_=true;return 1;}
unsigned RmlTitleCast::ReadWord(unsigned address){if(address==nav+8)return buttons;if(address==nav+12 || address==nav+16)return buttons+8;if(address==nav+20)return index_;if(address==buttons)return 1;if(address==buttons+4)return 2;if(address==event+16)return code_;throw std::out_of_range("Cast navigation read");}
void RmlTitleCast::WriteWord(unsigned address,unsigned value){if(address!=nav+20)throw std::out_of_range("Cast navigation write");index_=value;}
void RmlTitleCast::WriteByte(unsigned address,std::uint8_t value){view_->SetHighlighted(Name(address-1201),value!=0);}
std::uint8_t RmlTitleCast::ReadByte(unsigned address){return view_->IsSelected(Name(address-1202))?1:0;}
void RmlTitleCast::SetButtonSelected(unsigned id,bool value){view_->SetSelected(Name(id),value);}
bool RmlTitleCast::IsDisabled(unsigned id){return !view_->IsEnabled(Name(id));}
bool RmlTitleCast::IsVisible(unsigned id){return view_->IsVisible(Name(id));}
unsigned RmlTitleCast::InvokeCycle(unsigned list,unsigned slot,unsigned previous){if(list!=nav)throw std::out_of_range("Cast navigation");if(slot==24)return UiNavigationList::CycleNext(list,previous,*this);if(slot==28)return UiNavigationList::CyclePrevious(list,previous,*this);throw std::out_of_range("Cast navigation slot");}
void RmlTitleCast::MouseAtCenter(unsigned id){const auto r=view_->Rectangle(Name(id));view_->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view_->PointerDown();view_->PointerUp();}
