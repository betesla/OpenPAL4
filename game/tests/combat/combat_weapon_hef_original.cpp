#include "core/combat/combat_weapon_hef.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
const pal4::BinaryXmlNode* Find(const pal4::BinaryXmlNode& n){if(n.FindAttribute("Hook_Tag"))return &n;for(const auto& c:n.children)if(auto* p=Find(c))return p;return nullptr;}
}
int main(int argc,char** argv)try{
 Check(argc==2,"expected original gamedata directory");
 std::ifstream f(ResolveOriginalPath(std::filesystem::path(argv[1])/"effect.cpk"),std::ios::binary);Check(bool(f),"effect archive missing");PackageReader package(f);
 const auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};
 auto bytes=read("script\\DG-04.hef");Check(bool(bytes),"DG-04 HEF missing");pal4::BinaryXmlConfig xml;Check(xml.Parse(*bytes),"DG-04 HEF parse failed");auto* config=Find(xml.Root());Check(config,"DG-04 hook configuration missing");
 EffectTextures textures(read);CombatWeaponHef hef(*bytes,textures,false);
 CombatWeaponHef::Pair pair{{{0,0,0},{0,10,0}}};hef.Advance(.01,pair);Check(hef.Mesh().vertices.empty(),"single sample rendered a strip");
 pair[0][0]=5;pair[1][0]=5;hef.Advance(.01,pair);auto mesh=hef.Mesh();Check(mesh.vertices.size()==6 && mesh.draws.size()==1 && !mesh.textures.empty(),"DG-04 moving hooks did not render");
 Check(hef.RenderState().destination==EffectBlendFactor::one,"DG-04 blend differs");hef.Advance(1.0,pair);Check(hef.Mesh().vertices.empty(),"DG-04 old samples did not expire");hef.Close();Check(!hef.Active()&&hef.Mesh().vertices.empty()&&textures.Size()==0,"DG-04 context retirement failed");
 std::cout<<"DG-04 HEF resource and moving-hook strip contract passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
