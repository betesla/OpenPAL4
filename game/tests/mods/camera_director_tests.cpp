#include "core/mods/camera_director.h"
#include "core/mods/camera_input.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace pal4::mods;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){try{
 const auto source=R"({"schema":1,"presets":[{"name":"wide","shot":[0,4,34,80,27,0,0]},{"name":"close","shot":[30,3,60,20,18,0,0]}],"tracks":[[{"seconds":2,"from":[0,4,34,80,27,0,0],"to":[90,4,34,40,27,0,0]}]]})";
 check(CameraPinchZoom(.2f,.3f)>0 && CameraPinchZoom(.3f,.2f)<0 && CameraPinchZoom(0,.3f)==0,"pinch direction/guard");
 auto doc=nlohmann::json::parse(source);doc["help"]="drag or pinch";doc["helpSetting"]="hint";
 auto timed=CameraDirector::Parse(doc.dump());
 check(!timed.showHelp(0) && timed.helpSetting=="hint","hint without active camera");
 timed.open();check(timed.showHelp(6999) && !timed.showHelp(7000),"hint lifetime");
 doc["helpSeconds"]=0;timed=CameraDirector::Parse(doc.dump());timed.open();
 check(timed.showHelp(60000),"permanent hint hidden");timed.close();check(!timed.showHelp(0),"hint after closing");
 for(const int value:{-1,31}){
  doc["helpSeconds"]=value;bool rejected=false;
  try{(void)CameraDirector::Parse(doc.dump());}catch(const std::invalid_argument&){rejected=true;}
  check(rejected,"invalid help duration");
 }
 auto c=CameraDirector::Parse(source);check(!c.active,"camera must default off");c.open();c.select(1);for(int i=0;i<20;i++)c.tick(.1f);check(std::abs(c.frame.height-60)<.001,"preset blend");
 c.mark(false);c.adjust(1,0,0,0,0,0,0,.5f);c.mark(true);check(c.play(),"two markers");for(int i=0;i<20;i++)c.tick(.1f);const auto before=c.frame.orbit;c.paused=true;c.tick(.1f);check(c.frame.orbit==before,"pause changed camera");
 c.paused=false;c.cycle();for(int i=0;i<20;i++)c.tick(.1f);check(std::isfinite(c.frame.orbit),"track value");c.close();check(!c.active,"close");
 bool bad=false;try{(void)CameraDirector::Parse(R"({"schema":1,"presets":[],"tracks":[]})");}catch(const std::exception&){bad=true;}check(bad,"empty preset accepted");
 auto z=CameraInput::Parse(R"({"schema":1,"drag":"right","wheelFactor":1.1,"zoomMin":0.1,"zoomMax":2.5,"unlimitedSetting":"unlimited_zoom","reset":"middle"})",false);
 check(z.Next(100,1,false,1000)==100,"zoom starts smoothly");float d=z.Next(100,0,false,1180);check(d<100 && d>90,"zoom ease");d=z.Next(d,0,false,1360);check(std::abs(d-100.f/1.1f)<.01,"zoom target");check(z.Next(d,0,true,1400)==100,"middle reset");
 // Consecutive wheel/touch deltas can arrive while an ease is active.
 d=z.Next(100,1,false,1500);
 d=z.Next(d,1,false,1620);
 check(d<100 && d>90,"second delta advanced the earlier ease");
 d=z.Next(d,0,false,1980);
 check(std::abs(d-100.f/1.21f)<.01 && z.Next(d,0,true,1990)==100,"wheel burst lost initial distance");
 check(z.Next(150,0,true,2090)==150,"a new scene distance must replace the old baseline");
 std::cout<<"camera policy tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
