#include "app/mods/wardrobe_panel.h"
#include "core/mods/paths.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace pal4::mods::wardrobe {
namespace {
using Json=nlohmann::json;
struct Rect {float x,y,w,h;};
constexpr std::array<Rect,8> buttons{{{32,448,115,52},{156,448,115,52},{280,448,115,52},{404,448,115,52},{528,448,115,52},{652,448,115,52},{249,516,144,58},{407,516,144,58}}};
constexpr std::array<const char*,8> labels{{"上一个","下一个","试穿","保存","恢复","关闭","叠穿","卸件"}};
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool lowerHex(const std::string& s,std::size_t n){return s.size()==n && s.find_first_not_of("0123456789abcdef")==s.npos;}
Json read(const std::filesystem::path& path,std::uintmax_t limit){
    const auto status=std::filesystem::symlink_status(path);
    require(std::filesystem::is_regular_file(status),"衣柜快照不是普通文件");
    const auto size=std::filesystem::file_size(path);require(size>0 && size<=limit,"衣柜快照长度无效");
    std::ifstream in(path,std::ios::binary);require(bool(in),"无法读取衣柜快照");
    std::string data(static_cast<std::size_t>(size),'\0');
    require(bool(in.read(data.data(),static_cast<std::streamsize>(size))),"衣柜快照读取中断");
    require(in.peek()==std::char_traits<char>::eof(),"衣柜快照读取期间发生变化");
    return Json::parse(data);
}
void directory(const std::filesystem::path& p){require(std::filesystem::is_directory(std::filesystem::symlink_status(p)),"衣柜目录无效");}
int hit(float x,float y,float w,float h){
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0)return -1;
    const float scale=std::min(w/800.f,h/600.f),ox=(w-800*scale)/2,oy=(h-600*scale)/2;
    x=(x-ox)/scale;y=(y-oy)/scale;
    for(std::size_t i=0;i<buttons.size();++i){const auto& b=buttons[i];if(x>=b.x && y>=b.y && x<b.x+b.w && y<b.y+b.h)return static_cast<int>(i);}
    return -1;
}
}
bool Panel::Load(const std::filesystem::path& runtime) noexcept {
 try {
    const auto base=runtime/"wardrobe",revisions=base/"candidate-revisions";
    directory(runtime);
    // Enabling the panel does not authorize an outfit. An unpublished
    // catalog is a normal empty state, not a broken grant or a write request.
    const auto missing=[](const auto& path){return std::filesystem::symlink_status(path).type()==std::filesystem::file_type::not_found;};
    const bool absent=missing(base);
    if(!absent)directory(base);
    if(absent || missing(base/"candidates.json")){
        candidates_.clear();revision_.clear();index_=0;CancelPointer();error_.clear();return true;
    }
    directory(revisions);
    const auto marker=read(base/"candidates.json",8192);
    require(marker.is_object() && marker.value("schema",0)==1 && marker.contains("revision") && marker.at("revision").is_string(),"衣柜版本无效");
    const auto revision=marker.at("revision").get<std::string>();require(lowerHex(revision,32),"衣柜版本标识无效");
    const auto root=revisions/revision;directory(root);
    const auto catalog=read(root/"catalog.json",1024*1024);
    require(catalog.is_object() && catalog.value("schema",0)==1 && catalog.contains("candidates") && catalog.at("candidates").is_array() && catalog.at("candidates").size()<=256,"衣柜候选无效");
    std::vector<PanelCandidate> next;std::set<std::pair<std::string,std::string>> identities;
    for(const auto& row:catalog.at("candidates")){
        require(row.is_object(),"衣柜候选无效");PanelCandidate item;
        item.package=row.at("package").get<std::string>();item.actor=row.at("actor").get<std::string>();
        item.digest=row.at("digest").get<std::string>();item.signer=row.at("signer").get<std::string>();
        require(portable_path(item.package) && item.package.find('/')==std::string::npos &&
                portable_path(item.actor) && item.actor.find('/')==std::string::npos && fold(item.actor)==item.actor &&
                lowerHex(item.digest,64) && lowerHex(item.signer,64) && identities.emplace(item.package,item.actor).second,"衣柜身份无效");
        const auto& keys=row.at("keys");require(keys.is_array()&&!keys.empty()&&keys.size()<=256,"衣柜资源无效");
        std::set<std::string> unique;const auto prefix="actors/palactor/"+item.actor+"/";
        for(const auto& value:keys){const auto key=value.get<std::string>();
            require(portable_path(key)&&fold(key)==key&&key.starts_with(prefix)&&key.find('/',prefix.size())==key.npos&&
                    (key==prefix+item.actor+".dff" || key.ends_with(".png") || key.ends_with(".dds"))&&unique.insert(key).second,"衣柜资源越界");
            item.keys.push_back(key);
        }
        next.push_back(std::move(item));
    }
    require(read(base/"candidates.json",8192)==marker,"衣柜候选在读取时发生变化");
    candidates_=std::move(next);revision_=revision;index_=0;CancelPointer();error_.clear();return true;
 }catch(const std::exception& e){error_=e.what();CancelPointer();return false;}
 catch(...){error_="衣柜读取失败";CancelPointer();return false;}
}
void Panel::Open() noexcept {visible_=true;CancelPointer();}
void Panel::Close() noexcept {visible_=false;CancelPointer();}
void Panel::CancelPointer() noexcept {pressed_=false;button_=-1;}
const PanelCandidate* Panel::Current() const noexcept {return candidates_.empty()?nullptr:&candidates_[index_];}
void Panel::Draw(portable::DrawOverlayView& view) const {
 if(!visible_)return;
 const auto size=view.ViewportSize();const float width=float(size[0]),height=float(size[1]);
 if(width<=0||height<=0)return;const float scale=std::min(width/800.f,height/600.f),ox=(width-800*scale)/2,oy=(height-600*scale)/2;
 auto text=[&](float x,float y,float w,float h,const std::string& value,float factor=1.f){
  portable::OverlayRectangle r{ox+x*scale,oy+y*scale,ox+(x+w)*scale,oy+(y+h)*scale};
  view.Text("system",value,r,r,1.f,scale*factor);
 };
 view.Clear();text(64,70,660,48,"衣柜",1.4f);
 if(const auto* item=Current()){
  text(64,145,670,45,"角色："+item->actor);
  text(64,200,670,45,"作品："+item->package);
  text(64,255,670,45,"候选 "+std::to_string(index_+1)+" / "+std::to_string(candidates_.size()));
  text(64,310,670,55,"试穿替换整套，叠穿替换同槽，卸件移除所选款。");
 }else text(64,180,670,65,"没有已授权候选，请先在管理器授权。");
 if(!error_.empty())text(64,380,670,50,"读取失败："+error_);
 for(std::size_t i=0;i<buttons.size();++i){auto b=buttons[i];text(b.x,b.y,b.w,b.h,labels[i]);}
 if(view.Pending())view.Render();
}
bool Panel::Pointer(std::uint64_t id,float x,float y,float width,float height,bool down,bool up,PanelEvent& result) {
 result={};if(!visible_)return false;
 const int target=hit(x,y,width,height);
 if(down && !pressed_){pressed_=true;pointer_=id;button_=target;}
 if(up && pressed_ && pointer_==id){
    const int selected=button_;CancelPointer();if(selected!=target || selected<0)return true;
    if(selected==0 && !candidates_.empty())index_=(index_+candidates_.size()-1)%candidates_.size();
    else if(selected==1 && !candidates_.empty())index_=(index_+1)%candidates_.size();
    else if((selected==2 || selected==6 || selected==7) && Current()){
        result.action=selected==2?PanelAction::try_on:selected==6?PanelAction::layer:PanelAction::remove_part;result.revision=revision_;result.candidate=*Current();}
    else if(selected==3){result.action=PanelAction::save;result.revision=revision_;}
    else if(selected==4){result.action=PanelAction::restore;result.revision=revision_;}
    else if(selected==5){result.action=PanelAction::close;Close();}
 }
 return true;
}
}
