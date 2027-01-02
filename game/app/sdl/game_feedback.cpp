#include "ui/game/ui_i18n.h"
#include "game_feedback.h"
#ifdef PAL4_DESKTOP_PANEL
#include "desktop_panel.h"
#elif defined(PAL4_IOS)
#include "../../ports/apple/apple_player.h"
#endif
#include "core/base/diagnostic_snapshots.h"
#include "lodepng.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <random>
#include <utility>
#ifdef __SWITCH__
#include <switch.h>
#include "../../ports/switch/feedback_keyboard.h"
#include "../../ports/switch/tap.h"
#endif

namespace pal4::sdl_game {
namespace fbLang = portable::i18n;
#ifdef __ANDROID__
bool TakeAndroidFeedbackRequest() noexcept;
void SetAndroidFeedbackVisible(bool visible);
bool EditAndroidFeedbackText(int field,const std::string& initial);
void ResetAndroidFeedbackText();
std::optional<std::pair<int,std::string>> TakeAndroidFeedbackText();
#endif
namespace {
std::string NewReportId(){
    std::array<unsigned char,16> bytes{};
#ifdef __SWITCH__
    if(R_FAILED(csrngInitialize()))throw std::runtime_error("Switch random source unavailable");
    const auto randomResult=csrngGetRandomBytes(bytes.data(),bytes.size());
    csrngExit();
    if(R_FAILED(randomResult))throw std::runtime_error("Switch random source unavailable");
#else
    std::random_device random;
    for(auto& byte:bytes)byte=static_cast<unsigned char>(random());
#endif
    bytes[6]=(bytes[6]&0x0f)|0x40;
    bytes[8]=(bytes[8]&0x3f)|0x80;
    std::ostringstream id;
    id<<std::hex<<std::setfill('0');
    for(std::size_t i=0;i<bytes.size();++i){
        if(i==4||i==6||i==8||i==10)id<<'-';
        id<<std::setw(2)<<static_cast<unsigned>(bytes[i]);
    }
    return id.str();
}
bool ValidId(std::string_view id){
    if(id.size()!=36||id[14]!='4'||std::string_view("89ab").find(id[19])==std::string_view::npos)return false;
    for(std::size_t i=0;i<id.size();++i)
        if(i==8||i==13||i==18||i==23){
            if(id[i]!='-')return false;
        }else if(std::string_view("0123456789abcdef").find(id[i])==std::string_view::npos)return false;
    return true;
}
std::string EncodeBase64(const std::vector<std::uint8_t>& bytes){
    constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((bytes.size()+2)/3*4);
    for(std::size_t i=0;i<bytes.size();i+=3){
        const auto remaining=bytes.size()-i;
        const unsigned bits=(unsigned(bytes[i])<<16)|(remaining>1?unsigned(bytes[i+1])<<8:0)|
            (remaining>2?unsigned(bytes[i+2]):0);
        result+=alphabet[(bits>>18)&63];result+=alphabet[(bits>>12)&63];
        result+=remaining>1?alphabet[(bits>>6)&63]:'=';
        result+=remaining>2?alphabet[bits&63]:'=';
    }
    return result;
}
std::string Summary(const FeedbackSnapshot& snapshot){
    std::ostringstream info;
    info.imbue(std::locale::classic());
    if(!snapshot.version.empty())info<<snapshot.version<<"   ·   ";
    info<<(snapshot.load?fbLang::Tr("feedback.load"):snapshot.save?fbLang::Tr("feedback.save"):snapshot.puzzle?fbLang::Tr("feedback.puzzle"):
         snapshot.combat_selector?fbLang::Tr("feedback.command"):snapshot.target?fbLang::Tr("feedback.target"):snapshot.combat?fbLang::Tr("feedback.combat"):
         snapshot.tutorial?fbLang::Tr("feedback.tutorial"):snapshot.menu?fbLang::Tr("feedback.menu"):snapshot.dialogue?fbLang::Tr("feedback.dialog"):snapshot.title?fbLang::Tr("feedback.main"):fbLang::Tr("feedback.world"));
    if(!snapshot.page.empty())info<<" ("<<snapshot.page<<')';
    if(FeedbackIdentifier(snapshot.world,24)){
        info<<"   ·   "<<snapshot.world;
        if(FeedbackIdentifier(snapshot.scene,24))info<<" / "<<snapshot.scene;
        if(snapshot.story)info<<" · "<<fbLang::Trf("feedback.story",{std::to_string(*snapshot.story)});
    }
    return info.str();
}
}

GameFeedback::GameFeedback(Rml::Context& context,std::filesystem::path profile)
    :view_(context),profile_(std::move(profile)){}

void GameFeedback::LoadProfile(){
    if(!testerId_.empty())return;
    std::ifstream profile(profile_,std::ios::binary);
    if(!profile){
        auto backup=profile_;backup+=".bak";
        profile.open(backup,std::ios::binary);
    }
    std::string storedId;
    std::getline(profile,storedId);
    std::getline(profile,nickname_);
    if(nickname_.size()>256)nickname_.clear();
    testerId_=FeedbackDeviceId();
    if(!ValidId(testerId_))testerId_=ValidId(storedId)?storedId:NewReportId();
    // The device-derived ID may become available after a fallback. The
    // locally chosen display name is independent of that identifier.
    if(storedId!=testerId_)(void)SaveProfile();
}

bool GameFeedback::SaveProfile() const{
    std::error_code error;
    std::filesystem::create_directories(profile_.parent_path(),error);
    if(error)return false;
    const auto temp=std::filesystem::path(profile_).concat(".new");
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        out<<testerId_<<'\n'<<nickname_<<'\n';
        out.close();
        if(!out)return false;
    }
    std::filesystem::rename(temp,profile_,error);
    if(!error)return true;
    // libnx/FAT cannot replace an existing target with rename. Keep the last
    // committed profile recoverable until the new one is installed.
    error.clear();
    if(!std::filesystem::is_regular_file(profile_,error) || error)return false;
    auto backup=profile_;backup+=".bak";
    std::filesystem::remove(backup,error);
    if(error)return false;
    std::filesystem::rename(profile_,backup,error);
    if(error)return false;
    std::filesystem::rename(temp,profile_,error);
    std::error_code cleanup;
    if(error)std::filesystem::rename(backup,profile_,cleanup);
    else std::filesystem::remove(backup,cleanup);
    return !error;
}

