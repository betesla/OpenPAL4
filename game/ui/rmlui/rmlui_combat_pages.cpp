#include "rmlui_combat_pages.h"
#include "ui/rmlui/views/control_page_view.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "ui/rmlui/views/viewport.h"
#include <RmlUi/Core/Context.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
std::size_t RmlCombatPages::Index(Page page) {
    const auto index=static_cast<std::size_t>(page);
    if(index>=4)throw std::out_of_range("unknown Combat page");
    return index;
}
RmlCombatPages::RmlCombatPages(Rml::Context& context,const std::string& assets,portable::UiReader reader)
    :context_(context) {
    constexpr const char* layouts[]{"CombatMainWindow","CombatActionConsoleWindow","CombatRoleState","CombatEndingWindow"};
    for(std::size_t i=0;i<pages_.size();++i){
        pages_[i]=rmlui::CreateControlPageView(context,assets,reader,layouts[i]);
        pages_[i]->BindInput([this,i](const portable::ControlPointerEvent& event){
            if(!inputs_[i])throw std::logic_error("Combat page input owner is not bound");
            inputs_[i](event);
        });
    }
    // The original Main staging hides the monster hover panel before it is
    // exposed; a real hover owner may show it later with populated text.
    pages_[Index(Page::main)]->SetVisible("PanelMonsterInfo",false);
}
RmlCombatPages::~RmlCombatPages(){try{PointerCancel();for(auto& page:pages_)page->SetPresented(false);}catch(...) {}}
void RmlCombatPages::BindFeedback(std::function<void(SoundEvent)> feedback){
    feedback_=std::move(feedback);
    for(auto& page:pages_)page->BindControlFeedback(feedback_);
    if(modal_)modal_->BindControlFeedback(feedback_);
}
void RmlCombatPages::Bind(Page page,Input input){
    const auto i=Index(page);if(pages_[i]->Presented())throw std::logic_error("Combat page binding must change while hidden");
    inputs_[i]=std::move(input);
}
void RmlCombatPages::BindAction(portable::CombatCommandSelection& commands,
    portable::CombatActorRegistry& actors,std::function<std::optional<std::uint32_t>()> actor,Input other){
    if(!actor || !other)throw std::invalid_argument("Combat Action requires live actor and other command owners");
    Bind(Page::action,[&commands,&actors,actor=std::move(actor),other=std::move(other)](const portable::ControlPointerEvent& event){
        if(event.kind!=portable::ControlPointerEvent::Kind::activate || event.control!="BtnAttack"){other(event);return;}
        const auto current=actor();
        if(!current || !actors.Contains(*current) || actors.Kind(*current)!=portable::CombatActorKind::player)
            throw std::logic_error("Combat Attack requires the live Action Player");
        commands.DispatchAttack(*current);
    });
}
portable::ControlPageView& RmlCombatPages::View(Page page){return *pages_[Index(page)];}
std::shared_ptr<portable::ControlPageView> RmlCombatPages::RetainView(Page page){return pages_[Index(page)];}
void RmlCombatPages::SetVisible(Page page,bool visible){
    const auto i=Index(page);if(visible && !inputs_[i])throw std::logic_error("Combat page requires a real input owner");
    if(page==Page::main && !visible && monsterInfoRecord_){
        pages_[i]->SetVisible("PanelMonsterInfo",false);
        monsterInfoRecord_.reset();
    }
    if(!visible && captured_==i)PointerCancel();pages_[i]->SetPresented(visible);
}
void RmlCombatPages::ShowMonsterInfo(const portable::CombatActorRegistry& actors,std::uint32_t target){
    ShowMonsterDetails(actors,target,nullptr);
}
void RmlCombatPages::ShowMonsterDetails(const portable::CombatActorRegistry& actors,std::uint32_t target,
                                       const std::string* suffix){
    auto& view=View(Page::main);
    constexpr auto panel="PanelMonsterInfo",edit="EditMonsterInfo";
    const auto* monster=view.Presented() && !modal_ && target && actors.Contains(target) &&
        actors.Kind(target)==portable::CombatActorKind::monster ? &actors.Monster(target) : nullptr;
    monsterActor_=monster?target:0;
    if(!suffix && monster && monsterInfoRecord_==monster->Id())return;
    // MA_DESC is the original record +1032, already decoded by the database reader.
    const auto* field=monster?monster->BaseProperties().Find("MA_DESC"):nullptr;
    const auto* text=field?std::get_if<std::string>(field):nullptr;
    if(!monster || ((!text || text->empty()) && (!suffix || suffix->empty()))){
        if(monsterInfoRecord_)view.SetVisible(panel,false);
        monsterInfoRecord_.reset();
        return;
    }
    std::string message=text?*text:std::string{};
    if(suffix){
        // Preserve any status tail supplied by an alternative monster DB.
        const auto pos=message.rfind("<br/>");
        const bool tail=pos!=std::string::npos &&
            (pos+5==message.size() || message.compare(pos+5,7,"<image ")==0);
        message.insert(tail?pos:message.size(),*suffix);
        // Same species can have different current values and status lists.
        if(monsterInfoRecord_==monster->Id() && view.Snapshot().controls.at(edit).text==message)return;
    }
    view.SetTextWrapping(edit,false);
    view.SetText(edit,message);
    // Same 5dp text allowance and original frame insets as UpdateDialogLayout.
    const auto extent=view.TextExtent(edit);
    const auto inner=view.Rectangle(edit),outer=view.Rectangle(panel);
    const std::array size{extent[0]+5.f,extent[1]+5.f};
    view.SetSize(edit,size);
    view.SetSize(panel,{size[0]+outer[2]-inner[2],size[1]+outer[3]-inner[3]});
    // The rich text view enables mouse input when rebuilt; override it last.
    view.SetInputBlocker(edit,false);
    view.SetInputBlocker(panel,false);
    view.SetVisible(panel,true);
    monsterInfoRecord_=monster->Id();
    FitMonsterInfo();
}
void RmlCombatPages::FitMonsterInfo(){
    // Respect the measured rich text and frame insets. Move only the parent
    // and restore its authored origin when a shorter description fits again.
    const auto size=context_.GetDimensions();
    if(size.x<=0 || size.y<=0)return;
    monsterViewport_={size.x,size.y};
    auto& page=View(Page::main);
    const auto root=page.Rectangle("Root"),box=page.Rectangle("PanelMonsterInfo");
    if(!monsterAnchor_)monsterAnchor_=std::array{box[0]-root[0],box[1]-root[1]};
    const rmlui::UiViewport viewport(size.x,size.y);
    const float left=viewport.ToSource(0,0)[0]+4.f;
    const float right=viewport.ToSource(float(size.x),0)[0]-4.f-box[2];
    float x=root[0]+(*monsterAnchor_)[0],y=root[1]+(*monsterAnchor_)[1];
    if(monsterProjection_ && monsterActor_){
        if(const auto hit=monsterProjection_(monsterActor_,size.x,size.y)){
            const auto center=viewport.ToSource((*hit)[0],(*hit)[1]);
            const float gap=std::max(22.f,(*hit)[2]/viewport.Scale()+10.f);
            const float top=viewport.ToSource(0,0)[1]+8.f;
            const float bottom=viewport.ToSource(0,float(size.y))[1]-8.f-box[3];
            // Prefer the left flank. Keep the marker and the lower HUD clear.
            x=center[0]-gap-box[2];
            if(x<left)x=center[0]+gap;
            y=std::clamp(center[1]-box[3]*.7f,top,std::max(top,std::min(bottom,420.f-box[3])));
        }
    }
    if(right>=left)x=std::clamp(x,left,right);
    // The nine translucent images cache their rounded sizes. Keep the
    // pixel phase constant as the projected target moves between frames.
    const auto desired=viewport.ToPixels(x,y);
    const auto current=viewport.ToPixels(box[0],box[1]);
    const float px=std::round(desired[0]),py=std::round(desired[1]);
    if(std::abs(px-current[0])>.01f || std::abs(py-current[1])>.01f){
        const auto snapped=viewport.ToSource(px,py);
        page.SetPosition("PanelMonsterInfo",{snapped[0]-root[0],snapped[1]-root[1]});
    }
}
void RmlCombatPages::SetModal(std::shared_ptr<portable::ControlPageView> modal){
    if(modal_==modal)return;
    PointerCancel();
    if(modal_)modal_->SetPresented(false);
    modal_=std::move(modal);
    if(modal_)modal_->BindControlFeedback(feedback_);
}
void RmlCombatPages::Draw(float elapsed){
    // All pages share one Rml context; one Draw submits the entire context.
    for(auto& page:pages_)if(page->Presented())page->Update(elapsed);
    if(monsterInfoRecord_ && View(Page::main).Presented()){
        const auto size=context_.GetDimensions();
        if(monsterProjection_ || monsterViewport_!=std::array{size.x,size.y})FitMonsterInfo();
    }
    if(modal_ && modal_->Presented()){modal_->Update(elapsed);modal_->Draw(0);return;}
    for(auto& page:pages_)if(page->Presented()){page->Draw(0);return;}
}
void RmlCombatPages::PointerMove(float x,float y){
    if(modal_){modalPointer_=std::array{x,y};modal_->PointerMove(x,y);return;}
    if(captured_){pages_[*captured_]->PointerMove(x,y);return;}
    hovered_.reset();
    for(std::size_t i=pages_.size();i-->0;)if(pages_[i]->Presented() && !pages_[i]->HitControl(x,y).empty()){hovered_=i;break;}
    if(hovered_)pages_[*hovered_]->PointerMove(x,y);
}
bool RmlCombatPages::PointerDown(){
    if(modal_){modalCaptured_=true;modal_->PointerDown();return true;}
    if(!hovered_)return false;captured_=hovered_;pages_[*captured_]->PointerDown();return true;
}
bool RmlCombatPages::PointerUp(){
    if(modal_){
        auto modal=modal_;
        if(std::exchange(modalCaptured_,false))modal->PointerUp();
        return true;
    }
    if(!captured_)return false;const auto i=*std::exchange(captured_,{});auto page=pages_[i];page->PointerUp();return true;
}
void RmlCombatPages::PointerCancel(){
    modalPointer_.reset();
    if(modal_)modal_->PointerCancel();
    modalCaptured_=false;
    if(captured_){const auto i=*std::exchange(captured_,{});pages_[i]->PointerCancel();}
    hovered_.reset();
}
bool RmlCombatPages::ScrollModal(float steps){
    if(!modal_ || !modal_->Presented())return false;
    // Combat selectors have one fixed-height list. SDL reports positive
    // steps upwards, while the viewport measures pixels down from the top.
    if(modalCaptured_ || steps==0.f)return true;
    const auto list=modal_->ListSnapshot("List");
    if(list.heights.empty() || list.maximum<=0.f)return true;
    const float offset=std::clamp(list.scroll-steps*list.heights.front(),0.f,list.maximum);
    if(offset==list.scroll)return true;
    modal_->SetListScroll("List",offset);
    // Refresh the highlighted row and description under a stationary mouse.
    if(modalPointer_)modal_->PointerMove((*modalPointer_)[0],(*modalPointer_)[1]);
    return true;
}
}
