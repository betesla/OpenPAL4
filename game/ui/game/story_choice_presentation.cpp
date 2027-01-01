#include "ui/game/story_choice_presentation.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
struct StoryChoicePresentation::Impl {
    std::shared_ptr<ControlPageView> page;Choose choose;Cancel cancel;std::uint64_t id{};unsigned count{},selected{},created{};bool shown{},keyboard{};
    std::array<float,2> bodyPos{},bodySize{},answerPos{},answerSize{};std::string bodyParent;
    static constexpr const char* root="di";
    static constexpr const char* body="Panelbody";
    static constexpr const char* answer="StaticAnswer";
    static constexpr const char* foot="Panelfoot";
    static std::string Panel(unsigned i){return "SelectDialogPanel_"+std::to_string(i);}
    static std::string Button(unsigned i){return "SelectDialogBtn_"+std::to_string(i);}
    Impl(std::shared_ptr<ControlPageView> p,UiReader reader,Choose c,Cancel x):page(std::move(p)),choose(std::move(c)),cancel(std::move(x)){
        if(!page||!reader||!choose||!cancel)throw std::invalid_argument("SelectDialog presentation services missing");
        DialogAssets assets(std::move(reader));const auto tree=assets.ControlTree("SelectDialog");
        const auto found=std::find_if(tree.begin(),tree.end(),[](const auto& node){return node.name==body;});
        if(found==tree.end()||found->parent.empty())throw std::logic_error("SelectDialog Panelbody parent missing");
        bodyParent=found->parent;
        bodyPos=page->RelativePosition(body);bodySize=page->RelativeSize(body);answerPos=page->RelativePosition(answer);answerSize=page->RelativeSize(answer);
        page->SetVisible(body,false);page->SetVisible(answer,false);page->SetPresented(false);
        page->BindInput([this](const ControlPointerEvent& e){
            if(!shown)return;
            for(unsigned i=0;i<count;++i)if(e.control==Button(i)){
                // The gold keyboard selection otherwise masks the cyan hover
                // and pressed sprites. Enter still picks the last hovered row.
                if(e.kind==ControlPointerEvent::Kind::move){
                    if(keyboard)page->SetSelected(Button(selected),false);
                    keyboard=false;
                    selected=i;
                }else if(e.kind==ControlPointerEvent::Kind::activate)Select(i);
                return;
            }
        });
        page->BindKeyInput([this](std::uint32_t key){if(!shown)return;if(key==1){auto token=id;shown=false;page->SetPresented(false);(void)cancel(token);return;}if(!count)return;if(key==200){selected=(selected+count-1)%count;Highlight();}else if(key==208){selected=(selected+1)%count;Highlight();}else if(key==28)Select(selected);});
    }
    ~Impl(){page->BindInput({});page->BindKeyInput({});page->SetPresented(false);}
    void Highlight(){keyboard=true;for(unsigned i=0;i<count;++i)page->SetSelected(Button(i),i==selected);}
    void Select(unsigned i){if(!shown||i>=count)return;auto token=id;shown=false;page->SetPresented(false);(void)choose(token,static_cast<std::int32_t>(i));}
    void Sync(const StoryChoiceView& view){
        if(!view.visible){shown=false;page->SetPresented(false);return;}
        if(shown&&id==view.id)return;
        if(view.options.size()>1024)throw std::invalid_argument("SelectDialog option limit");
        id=view.id;count=static_cast<unsigned>(view.options.size());selected=0;
        const auto parent=page->ParentSize(body);const auto parentWidth=parent[0],parentHeight=parent[1];
        while(created<count){
            const auto panel=Panel(created);
            page->CopyControl(body,panel,bodyParent);
            page->CopyControl(answer,Button(created),panel);
            ++created;
        }
        for(unsigned i=0;i<created;++i){auto p=Panel(i),b=Button(i);const bool active=i<count;page->SetVisible(p,active);page->SetVisible(b,active);if(!active)continue;
            page->SetPosition(p,{std::floor(bodyPos[0]*parentWidth+.5f),std::floor((bodyPos[1]+bodySize[1]*i)*parentHeight+.5f)});
            page->SetSize(p,{std::floor(bodySize[0]*parentWidth+.5f),std::floor(bodySize[1]*parentHeight+.5f)});
            const auto size=page->ParentSize(b);
            page->SetPosition(b,{std::floor(answerPos[0]*size[0]+.5f),std::floor(answerPos[1]*size[1]+.5f)});
            page->SetSize(b,{std::floor(answerSize[0]*size[0]+.5f),std::floor(answerSize[1]*size[1]+.5f)});
            // Format after the clone has inherited its final row height.
            page->SetText(b,view.options[i]);
            page->SetTextFormatting(b,2,2);
        }
        page->SetPosition(foot,{std::floor(bodyPos[0]*parentWidth+.5f),std::floor((bodyPos[1]+bodySize[1]*count)*parentHeight+.5f)});
        page->SetText("EditQuestion",view.question);const auto rootParent=page->ParentSize(root);page->SetPosition(root,{std::floor(rootParent[0]*.35f+.5f),std::floor(rootParent[1]*.3f+.5f)});page->SetAlwaysOnTop(root,true);shown=true;Highlight();page->SetPresented(true);
    }
};
StoryChoicePresentation::StoryChoicePresentation(std::shared_ptr<ControlPageView> p,UiReader reader,Choose c,Cancel x):impl_(std::make_unique<Impl>(std::move(p),std::move(reader),std::move(c),std::move(x))){}
StoryChoicePresentation::~StoryChoicePresentation()=default;
void StoryChoicePresentation::Synchronize(const StoryChoiceView& view){impl_->Sync(view);}
}
