#pragma once
// General signed camera composition; no package identities or platform APIs.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace pal4::mods {
struct CameraShot {float orbit{},elevation{},height{},span{},fov{},pan{},roll{};};
inline float CameraPinchZoom(float previous,float current){
 if(!std::isfinite(previous)||!std::isfinite(current)||previous<=.01f||current<=.01f)return 0.f;
 return std::clamp(std::log(current/previous),-.25f,.25f);
}
inline float CameraEase(float u){u=std::clamp(u,0.f,1.f);return u*u*u*(10.f+u*(-15.f+6.f*u));}
inline float CameraAngle(float a){return a-360.f*std::floor((a+180.f)/360.f);}
inline CameraShot CameraMix(const CameraShot&a,const CameraShot&b,float u){
 auto m=[&](float x,float y){return std::lerp(x,y,u);};
 return {a.orbit+CameraAngle(b.orbit-a.orbit)*u,m(a.elevation,b.elevation),m(a.height,b.height),
 a.span*std::pow(b.span/a.span,u),m(a.fov,b.fov),m(a.pan,b.pan),m(a.roll,b.roll)};
}
class CameraDirector {
public:
 struct Preset {std::string name;CameraShot shot;};
 struct Beat {float seconds{};CameraShot from,to;};
 std::vector<Preset> presets;std::vector<std::vector<Beat>> tracks;
 std::string help,helpSetting;
 unsigned helpSeconds{7};
 bool showHelp(unsigned elapsedMs)const noexcept{
  return active && !help.empty() && (!helpSeconds || elapsedMs<helpSeconds*1000u);
 }
 CameraShot frame{};float speed{1};bool active{},paused{};int selected{};std::string speedSetting,obstaclesSetting;
private:
 CameraShot start_{},a_{},b_{};bool hasA_{},hasB_{};float time_{},blend_{},duration_{};int mode_{-1};
 static float num(const nlohmann::json& j,float lo,float hi){if(!j.is_number())throw std::invalid_argument("camera value type");float x=j.get<float>();if(!std::isfinite(x)||x<lo||x>hi)throw std::invalid_argument("camera value range");return x;}
 static CameraShot shot(const nlohmann::json& a){if(!a.is_array()||a.size()!=7)throw std::invalid_argument("camera shot");return {num(a[0],-3600,3600),num(a[1],-85,85),num(a[2],-50,250),num(a[3],4,300),num(a[4],7,120),num(a[5],-100,100),num(a[6],-45,45)};}
 void move(int mode,float seconds){start_=frame;mode_=mode;time_=blend_=0;duration_=seconds;paused=false;}
 CameraShot sample(int track,float time)const {const auto& b=tracks.at(track);float length=0;for(const auto& q:b)length+=q.seconds;time=std::fmod(time,length);for(const auto& q:b){if(time<q.seconds){float u=time/q.seconds;return CameraMix(q.from,q.to,.32f*u+.68f*CameraEase(u));}time-=q.seconds;}return b.front().from;}
public:
 static CameraDirector Parse(std::string_view text){
  if(text.size()>262144)throw std::invalid_argument("camera director too large");auto j=nlohmann::json::parse(text);
  if(!j.is_object()||j.value("schema",0)!=1)throw std::invalid_argument("camera director schema");CameraDirector d;
  auto& p=j.at("presets");auto& t=j.at("tracks");if(!p.is_array()||p.empty()||p.size()>32||!t.is_array()||t.size()>16)throw std::invalid_argument("camera director limits");
  for(auto& x:p){auto name=x.at("name").get<std::string>();if(name.empty()||name.size()>64)throw std::invalid_argument("camera preset name");d.presets.push_back({name,shot(x.at("shot"))});}
  for(auto& x:t){if(!x.is_array()||x.empty()||x.size()>128)throw std::invalid_argument("camera track");std::vector<Beat> v;for(auto& b:x)v.push_back({num(b.at("seconds"),.05f,120.f),shot(b.at("from")),shot(b.at("to"))});d.tracks.push_back(std::move(v));}
  d.speed=j.contains("speed")?num(j.at("speed"),.25,2):1;
  d.speedSetting=j.value("speedSetting",std::string{});d.obstaclesSetting=j.value("obstaclesSetting",std::string{});
  d.help=j.value("help",std::string{});
  d.helpSetting=j.value("helpSetting",std::string{});
  if((d.help.empty() && !d.helpSetting.empty()) || d.help.size()>256 ||
     d.help.find_first_of("\r\n\0",0,3)!=d.help.npos)throw std::invalid_argument("camera help must be a single line");
  if(j.contains("helpSeconds")){
   const auto& v=j.at("helpSeconds");
   if(!v.is_number_integer() || v<0 || v>30)throw std::invalid_argument("camera help duration outside 0..30");
   d.helpSeconds=v.get<unsigned>();
  }
  for(const auto& key:{d.speedSetting,d.obstaclesSetting,d.helpSetting})if(key.size()>64 || key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=key.npos)throw std::invalid_argument("camera setting name");
  d.frame=d.presets.front().shot;return d;
 }
 void open(){active=true;paused=false;hasA_=hasB_=false;selected=0;frame=presets.front().shot;mode_=-1;}
 void close(){active=false;paused=false;hasA_=hasB_=false;mode_=-1;}
 void select(int i){if(i<0||i>=int(presets.size()))return;selected=i;move(-1,.68f+std::abs(CameraAngle(frame.orbit-presets[i].shot.orbit))*.005f);}
 void cycle(){if(tracks.empty())return;move(mode_>=0?(mode_+1)%int(tracks.size()):0,1.15f);}
 void mirror(){move(-2,0);frame.orbit=-frame.orbit;frame.pan=-frame.pan;frame.roll=-frame.roll;}
 void mark(bool end){if(end){b_=frame;hasB_=true;}else{a_=frame;hasA_=true;}move(-2,0);}
 bool play(){if(!hasA_||!hasB_)return false;move(-3,1);return true;}
 void adjust(float orbit,float lift,float pan,float tilt,float zoom,float lens,float roll,float dt){
  move(-2,0);frame.orbit=CameraAngle(frame.orbit+orbit*68*dt);frame.elevation=std::clamp(frame.elevation+tilt*38*dt,-23.f,65.f);
  const float step=std::clamp(frame.span*.54f,5.f,32.f)*dt;frame.height=std::clamp(frame.height+lift*step,2.5f,78.f);
  frame.pan=std::clamp(frame.pan+pan*step,-36.f,36.f);frame.span=std::clamp(frame.span*std::exp(-zoom*dt),6.f,160.f);
  frame.fov=std::clamp(frame.fov+lens*19*dt,7.f,50.f);frame.roll=std::clamp(frame.roll+roll*18*dt,-25.f,25.f);
 }
 void tick(float dt){if(!active||paused)return;dt=std::clamp(dt,0.f,.1f);if(blend_<duration_){blend_=std::min(duration_,blend_+dt);auto target=mode_==-1?presets[selected].shot:mode_==-3?a_:sample(mode_,0);frame=CameraMix(start_,target,CameraEase(blend_/duration_));return;}
  if(mode_==-1||mode_==-2)return;time_+=dt*speed;if(mode_==-3){float u=std::fmod(time_,12.f)/6.f;frame=CameraMix(a_,b_,CameraEase(u<=1?u:2-u));}else frame=sample(mode_,time_);
 }
};
}
