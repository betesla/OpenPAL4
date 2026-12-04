#include "core/scene/machine_camera_runtime.h"
#include <stdexcept>
#include <string>
using namespace pal4::portable;
int main(){std::string calls;bool playing=true;unsigned control=7,mode=9;MachineCameraRuntime camera({
 [&](std::string_view name){if(name!="view_flat01")throw std::logic_error("filename");calls+='L';return true;},[&]{return playing;},[&]{return control;},[&]{return mode;},
 [&](auto v){control=v;calls+='C';},[&](auto v){mode=v;calls+='M';},[&]{calls+='A';}});
 if(!camera.Start("view_flat01",false)||control||mode||calls!="LCM"||camera.Update())throw std::logic_error("camera start");playing=false;if(!camera.Update()||control!=7||mode!=9||calls!="LCMCM")throw std::logic_error("camera completion");camera.Seek();if(calls!="LCMCMA")throw std::logic_error("camera seek");}