bool GameFeedback::HandleEvent(const SDL_Event& event,SDL_Window* window){
#ifdef __ANDROID__
    const bool was_open=view_.IsOpen();
    const bool consumed=view_.HandleEvent(event,window);
    if(was_open && !view_.IsOpen())SetAndroidFeedbackVisible(false);
    return consumed;
#elif defined(__SWITCH__)
    // SDL names buttons by position. Match the player's Nintendo A/B mapping
    // without changing the original event seen by the game.
    if (view_.IsOpen() && (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP)) {
        auto mapped=event;
        if (event.cbutton.button==SDL_CONTROLLER_BUTTON_B) mapped.cbutton.button=SDL_CONTROLLER_BUTTON_A;
        else if (event.cbutton.button==SDL_CONTROLLER_BUTTON_A) mapped.cbutton.button=SDL_CONTROLLER_BUTTON_B;
        return view_.HandleEvent(mapped,window);
    }
    // Feedback consumes normalized contacts before the game pointer pass.
    if ((event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEBUTTONUP) &&
        event.button.which==SDL_TOUCH_MOUSEID) {
        SDL_Event contact{};
        contact.type=event.type==SDL_MOUSEBUTTONDOWN ? SDL_FINGERDOWN : SDL_FINGERUP;
        contact.tfinger.x=float(event.button.x)/switch_game::touchWidth;
        contact.tfinger.y=float(event.button.y)/switch_game::touchHeight;
        return view_.HandleEvent(contact,window);
    }
    return view_.HandleEvent(event,window);
#else
    return view_.HandleEvent(event,window);
#endif
}
void GameFeedback::Tick(){
#ifdef __ANDROID__
    if(view_.IsOpen()){
        if(auto edit=TakeAndroidFeedbackText())view_.SetFieldText(edit->first,std::move(edit->second));
        if(const int field=view_.TakeEditField())
            if(!EditAndroidFeedbackText(field,view_.FieldText(field)))view_.SetResult("无法打开输入框，请重试。");
    }
#elif defined(__SWITCH__)
    if(const int field=view_.TakeEditField())
        if(auto text=switch_game::EditFeedbackText(field,view_.FieldText(field)))view_.SetFieldText(field,std::move(*text));
#endif
    // Also drain the edit on the frame the sheet closes, even without a submission.
    if(view_.TakeNicknameChange() && nickname_!=view_.FieldText(1)){
        nickname_=view_.FieldText(1);
        if(!SaveProfile())view_.SetResult("昵称仅在本次游戏中保留，请检查存储空间。");
    }
    if(upload_.valid()&&upload_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        auto result=upload_.get();
        view_.SetUploading(false);
        view_.SetResult(fbLang::Trf(result.ok?"feedback.submitted":"feedback.failed",{result.message}));
    }
    if(auto submission=view_.TakeSubmit())Submit(std::move(*submission));
}
bool GameFeedback::TakeCaptureRequest(){
    const bool capture=view_.TakeCaptureRequest();
#ifdef __ANDROID__
    return (TakeAndroidFeedbackRequest() || capture) && !view_.IsOpen();
#elif defined(PAL4_DESKTOP_PANEL)
    return (TakeDesktopFeedbackRequest() || capture) && !view_.IsOpen();
#elif defined(PAL4_IOS)
    return (TakeAppleFeedbackRequest() || capture) && !view_.IsOpen();
#else
    return capture;
#endif
}
bool GameFeedback::IsOpen() const{return view_.IsOpen();}
void GameFeedback::Draw(int width,int height){view_.Draw(width,height);}
void GameFeedback::Open(const FeedbackSnapshot& snapshot,std::vector<std::uint8_t> rgba,int width,int height){
    LoadProfile();
    for(std::size_t i=3;i<rgba.size();i+=4)rgba[i]=255;
    pixels_=std::make_shared<const std::vector<std::uint8_t>>(std::move(rgba));
    width_=width;height_=height;
    std::ostringstream context;
    WriteFeedbackSnapshot(context,snapshot);
    context_=context.str();reportId_.clear();lastDraft_.clear();
    view_.Open(pixels_,width_,height_,Summary(snapshot),nickname_);
#ifdef __ANDROID__
    ResetAndroidFeedbackText();
    SetAndroidFeedbackVisible(true);
#endif
    if(pixels_->empty())view_.SetResult(fbLang::Tr("feedback.capture"));
}

