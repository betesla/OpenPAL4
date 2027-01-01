#include "ghost_client.h"
#include "ghost_session.h"
#include "content_provider.h"
#include "dev_provider.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <nlohmann/json.hpp>
#include <SDL.h>
#include <fstream>
#include <iostream>
#include <algorithm>

namespace pal4::mods {
using Json=nlohmann::json;
namespace fs=std::filesystem;
struct GhostClient::Connection {
    fs::path folder;
    std::string nonce,lock,text;
    bool visible{},focus{},startedInput{};
    std::uint64_t nextCheck{};
    std::unique_ptr<GhostSession> session;
    std::shared_ptr<portable::DrawOverlayView> overlay;
    void close(){
        if(startedInput)SDL_StopTextInput();
        text.clear();
        startedInput=focus=false;
    }
    ~Connection(){close();}
    void send(){
        const auto path=folder/"vk-chat.json";
        if(text.empty() || fs::exists(path))return;
        std::ofstream f(folder/"chat.tmp",std::ios::binary|std::ios::trunc);
        f<<Json{{"nonce",nonce},{"text",text}}.dump();f.close();
        if(f)fs::rename(folder/"chat.tmp",path);
    }
};

GhostClient::GhostClient(Rml::Context& context,const std::string& root,portable::UiReader reader) {
    // Neither the package nor its saved state can select a directory, start
    // networking or accept an invite. Only an explicit local launch can opt in.
    auto* directory=_wgetenv(L"PAL4_GHOST_SESSION");
    if(!directory || !*directory)return;
    auto next=std::make_unique<Connection>();
    next->folder=directory;
    const auto config=next->folder/"relay-config.json";
    if(!next->folder.is_absolute() || !fs::is_regular_file(config) || fs::file_size(config)>8192)return;
    const auto signedResource=GetContent("network/session");
    if(!signedResource || Json::parse(signedResource->text).value("service","")!="network.session")return;
    const auto state=Json::parse(DevRequest(R"({"op":"status"})"));
    const auto& allows=state.at("lock").at("capabilities");
    if(std::find(allows.begin(),allows.end(),"network.session")==allows.end())return;
    next->lock=signedResource->lock;
    next->nonce=Json::parse(std::ifstream(config)).at("nonce").get<std::string>();
    next->session=std::make_unique<GhostSession>(next->folder,next->nonce,true,true,[](const auto&,const auto&){});
    next->overlay=rmlui::CreateDrawOverlayView(context,root,std::move(reader),[](const auto& draw){draw();});
    live_=std::move(next);
}
GhostClient::~GhostClient()=default;

void GhostClient::Tick(portable::ChapterHost& h,bool visible) {
    if(!live_)return;
    auto& c=*live_;
    try {
        const auto now=SDL_GetTicks64();
        if(now>=c.nextCheck){
            const auto policy=GetContent("network/session");
            if(!policy || policy->lock!=c.lock || !fs::exists(c.folder/"relay-config.json")){live_.reset();return;}
            c.nextCheck=now+100;
        }
        c.visible=visible;
        if(!visible && c.focus)c.close();
        c.session->Tick(h,*c.overlay,visible);
        if(c.focus){
            auto [w,height]=c.overlay->ViewportSize();
            const float scale=height/480.f;
            c.overlay->Text("system","> "+c.text+"_",{10*scale,height-30*scale,w-10*scale,float(height)},
                            {0,0,float(w),float(height)},1,scale);
        }
    }catch(const std::exception& e){
        std::cerr<<"session closed: "<<e.what()<<'\n';
        live_.reset();
    }
}
bool GhostClient::Event(const SDL_Event& e) {
    if(!live_ || !live_->visible)return false;
    auto& c=*live_;
    if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){c.close();return false;}
    if(!c.focus){
        if(e.type!=SDL_KEYDOWN || e.key.repeat || e.key.keysym.sym!=SDLK_RETURN || !(e.key.keysym.mod&KMOD_CTRL))return false;
        c.focus=true;
        c.startedInput=!SDL_IsTextInputActive();
        if(c.startedInput)SDL_StartTextInput();
        return true;
    }
    if(e.type==SDL_TEXTINPUT){
        std::string more=e.text.text;
        if(c.text.size()+more.size()<=192)c.text+=more;
    }else if(e.type==SDL_KEYDOWN){
        if(e.key.keysym.sym==SDLK_ESCAPE)c.close();
        else if(e.key.keysym.sym==SDLK_RETURN && !e.key.repeat){
            try{c.send();}catch(const std::exception& ex){std::cerr<<"chat: "<<ex.what()<<'\n';}
            c.close();
        }else if(e.key.keysym.sym==SDLK_BACKSPACE && !c.text.empty()){
            auto i=c.text.size()-1;
            while(i && (c.text[i]&0xc0)==0x80)--i;
            c.text.resize(i);
        }
    }else return e.type==SDL_KEYUP || e.type==SDL_TEXTEDITING;
    return true;
}
void GhostClient::Draw(){
    if(!live_ || !live_->visible)return;
    auto& c=*live_;
    const auto count=c.overlay->Pending();
    if(count)c.overlay->Render();
    // Never record text, positions, secrets or remote identities for diagnostics.
    if(std::getenv("PAL4_GHOST_TRACE")){
        std::ofstream trace(c.folder/"draw.jsonl",std::ios::app);
        trace<<Json{{"count",count},{"ticks",SDL_GetTicks64()}}.dump()<<'\n';
    }
}
}
