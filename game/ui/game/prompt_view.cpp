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
}
