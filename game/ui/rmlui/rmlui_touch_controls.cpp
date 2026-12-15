#include "ui/rmlui/rmlui_touch_controls.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <string>

namespace pal4::sdl_game {
namespace {
constexpr const char* markup=R"RML(<rml><head><style>
body { margin:0; width:100%; height:100%; pointer-events:none; }
.touch-circle { position:absolute; box-sizing:border-box; pointer-events:none; }
#stick { background-color:#21394455; border:2px #c2e7e380; }
#stick-inner { border:1px #d3f4e64d; }
#knob { background-color:#e1f4e7a0; border:2px #f5fff1c0; }
.touch-button { background-color:#263b435c; border:2px #d8eee2a8; }
.touch-button.pressed { background-color:#b9ded5b8; border-color:#f5fff2eb; }
.touch-label { position:absolute; left:0; top:0; width:100%; height:100%;
    font-family:pal4-system; color:#f2fff2e8; text-align:center; pointer-events:none; }
.touch-button.pressed .touch-label { color:#244c45ff; }
</style></head><body>
<div id="stick" class="touch-circle"></div>
<div id="stick-inner" class="touch-circle"></div>
<div id="knob" class="touch-circle"></div>
<div id="touch-a" class="touch-circle touch-button"><span class="touch-label">A</span></div>
<div id="touch-b" class="touch-circle touch-button"><span class="touch-label">B</span></div>
<div id="touch-x" class="touch-circle touch-button"><span class="touch-label">X</span></div>
<div id="touch-y" class="touch-circle touch-button"><span class="touch-label">Y</span></div>
</body></rml>)RML";
std::string Px(float value){return std::to_string(value)+"px";}
void Circle(Rml::Element& element,float x,float y,float radius){
    element.SetProperty("left",Px(x-radius));element.SetProperty("top",Px(y-radius));
    element.SetProperty("width",Px(radius*2));element.SetProperty("height",Px(radius*2));
    element.SetProperty("border-radius",Px(radius));
}
bool Valid(TouchControlPoint p){return std::isfinite(p.x)&&std::isfinite(p.y);}
}
TouchControlsView::TouchControlsView(Rml::Context& context):context_(context){
    document_=context_.LoadDocumentFromMemory(markup);
    if(!document_)throw std::runtime_error("cannot create touch control document");
    try{
        stick_=document_->GetElementById("stick");ring_=document_->GetElementById("stick-inner");knob_=document_->GetElementById("knob");
        const char* ids[]{"touch-a","touch-b","touch-x","touch-y"};
        for(unsigned i=0;i<4;++i)buttons_[i]=document_->GetElementById(ids[i]);
        if(!stick_||!ring_||!knob_||std::any_of(std::begin(buttons_),std::end(buttons_),[](auto* e){return !e;}))
            throw std::runtime_error("incomplete touch control document");
        document_->SetProperty("pointer-events","none");document_->Hide();
    }catch(...){document_->Close();document_=nullptr;throw;}
}
TouchControlsView::~TouchControlsView(){if(document_)document_->Close();}
void TouchControlsView::Sync(const TouchControlsLayout& layout,const TouchControlsVisual& visual){
    if(!visual.visible){if(shown_){document_->Hide();shown_=false;}return;}
    const auto viewport=context_.GetDimensions();
    if(layout.width<=0||layout.height<=0||viewport.x<=0||viewport.y<=0||
       !std::isfinite(layout.stickRadius)||!std::isfinite(layout.buttonRadius)||
       layout.stickRadius<=0||layout.buttonRadius<=0||!Valid(layout.stickCenter)||
       (visual.stickActive&&(!Valid(visual.stickCenter)||!Valid(visual.stickKnob)))||
       !std::all_of(layout.buttonCenters.begin(),layout.buttonCenters.end(),Valid)){
        if(shown_){document_->Hide();shown_=false;}return;
    }
    if(shown_ && viewport.x==lastWidth_ && viewport.y==lastHeight_ && layout==lastLayout_ && visual==lastVisual_){
        document_->PullToFront();
        return;
    }
    const bool changedMode=!shown_ || lastVisual_.combat!=visual.combat;
    lastLayout_=layout;lastVisual_=visual;lastWidth_=viewport.x;lastHeight_=viewport.y;
    const float sx=float(viewport.x)/layout.width,sy=float(viewport.y)/layout.height;
    const float scale=std::min(sx,sy);
    const auto center=visual.stickActive?visual.stickCenter:layout.stickCenter;
    const auto knob=visual.stickActive?visual.stickKnob:center;
    Circle(*stick_,center.x*sx,center.y*sy,layout.stickRadius*scale);
    Circle(*ring_,center.x*sx,center.y*sy,layout.stickRadius*scale*.72f);
    Circle(*knob_,knob.x*sx,knob.y*sy,layout.stickRadius*scale*.38f);
    for(unsigned i=0;i<4;++i){
        const auto& p=layout.buttonCenters[i];const float radius=layout.buttonRadius*scale;
        Circle(*buttons_[i],p.x*sx,p.y*sy,radius);buttons_[i]->SetClass("pressed",visual.buttons[i]);
        if(auto* label=buttons_[i]->QuerySelector(".touch-label")){
            if(changedMode && i==0)label->SetInnerRML(visual.combat?"A":"&#x4EA4;&#x4E92;");
            if(changedMode && i==3)label->SetInnerRML("&#x8DF3;&#x8DC3;");
            label->SetProperty("font-size",Px(radius*.82f));label->SetProperty("line-height",Px(radius*2));
        }
    }
    buttons_[1]->SetProperty("display",visual.combat?"block":"none");
    buttons_[2]->SetProperty("display",visual.combat?"block":"none");
    buttons_[3]->SetProperty("display",visual.fieldJumpVisible?"block":"none");
    if(!shown_){document_->Show(Rml::ModalFlag::None,Rml::FocusFlag::None);shown_=true;}
    // Other game HUD documents can be brought forward between frames.
    document_->PullToFront();
}
}
