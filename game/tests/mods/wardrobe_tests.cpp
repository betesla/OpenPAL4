#include "core/mods/wardrobe.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::mods;
static void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
int main(){
 try{
  Library lib; auto& p=lib["demo.outfit"];p.verified_signer="trusted-key";
  const std::string digest(64,'a'), key="actors/palactor/107/107.dff";
  p.manifest={{"id","demo.outfit"},{"digest",digest},{"resources",{{key,"content/model.p4z"},{"script/main.js","content/main.js"}}}};
  p.files={{"content/model.p4z","model-bytes"},{"content/main.js","code"}};
  wardrobe::Grant g{"demo.outfit",digest,"trusted-key",{key,"script/main.js"}};
  require(wardrobe::read(lib,g,key)=="model-bytes","signed resource");
  auto selected=wardrobe::selection(g,"107","body",key);
  require(selected.at("digest")==digest,"selection identity");
  require(wardrobe::restore(lib,{g},selected)=="model-bytes","restore authorized");
  try{(void)wardrobe::restore(lib,{},selected);throw std::runtime_error("saved grant trusted");}catch(const ModError&){}
  try{(void)wardrobe::read(lib,g,"script/main.js");throw std::runtime_error("code exposed");}catch(const ModError&){}
  auto wrong=g;wrong.digest=std::string(64,'b');
  try{(void)wardrobe::read(lib,wrong,key);throw std::runtime_error("changed package accepted");}catch(const ModError&){}
  wrong=g;wrong.keys.clear();
  try{(void)wardrobe::read(lib,wrong,key);throw std::runtime_error("missing consent accepted");}catch(const ModError&){}
  p.verified_signer="other-key";
  try{(void)wardrobe::read(lib,g,key);throw std::runtime_error("changed signer accepted");}catch(const ModError&){}
  std::cout<<"PASS wardrobe grant identity and content-only\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
