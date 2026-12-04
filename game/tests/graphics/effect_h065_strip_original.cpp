#include "core/effects/effect_playback.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_strip.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
struct Random final:ParticleRandom{std::mt19937 e;unsigned Time()override{return 1234;}void Seed(unsigned n)override{e.seed(n);}int Next15()override{return int(e()&32767);}};
int main(int argc,char** argv)try{
 if(argc!=2)throw std::invalid_argument("usage: effect-h065-strip ORIGINAL-gamedata");std::ifstream file(ResolveOriginalPath(std::filesystem::path(argv[1])/"effect.cpk"),std::ios::binary);if(!file)throw std::runtime_error("missing effect.cpk");PackageReader package(file);
 const EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};EffectDocuments docs(read);EffectTextures textures(read);Random random;ParticleCounts pc;EffectObjectCounts cc;EffectPlayback playback([&](auto name){return ReadEffectPlan(*docs.Load(name));},textures,random,pc,cc);
 RenderCamera camera;camera.eye={0,50,-250};camera.right={1,0,0};camera.up={0,1,0};camera.at={0,0,1};camera.nearPlane=1;camera.farPlane=10000;playback.SetSceneCamera(camera);
 const auto issue=playback.SupportIssue("H_065");if(!issue.empty())throw std::runtime_error("H_065 preflight: "+issue);auto handle=playback.CreateAt("H_065",{0,1,1},1,false);
 std::array<int,3> first{-1,-1,-1};std::array<float,3> sign{};std::array<std::array<float,16>,3> initial{};std::array<std::string,3> last{};bool initialized=false;
 for(int frame=0;frame<150;++frame){playback.Advance(.02f);const auto* root=playback.Dialog(handle);if(!root)break;const auto& seq=root->Sequence();const EffectSequence* nested=nullptr;
  for(std::size_t i=0;i<seq.ObjectCount();++i)if(auto* o=seq.Nested(i);o&&o->Child()){const auto& child=o->Child()->Sequence();if(child.ObjectCount()==3 && child.Strip(0)&&child.Strip(1)&&child.Strip(2))nested=&child;}
  if(!nested)continue;if(!initialized){for(int i=0;i<3;++i)initial[i]=nested->Strip(i)->Transform();initialized=true;continue;}
  for(int i=0;i<3;++i){const auto* strip=nested->Strip(i);std::ostringstream report;report<<"frame="<<frame<<" visible="<<strip->Visible()<<" vertices="<<strip->Mesh().vertices.size()<<' ';strip->WriteReport(report);last[i]=report.str();if(!strip->Visible()||strip->Mesh().vertices.empty())continue;const auto& m=strip->Transform();
   // Straight Strip's original RefreshPosition rebuilds the plane's frame;
   // the revolution changes its orbital position rather than retained yaw.
   const float dx=m[12]-initial[i][12],dz=m[14]-initial[i][14];
   const float cross=initial[i][12]*m[14]-initial[i][14]*m[12];
   if(first[i]<0&&std::hypot(dx,dz)>0.001f){first[i]=frame;sign[i]=cross;}}
 }
 if(!initialized||first[0]<0||first[1]<0||first[2]<0||!(first[0]<first[1]&&first[1]<first[2])||!(sign[0]*sign[1]<0&&sign[0]*sign[2]>0)){std::cerr<<"initialized="<<initialized<<" first="<<first[0]<<','<<first[1]<<','<<first[2]<<" cross="<<sign[0]<<','<<sign[1]<<','<<sign[2]<<'\n';for(int i=0;i<3;++i)std::cerr<<"strip["<<i<<"]="<<last[i]<<'\n';throw std::logic_error("H_065 visible strips timing/direction mismatch");}
 playback.Clear();std::cout<<"H_065 original visible Strip revolution order and opposite direction passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
