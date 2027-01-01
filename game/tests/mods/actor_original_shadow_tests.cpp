#include "core/base/data_sha256.h"
#include "app/mods/wardrobe_session.h"
#include "../../core/extensions/actors/actor_assets.h"
#include <stdexcept>
#include <iostream>
using namespace pal4::mods;
static void check(bool ok){if(!ok)throw std::runtime_error("original actor contract");}
int main(){try{
 check(wardrobe::modelKey("P_NpC-01")=="p_npc-01" && wardrobe::modelKey("103")=="103");
 for(const auto& invalid:std::vector<std::string>{"","/","../aaa","a\\b","a.b","a b",std::string(65,'A'),std::string("a\0b",3)}) {
     bool invalidRejected=false;
     try{(void)wardrobe::modelKey(invalid);}catch(const std::invalid_argument&){invalidRejected=true;}
     check(invalidRejected);
 }
 const std::string body(64,'a'),shadow(64,'b'),digest(64,'c'),key="actors/palactor/103/103.dff";
 auto lib=std::make_shared<Library>();auto& pkg=(*lib)["author.one"];pkg.verified_signer="signer";
 pkg.manifest={{"id","author.one"},{"digest",digest},{"resources",{{key,"content/a"}}},
               {"originalActorShadow",{{"103",{{"body",body},{"shadow",shadow}}}}}};
 pkg.files["content/a"]="bytes";
 wardrobe::Grant grant{"author.one",digest,"signer",{key}};
 auto saved=wardrobe::selection(grant,"103","body",key);
 wardrobe::Session chosen(lib,{grant},Json::array({saved}));
 check(chosen.originalShadow("103").at("body")==body && chosen.originalShadow("103").at("shadow")==shadow);
 check(chosen.originalShadow("105").is_null());
 auto other=grant;other.signer="other";bool rejected=false;
 try{wardrobe::Session fail(lib,{other},Json::array({saved}));}catch(const ModError&){rejected=true;}check(rejected);
 pkg.manifest["originalActorShadow"]["103"]["shadow"]="bad";rejected=false;
 try{wardrobe::Session fail(lib,{grant},Json::array({saved}));}catch(const ModError&){rejected=true;}check(rejected);
 check(originalActorCompatible(body,shadow,body,shadow,{1,2,3},{1,2,3}));
 check(!originalActorCompatible(body,shadow,std::string(64,'d'),shadow,{1,2,3},{1,2,3}));
 check(!originalActorCompatible(body,shadow,body,std::string(64,'d'),{1,2,3},{1,2,3}));
 check(!originalActorCompatible(body,shadow,body,shadow,{1,2,3},{1,3,2}));
 check(!originalActorCompatible(body,shadow,body,shadow,{},{}));
 pal4::integrity::DataSha256 hash;hash.Update("abc",3);
 check(hash.Finish()=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 std::cout<<"PASS wardrobe owner and original identity\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
