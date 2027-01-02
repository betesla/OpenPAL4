#pragma once
#include "core/exploration_zoom.h"
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>
namespace pal4::mods {
// Smooth, log-space camera-distance lease. The native camera remains the owner
// of collision, target, position and rendering; reset is opt-in per resource.
struct CameraInput : ExplorationZoom {
 std::string setting;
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
};
}
