#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>
namespace pal4::mods {
// Smooth, log-space camera-distance lease. The native camera remains the owner
// of collision, target, position and rendering; reset is opt-in per resource.
struct CameraInput {
 float baseline{},applied{},target{},start{},factor{1.1f},minimum{.1f},maximum{2.5f};std::string setting;std::uint32_t started{};bool valid{},unlimited{};
 static CameraInput Parse(std::string_view text,bool unlimited){
  if(text.size()>4096)throw std::invalid_argument("camera input resource too large");auto j=nlohmann::json::parse(text);
  if(j.value("schema",0)!=1||j.value("drag",std::string{})!="right"||j.value("reset",std::string{})!="middle")
   throw std::invalid_argument("unsupported camera input profile");CameraInput x;x.unlimited=unlimited;
  x.factor=j.at("wheelFactor").get<float>();x.minimum=j.at("zoomMin").get<float>();x.maximum=j.at("zoomMax").get<float>();
  x.setting=j.at("unlimitedSetting").get<std::string>();
  if(!std::isfinite(x.factor)||x.factor<=1||x.factor>2||!std::isfinite(x.minimum)||x.minimum<.01f||x.minimum>1||
     !std::isfinite(x.maximum)||x.maximum<1||x.maximum>10||x.setting.empty()||x.setting.size()>64||
     x.setting.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=x.setting.npos)
    throw std::invalid_argument("invalid camera input parameters");return x;
 }
 float Next(float current,float ticks,bool reset,std::uint32_t now){
  if(!(current>0)||!std::isfinite(current))throw std::invalid_argument("invalid camera distance");
  if(!valid || std::abs(current-applied)>std::max(.01f,applied*.0001f)){baseline=applied=target=current;valid=true;}
  Advance(now);if(reset){target=applied=baseline;return applied;}
  if(ticks){const double upper=unlimited?std::sqrt(std::numeric_limits<float>::max())/4.:double(baseline)*maximum;
   if(upper<double(baseline)*minimum)throw std::overflow_error("camera distance outside zoom range");
   const bool reverse=ticks>0?target>applied:target<applied;const double from=reverse?applied:target;
   const float next=float(std::clamp(from*std::pow(double(factor),-std::clamp<double>(ticks,-32,32)),double(baseline)*minimum,upper));
   if(next!=target){start=applied;started=now;target=next;}}
  return applied;
 }
 void Advance(std::uint32_t now){if(applied==target)return;const auto elapsed=now-started;if(elapsed>=360){applied=target;return;}if(!elapsed)return;
  const double remaining=1.-double(elapsed)/360.;applied=float(target*std::pow(double(start)/target,remaining*remaining));}
};
}
