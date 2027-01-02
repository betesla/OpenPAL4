#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
namespace pal4 {
// Keep the requested distance independent of collision corrections.
struct ExplorationZoom {
 float baseline{},applied{},target{},start{},factor{1.1f},minimum{.1f},maximum{2.5f};std::uint32_t started{};bool valid{},unlimited{};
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
