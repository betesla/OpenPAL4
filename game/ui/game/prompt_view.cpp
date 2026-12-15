#include "ui/game/prompt_view.h"
#include <stdexcept>
namespace pal4::portable {
std::string_view PromptControlName(PromptControl id){
    switch(id){case PromptControl::root:return "Root";case PromptControl::ok:return "BtOk";
    case PromptControl::yes:return "BtYes";case PromptControl::no:return "BtNo";
    case PromptControl::message:return "Message";case PromptControl::message_frame:return "FrameMessage";
    case PromptControl::button_frame:return "FrameButton";}throw std::invalid_argument("unknown prompt control");
}
PromptControl PromptControlFromName(std::string_view name){
    for(unsigned i=1;i<=7;++i)if(PromptControlName(static_cast<PromptControl>(i))==name)return static_cast<PromptControl>(i);
    throw std::invalid_argument("unknown prompt control name");
}

namespace {
void LayoutPrompt(PromptView& view,const std::array<float,2>* button_anchor) {
    auto message=view.Geometry(PromptControl::message);
    auto frame=view.Geometry(PromptControl::message_frame);
    const float text_height=view.TextHeight()+8.f;
    const float delta=text_height-message[3];
    message[3]=text_height;
    frame[3]+=delta;
    view.SetGeometry(PromptControl::message,message);
    view.SetGeometry(PromptControl::message_frame,frame);
    for(const auto control:{PromptControl::button_frame,PromptControl::ok,PromptControl::yes,PromptControl::no}){
        auto box=view.Geometry(control);
        box[1]+=delta;
        view.SetGeometry(control,box);
    }
    const auto extent=view.ParentExtent(PromptControl::root);
    const auto buttons=view.Geometry(PromptControl::button_frame);
    auto root=view.Geometry(PromptControl::root);
    if(button_anchor){
        root[0]=extent[0]*(*button_anchor)[0]-frame[2]*.5f;
        root[1]=extent[1]*(*button_anchor)[1]-frame[3]-buttons[3]*.5f;
    }else{
        root[0]=(extent[0]-frame[2])*.5f;
        root[1]=(extent[1]-frame[3]-buttons[3])*.5f;
    }
    view.SetGeometry(PromptControl::root,root);
}
}
void LayoutGamePrompt(PromptView& view){LayoutPrompt(view,nullptr);}
void LayoutGamePrompt(PromptView& view,std::array<float,2> anchor){LayoutPrompt(view,&anchor);}
}