void GameFeedback::Submit(FeedbackSubmission submission){
    if(upload_.valid()||!pixels_||pixels_->empty())return;
    std::ostringstream draft;
    draft.imbue(std::locale::classic());
    draft<<",\"nickname\":"<<portable::JsonText(submission.nickname)<<",\"comment\":"
         <<portable::JsonText(submission.comment)<<",\"markers\":[";
    bool first=true;
    for(const auto& point:submission.markers){
        if(!std::isfinite(point.x)||!std::isfinite(point.y)||
            point.x<0.f||point.x>1.f||point.y<0.f||point.y>1.f)continue;
        if(!first)draft<<',';
        first=false;
        draft<<"{\"x\":"<<point.x<<",\"y\":"<<point.y<<",\"label\":"<<portable::JsonText(point.label)<<'}';
    }
    draft<<"],\"context\":"<<context_;
    auto body=draft.str();
    try{
        if(body!=lastDraft_){reportId_=NewReportId();lastDraft_=body;}
        body="{\"schemaVersion\":1,\"reportId\":"+portable::JsonText(reportId_)+
            ",\"testerId\":"+portable::JsonText(testerId_)+body;
        upload_=std::async(std::launch::async,[pixels=pixels_,w=width_,h=height_,body=std::move(body)]() mutable {
            try{
                std::vector<std::uint8_t> png;
                if(lodepng::encode(png,*pixels,static_cast<unsigned>(w),static_cast<unsigned>(h)))
                    return FeedbackUploadResult{false,fbLang::Tr("feedback.encode")};
                body+=",\"screenshotPngBase64\":\""+EncodeBase64(png)+"\"}";
                return UploadGameFeedback(body);
            }catch(const std::exception& error){return FeedbackUploadResult{false,error.what()};}
        });
        view_.SetUploading(true);
        view_.SetResult(fbLang::Tr("feedback.uploading"));
    }catch(const std::exception&){view_.SetResult(fbLang::Tr("feedback.retry"));}
}
}
