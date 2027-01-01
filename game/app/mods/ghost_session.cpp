#include "ghost_session.h"
#include "core/session/game_session.h"
#include "ui/game/draw_overlay_view.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>
#include <system_error>

namespace pal4::mods {
using Json=nlohmann::json;
using Clock=std::chrono::steady_clock;
struct GhostSession::State {
    std::filesystem::path dir;
    std::string nonce, map;
    GhostPresent present;
    Clock::time_point written{},received{};
    std::uint64_t sequence{},last{};
    std::vector<GhostView> ghosts;
    std::vector<GhostChat> chat;
    Clock::time_point chatTime{};
    bool enabled{};
};
GhostSession::GhostSession(std::filesystem::path dir,std::string nonce,bool grant,bool enabled,GhostPresent show):state_(std::make_unique<State>()) {
    auto& s=*state_;s.present=std::move(show);
    if(!grant || !enabled)return;
    if(!std::filesystem::is_directory(dir) || nonce.size()<16 || nonce.size()>128 || !s.present)
        throw std::invalid_argument("invalid private ghost session");
    s.dir=std::move(dir);s.nonce=std::move(nonce);s.enabled=true;
}
GhostSession::~GhostSession(){Close();}
void GhostSession::Close(){if(!state_ || !state_->enabled)return;auto& s=*state_;s.enabled=false;s.ghosts.clear();s.chat.clear();try{s.present({},{});}catch(...){} }
void GhostSession::Tick(const GhostLocal& local){
    auto& s=*state_;if(!s.enabled)return;const auto now=Clock::now();
    try {
        if(local.phase!="world" || local.map!=s.map) {s.ghosts.clear();s.chat.clear();s.map=local.phase=="world"?local.map:"";s.present({},{});}
        if(now-s.written>=std::chrono::milliseconds(150)) {
            Json view={{"phase",local.phase}};
            if(local.phase=="world")view={{"phase","world"},{"map",local.map},{"x",local.position[0]},{"y",local.position[1]},{"z",local.position[2]},{"yaw",local.yaw}};
            Json out={{"nonce",s.nonce},{"sequence",++s.sequence},{"view",view}};
            const auto tmp=s.dir/"vk-state.tmp";{std::ofstream f(tmp,std::ios::binary|std::ios::trunc);if(!f)throw std::runtime_error("state write");f<<out.dump();if(!f)throw std::runtime_error("state write");}
            // rename replacement differs on Windows; the reader tolerates a missing file.
            std::error_code ec;std::filesystem::remove(s.dir/"vk-state.json",ec);std::filesystem::rename(tmp,s.dir/"vk-state.json");s.written=now;
        }
        const auto path=s.dir/"vk-frame.json";
        if(std::filesystem::exists(path) && std::filesystem::file_size(path)<=16384) {
            std::ifstream f(path,std::ios::binary);Json in=Json::parse(f);
            const auto seq=in.at("sequence").get<std::uint64_t>();
            if(in.at("nonce")==s.nonce && seq>s.last) {
                s.last=seq;s.received=now;std::vector<GhostView> ghosts;std::vector<GhostChat> chat;
                std::map<std::string,std::string> names;
                for(const auto& m:in.at("members"))if(m.at("online")==true)names[m.at("id").get<std::string>()]=m.at("name").get<std::string>();
                if(in.value("connected",false) && local.phase=="world")for(const auto& g:in.at("ghosts")) {
                    if(g.at("map")!=local.map || g.at("phase")!="world")continue;
                    auto id=g.at("id").get<std::string>();if(!names.contains(id))continue;
                    GhostView item{names.at(id),{g.at("x").get<float>(),g.at("y").get<float>(),g.at("z").get<float>()},g.at("yaw").get<float>()};
                    if(!std::isfinite(item.yaw)||!std::isfinite(item.position[0])||!std::isfinite(item.position[1])||!std::isfinite(item.position[2]))continue;
                    ghosts.push_back(std::move(item));if(ghosts.size()==7)break;
                }
                if(in.value("connected",false))for(const auto& m:in.at("chat")) {auto id=m.at("id").get<std::string>();if(names.contains(id))chat.push_back({names.at(id),m.at("text").get<std::string>()});if(chat.size()==12)break;}
                s.ghosts=std::move(ghosts);if(!in.value("connected",false))s.chat.clear();if(!chat.empty()){s.chat=chat;s.chatTime=now;}s.present(s.ghosts,chat);
            }
        }
        if(s.received.time_since_epoch().count() && now-s.received>std::chrono::seconds(2) && (!s.ghosts.empty() || !s.chat.empty())){s.ghosts.clear();s.chat.clear();s.present({},{});}
    } catch(...) {s.ghosts.clear();s.chat.clear();s.present({},{});}
}
void GhostSession::Tick(portable::ChapterHost& h,portable::DrawOverlayView& overlay,bool worldVisible) {
    GhostLocal local;
    if(worldVisible && h.arena && h.players.Prepared() && h.game_camera && h.width>0 && h.height>0) {
        const auto& p=h.players.Slots().at(h.players.Leader());
        local.phase="world";local.map=h.arena->description.world+"_"+h.arena->description.scene;
        local.position=p.position;local.yaw=p.rotation[1];
    }
    Tick(local);overlay.Clear();
    auto& s=*state_;if(!s.enabled || local.phase!="world")return;
    const auto c=h.game_camera->RenderPose(float(h.width)/h.height,0,portable::GameCameraFit::preserve_vertical_widescreen);
    const auto dims=overlay.ViewportSize();if(!dims[0]||!dims[1])return;
    const float w=float(dims[0]),height=float(dims[1]);
    const portable::OverlayRectangle clip{0,0,w,height};
    const auto dot=[](const auto& a,const auto& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const float scale=height/480.f;
    for(const auto& ghost:s.ghosts){
        const std::array<float,3> v{ghost.position[0]-c.eye[0],ghost.position[1]+62.f-c.eye[1],ghost.position[2]-c.eye[2]};
        const float z=dot(v,c.at);if(z<=c.nearPlane || z>=c.farPlane || c.viewWindow[0]<=0 || c.viewWindow[1]<=0)continue;
        const float divisor=c.projection==portable::RenderProjection::perspective?z:1.f;
        const float x=w*(.5f+.5f*dot(v,c.right)/(divisor*c.viewWindow[0]));
        const float y=height*(.5f-.5f*dot(v,c.up)/(divisor*c.viewWindow[1]));
        if(x<0||x>=w||y<0||y>=height)continue;
        const auto text=std::string("◇ ")+ghost.name;
        const float width=overlay.MeasureText("systemBold",text,scale);
        overlay.Text("systemBold",text,{x-width*.5f,y-28*scale,x+width*.5f,y},clip,.8f,scale);
    }
    if(Clock::now()-s.chatTime<std::chrono::seconds(8)) {
        float y=height-150*scale;
        for(const auto& item:s.chat){const auto text=item.name+": "+item.text;
            overlay.Text("system",text,{168*scale,y,w-12*scale,y+22*scale},clip,1.f,scale);y+=22*scale;if(y>height-30*scale)break;}
    }
}

}
