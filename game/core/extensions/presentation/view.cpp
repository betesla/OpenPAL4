#include "core/extensions/presentation/bmp_encode.h"
#include "core/extensions/presentation/view.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace pal4::presentation {
namespace {
bool Finite(const Position& p){
    return std::all_of(p.begin(),p.end(),[](float value){return std::isfinite(value);});
}
std::vector<std::uint8_t> Bmp(const Pixels& source){
    return pal4::presentation::Bmp(source);
}
}

Canvas::Canvas(int w,int h,float lw,float lh):width_(lw),height_(lh){
    if(w<=0 || h<=0 || !std::isfinite(lw) || !std::isfinite(lh) || lw<=0.f || lh<=0.f)
        throw std::invalid_argument("invalid presentation extent");
    scale_=std::min(w/lw,h/lh);
    x_=(w-lw*scale_)*.5f;y_=(h-lh*scale_)*.5f;
}
Point Canvas::Project(Point p) const {return {x_+scale_*p.x,y_+scale_*p.y};}
std::optional<Point> Canvas::Unproject(Point p) const {
    const Point logical{(p.x-x_)/scale_,(p.y-y_)/scale_};
    if(!(logical.x>=0 && logical.y>=0 && logical.x<width_ && logical.y<height_))return {};
    return logical;
}
bool Canvas::Hit(Rect area,Point pixel,bool visible,bool interactive) const {
    const auto logical=Unproject(pixel);
    return visible && interactive && logical && logical->x>=area.left && logical->x<area.right &&
           logical->y>=area.top && logical->y<area.bottom;
}
std::vector<TurnMarker> ProjectTurns(const NativeCombatSequence& sequence,const Canvas& view,Rect lane,bool visible){
    std::vector<TurnMarker> result;
    if(!visible)return result;
    auto group=[&](const auto& entries,bool player){
        for(const auto& actor:entries){
            if(actor.state_three)continue;
            if(!actor.address || !std::isfinite(actor.progress) || std::any_of(result.begin(),result.end(),
               [&](const auto& marker){return marker.actor==actor.address;}))
                throw std::invalid_argument("invalid combat sequence snapshot");
            const auto fraction=std::clamp(actor.progress/64.f,0.f,1.f);
            const auto point=view.Project({lane.left+(lane.right-lane.left)*fraction,player?lane.bottom:lane.top});
            result.push_back({actor.address,actor.slot,player,actor.progress,point});
        }
    };
    group(sequence.players,true);
    group(sequence.monsters,false);
    return result;
}
std::optional<std::string> ResolveFont(std::span<const std::string> fonts,char32_t codepoint,
    const std::function<bool(std::string_view,char32_t)>& supports){
    if(!supports || codepoint>0x10ffff || (codepoint>=0xd800 && codepoint<=0xdfff))return {};
    for(const auto& font:fonts)if(supports(font,codepoint))return font;
    return {};
}

std::optional<Ray> ScreenRay(Point p,int w,int h,const std::array<float,16>& m){
    if(w<=0 || h<=0 || !(p.x>=0 && p.x<w && p.y>=0 && p.y<h))return {};
    const float x=2.f*p.x/w-1.f,y=2.f*p.y/h-1.f;
    Ray ray;
    for(int z=0;z<2;++z){
        auto& point=z?ray.farPoint:ray.nearPoint;
        const float k=m[3]*x+m[7]*y+m[11]*z+m[15];
        if(!std::isfinite(k) || std::abs(k)<1e-7f)return {};
        for(int i=0;i<3;++i)point[i]=(m[i]*x+m[i+4]*y+m[i+8]*z+m[i+12])/k;
        if(!Finite(point))return {};
    }
    if(ray.nearPoint==ray.farPoint)return {};
    return ray;
}
bool Navigation::Click(const std::optional<Ray>& ray,const Query& query){
    Cancel();
    if(!ray || !query)return false;
    auto path=query(*ray);
    if(path.empty() || path.size()>4096 || !std::all_of(path.begin(),path.end(),Finite))return false;
    route_=std::move(path);
    return true;
}

FrameRecorder::FrameRecorder(const std::filesystem::path& root,EncodeFrame encoder):encoder_(std::move(encoder)){
    if(!std::filesystem::is_directory(root))throw std::invalid_argument("export root is not a directory");
    for(unsigned i=1;i<=100000;++i){
        directory_=root/("take-"+std::to_string(i));
        if(std::filesystem::create_directory(directory_))return;
    }
    throw std::runtime_error("capture namespace exhausted");
}
std::filesystem::path FrameRecorder::Write(std::uint64_t frame,const Pixels& image,ImageFormat format){
    if(count_ && frame<=last_)throw std::invalid_argument("frame already recorded or stale");
    if(image.width<=0 || image.height<=0 || image.width>16384 || image.height>16384 ||
       image.rgba.size()!=static_cast<std::size_t>(image.width)*image.height*4u)
        throw std::invalid_argument("invalid RGBA frame");
    const char* suffix=format==ImageFormat::bmp?".bmp":format==ImageFormat::png?".png":".jpg";
    const auto name="frame-"+std::to_string(frame)+(image.withHud?"-final":"-scene");
    const auto target=directory_/(name+suffix),temporary=directory_/(name+".part");
    if(std::filesystem::exists(target) || std::filesystem::exists(temporary))
        throw std::runtime_error("capture already exists");
    if(format!=ImageFormat::bmp && !encoder_)throw std::runtime_error("capture codec unavailable");
    const auto bytes=format==ImageFormat::bmp?Bmp(image):encoder_(format,image);
    if(bytes.empty())throw std::runtime_error("empty encoded frame");
    try{
        std::ofstream stream(temporary,std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        stream.close();
        if(!stream)throw std::runtime_error("capture write failed");
        std::filesystem::rename(temporary,target);
    }catch(...){
        std::error_code error;
        std::filesystem::remove(temporary,error);
        throw;
    }
    ++count_;last_=frame;
    return target;
}
} // namespace pal4::presentation
