#include "ui/game/world_map_presentation.h"
#include "core/scene/world_map.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
struct WorldMapPresentation::Impl {
    std::shared_ptr<ControlPageView> page;Select select;PromptFactory promptFactory;PromptText promptText;Confirm confirm;std::shared_ptr<PromptView> prompt;std::optional<std::uint32_t> promptId;bool visible{},flying{};std::optional<std::size_t> pending;std::array<bool,21> available{};unsigned cursor{};
    bool keyboardFocus{};
    static constexpr std::array<unsigned,21> order{14,1,15,2,5,6,7,8,10,19,16,11,18,0,20,12,3,4,17,13,9};
    static std::string Button(unsigned i){return "Btn"+std::to_string(i+1);}
    Impl(std::shared_ptr<ControlPageView> p,Layout layout,Select s,PromptFactory factory,PromptText text,Confirm confirmCallback):page(std::move(p)),select(std::move(s)),promptFactory(std::move(factory)),promptText(std::move(text)),confirm(std::move(confirmCallback)){
        if(!page||!layout||!select||!promptFactory||!promptText||!confirm)throw std::invalid_argument("WorldMap presentation services missing");
        std::array<std::array<float,2>,21> positions{};for(unsigned i=0;i<21;++i)positions[i]=page->RelativePosition(Button(i));layout(positions);
        page->SetPresented(false);
        page->BindInput([this](const ControlPointerEvent& e){if(!visible||flying||pending||promptId)return;for(unsigned i=0;i<21;++i)if(e.control==Button(i)&&available[i]){if(e.kind==ControlPointerEvent::Kind::move){cursor=i;Highlight();}else if(e.kind==ControlPointerEvent::Kind::activate)select(i);return;}});
        page->BindKeyInput([this](std::uint32_t key){
            if(!visible||flying||pending||promptId)return;
            if(key==28){if(available[cursor])select(cursor);return;}
            if(key!=200&&key!=208&&key!=203&&key!=205)return;
            const auto it=std::find(order.begin(),order.end(),cursor);
            auto pos=static_cast<std::size_t>(it-order.begin());
            for(unsigned n=0;n<order.size();++n){
                pos=(pos+((key==200||key==203)?order.size()-1:1))%order.size();
                if(!available[order[pos]])continue;
                // The landmarks have hover art but no selected image. Retire
                // any pointer press/hover before using that art for navigation.
                if(!keyboardFocus){page->PointerCancel();page->PointerMove(0,0);}
                page->SetHighlighted(Button(cursor),false);
                cursor=order[pos];keyboardFocus=true;
                page->SetHighlighted(Button(cursor),true);
                Highlight();
                break;
            }
        });
    }
    ~Impl(){if(prompt){prompt->BindInput({});prompt->SetPresented(false);}page->BindInput({});page->BindKeyInput({});page->SetPresented(false);}
    void ClearKeyboardFocus(){
        if(keyboardFocus){page->SetHighlighted(Button(cursor),false);keyboardFocus=false;}
    }
    void Highlight(){for(unsigned i=0;i<21;++i)page->SetSelected(Button(i),available[i]&&i==cursor);}
    void Sync(const ChapterWorldMapView& view){
        visible=view.visible;flying=view.flying;pending=view.pending;
        if(!visible||flying||!view.locations[cursor].state||!view.locations[cursor].enabled)ClearKeyboardFocus();
        if(!visible){if(prompt)prompt->SetPresented(false);promptId.reset();page->SetPresented(false);return;}
        // Present the base map before the prompt and leave its stacking order
        // alone on later frames.
        if(!page->Presented())page->SetPresented(true);
        if(view.prompt!=promptId){
            if(prompt){prompt->BindInput({});prompt->SetPresented(false);prompt.reset();}
            promptId=view.prompt;
            if(promptId){const bool yesNo=view.pending.has_value();prompt=promptFactory(PromptKind::common);if(!prompt)throw std::logic_error("WorldMap prompt factory returned null");
                prompt->SetVisible(PromptControl::ok,!yesNo);
                prompt->SetVisible(PromptControl::yes,yesNo);
                prompt->SetVisible(PromptControl::no,yesNo);
                prompt->BindInput([this,yesNo](bool key,std::uint32_t v){const bool yes=key?v==28:v==std::uint32_t(yesNo?PromptControl::yes:PromptControl::ok);const bool no=key?v==1:yesNo&&v==std::uint32_t(PromptControl::no);if(!yes&&!no)return;prompt->SetPresented(false);promptId.reset();confirm(yes);});
                prompt->SetText(promptText(*promptId));LayoutGamePrompt(*prompt);prompt->SetPresented(true);}
        }
        for(unsigned i=0;i<21;++i){const auto& loc=view.locations[i];available[i]=loc.state!=0&&loc.enabled;page->SetVisible(Button(i),loc.state!=0);page->SetEnabled(Button(i),loc.enabled);}
        page->SetVisible("ImgRole",view.marker_visible);const auto parent=page->ParentSize("ImgRole");page->SetPosition("ImgRole",{std::floor(view.marker[0]*parent[0]+.5f),std::floor(view.marker[1]*parent[1]+.5f)});
        if(!view.sequence.empty())page->SetSequence("ImgRole",view.sequence);
        Highlight();
    }
};
WorldMapPresentation::WorldMapPresentation(std::shared_ptr<ControlPageView> page,Layout layout,Select select,PromptFactory factory,PromptText text,Confirm confirm):impl_(std::make_unique<Impl>(std::move(page),std::move(layout),std::move(select),std::move(factory),std::move(text),std::move(confirm))){}
WorldMapPresentation::~WorldMapPresentation()=default;
void WorldMapPresentation::Synchronize(const ChapterWorldMapView& view){impl_->Sync(view);}
void WorldMapPresentation::Draw(float t){if(!impl_->visible)return;impl_->page->Draw(t);if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->Draw(t);}
void WorldMapPresentation::Key(std::uint32_t k){if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->Key(k);else impl_->page->Key(k);}
void WorldMapPresentation::PointerMove(float x,float y){if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->PointerMove(x,y);else{impl_->ClearKeyboardFocus();impl_->page->PointerMove(x,y);}}
void WorldMapPresentation::PointerDown(){if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->PointerDown();else impl_->page->PointerDown();}
void WorldMapPresentation::PointerUp(){if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->PointerUp();else impl_->page->PointerUp();}
void WorldMapPresentation::PointerCancel(){if(impl_->prompt&&impl_->prompt->Presented())impl_->prompt->PointerCancel();else impl_->page->PointerCancel();}
}
