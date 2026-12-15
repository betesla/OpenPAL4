#include "ui_input_services.h"
#include "media.h"
#include "core/scene/application_states.h"
#include <stdexcept>

namespace pal4::sdl_game {
namespace {constexpr std::uint32_t mode_token=1u,movie_token=0x100u;}
ChapterSdlUiInputServices::ChapterSdlUiInputServices(portable::ChapterApplicationStates& states,Media& media,
    IGlobalKeyDownSpecialRuntime* special):states_(states),media_(media),special_(special){}
std::uint32_t ChapterSdlUiInputServices::CurrentModeObject(){return states_.CurrentStateId()?mode_token:0u;}
std::uint32_t ChapterSdlUiInputServices::QueryMode(std::uint32_t token){
    const auto state=states_.CurrentStateId();
    if(token!=mode_token || !state)throw std::invalid_argument("foreign or retired application state");
    return *state;
}
std::uint32_t ChapterSdlUiInputServices::BinkPlayer(){return movie_token;}
bool ChapterSdlUiInputServices::BinkIsPlaying(std::uint32_t state){
    if(state!=movie_token+4u)throw std::invalid_argument("foreign movie state");
    return media_.PlayingMovie();
}
void ChapterSdlUiInputServices::CloseVideo(std::uint32_t player){
    if(player!=movie_token)throw std::invalid_argument("foreign movie player");
    if(!media_.SkipMovie("ui-key"))throw std::logic_error("active movie could not be skipped");
}
IGlobalKeyDownSpecialRuntime& ChapterSdlUiInputServices::Special()const{
    if(!special_)throw std::logic_error("UI screenshot and timer services are not bound");
    return *special_;
}
void ChapterSdlUiInputServices::CaptureScreenshot(){Special().CaptureScreenshot();}
bool ChapterSdlUiInputServices::IsTimerFrameVisible(std::uint32_t a){return Special().IsTimerFrameVisible(a);}
void ChapterSdlUiInputServices::DispatchTimerEvent(std::uint32_t a,std::uint32_t b,std::uint32_t c,std::uint32_t d){Special().DispatchTimerEvent(a,b,c,d);}
std::uint32_t ChapterSdlUiInputServices::FindFrame(std::uint32_t a,std::uint32_t b){return Special().FindFrame(a,b);}
std::uint32_t ChapterSdlUiInputServices::CreateDocument(){return Special().CreateDocument();}
std::uint32_t ChapterSdlUiInputServices::FindAttribute(std::uint32_t a,std::string_view b){return Special().FindAttribute(a,b);}
void ChapterSdlUiInputServices::SetAttributeInt(std::uint32_t a,std::uint32_t b){Special().SetAttributeInt(a,b);}
void ChapterSdlUiInputServices::AddAttributeInt(std::uint32_t a,std::string_view b,std::uint32_t c){Special().AddAttributeInt(a,b,c);}
void ChapterSdlUiInputServices::ChangeGameState(std::uint32_t a,std::uint32_t b){Special().ChangeGameState(a,b);}
void ChapterSdlUiInputServices::DestroyDocument(std::uint32_t a){Special().DestroyDocument(a);}
}
