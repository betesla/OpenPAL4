#include "app/mods/wardrobe_session.h"
#include "app/mods/wardrobe_geometry.h"
#include "wardrobe_selection.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
using namespace pal4::mods::wardrobe;
namespace fs=std::filesystem;
void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static void spliceContracts(){
 using namespace pal4::mods::wardrobe::geometry;
 auto append=[](Bytes& dst,const Bytes& b){dst.insert(dst.end(),b.begin(),b.end());};
 auto chunk=[&](unsigned tag,Bytes payload){
  Bytes b;
  for(unsigned word:{tag,static_cast<unsigned>(payload.size()),17u})
   for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(word>>(8*i)));
  append(b,payload);return b;
 };
 auto mesh=[&](Bytes a,Bytes b,Bytes frames){
  Bytes list=chunk(1,{2,0,0,0});append(list,chunk(15,a));append(list,chunk(15,b));
  Bytes result=chunk(14,frames);append(result,chunk(26,list));append(result,chunk(20,{4}));
  return chunk(16,result);
 };
 auto body=mesh({1,2},{3},{8}),add=mesh({4},{6,7},{8});
 auto merged=combine(body,add,std::vector<unsigned>{1});
 check(merged==mesh({1,2},{6,7},{8}) && body==mesh({1,2},{3},{8}),"non-target bytes changed");
 auto denied=[&](const Bytes& input,const std::vector<unsigned>& parts){
  bool rejected=false;try{(void)combine(body,input,parts);}catch(const std::runtime_error&){rejected=true;}
  check(rejected,"invalid actor splice accepted");
 };
 denied(add,{1,1});denied(add,{3});denied(mesh({4},{6},{9}),{1});
 add.back()=8;denied(add,{1});add.resize(14);denied(add,{1});
}

static void clothingLayers(const fs::path& root,const fs::path& entry){
 using namespace pal4::mods;
 auto get=[](const fs::path& path){std::ifstream in(path);return Json::parse(in);};
 const auto policy=get(entry).at("components");
 const auto base=root/"wardrobe";
 Panel panel;check(panel.Load(root),"load candidates");panel.Open();
 std::map<std::string,PanelEvent> events;
 for(std::size_t i=0;i<panel.Count();++i){
  PanelEvent out;
  for(float x:{323.f,180.f}){
   float y=x<200?470.f:545.f;
   check(panel.Pointer(7,x,y,800,600,true,false,out) && panel.Pointer(7,x,y,800,600,false,true,out),"pointer");
   if(x>200){check(out.action==PanelAction::layer,"layer button");events[out.candidate.package]=out;}
  }
 }
 const std::string torso="aither.ziying_summer",head="aither.ziying_fur_original",alt="aither.ziying_fur_navy";
 SelectionTransaction tx(root);tx.SetComponents(policy);
 auto active=[&]{return get(base/"active.json").at("revision").get<std::string>();};
 auto choices=[&]{return get(base/"revisions"/active()/"grant.json").at("selections");};
 auto expect=[&](std::set<std::string> wanted){
  auto selected=choices();std::set<std::string> owners;
  for(const auto& item:selected)owners.insert(item.at("package").get<std::string>());
  check(owners==wanted && selected.size()==2*wanted.size(),"unexpected layered owner set");
 };
 auto apply=[&](const std::string& name,PanelAction action){
  auto e=events.at(name);e.action=action;tx.Handle(e);
 };
 auto attach=[&](const std::string& name){apply(name,PanelAction::layer);};
 auto remove=[&](const std::string& name){apply(name,PanelAction::remove_part);};
 auto reject=[&](auto action){
  const auto before=active();bool denied=false;
  try{action();}catch(const std::exception&){denied=true;}
  check(denied && active()==before,"failed operation changed selection");
 };
 apply(torso,PanelAction::try_on);tx.Save();const auto first=active();
 attach(head);expect({torso,head});attach(alt);expect({torso,alt});
 reject([&]{remove(head);});
 tx.Cancel();tx.Cancel();check(first==active(),"repeated cancellation");expect({torso});
 auto broken=policy;broken[head]["resources"].push_back("actors/palactor/105/missing.png");
 tx.SetComponents(broken);reject([&]{attach(head);});
 broken=policy;broken[head]["geometry"]=Json::array({10});
 tx.SetComponents(broken);reject([&]{attach(head);});
 broken=policy;broken[head]["group"]="not-compatible";
 tx.SetComponents(broken);reject([&]{attach(head);});
 tx.SetComponents(policy);
 attach(head);tx.Save();const auto saved=active();expect({head,torso});
 auto load=[&]{
  const auto dir=base/"revisions"/active();
  const auto spec=get(dir/"grant.json");
  auto library=std::make_shared<const Library>(discover(dir/"library",get(dir/"trust.json")));
  std::vector<Grant> grants;
  for(const auto& g:spec.at("grants")){
   grants.push_back({g.at("owner").get<std::string>(),g.at("digest").get<std::string>(),
                     g.at("signer").get<std::string>(),g.at("keys").get<std::set<std::string>>()});
  }
  Session session(library,grants,spec.at("selections"),policy);
  const auto model=session.actor("105/105.dff");
  check(model && !model->empty() && session.plans().at("105").at("base").at("owner")==torso &&
      session.extra(head,"105/105.dff")!=*model && session.actor("105/105_fox.png") &&
      session.actor("105/105_skn.png") && !session.actor("105/a01.anm"),"reopen signed composition");
 };
 load();
 remove(torso);expect({head});attach(torso);expect({head,torso});
 tx.Close();tx.Close();check(active()==saved,"multi-step preview rollback");
 apply(alt,PanelAction::try_on);expect({alt});tx.Cancel();
 remove(head);expect({torso});remove(torso);expect({});tx.Save();
 {SelectionTransaction reopened(root);expect({});reopened.Restore();}
 check(get(base/"active.json").at("revision").is_null(),"empty selection restore");
 std::cout<<"PASS actual layered wardrobe component selection, conflict, unload and restart\n";
}

// Test-only PRIVATE copy with valid candidate-revisions and no preexisting
// active marker. Never point this executable at an installed player profile.
int main(int argc,char** argv){try{
 spliceContracts();
 check(argc==2 || argc==3,"expected an isolated selection-test directory");fs::path root=fs::absolute(argv[1]);
 check(root.filename()=="selection-test" && !fs::exists(root/"wardrobe/active.json"),"expected fresh isolated selection-test");
 if(argc==3){clothingLayers(root,argv[2]);return 0;}
 Panel panel;check(panel.Load(root)&&panel.Count()>0,"authorized fixture");panel.Open();PanelEvent event;
 check(panel.Pointer(1,330,470,800,600,true,false,event),"down");check(panel.Pointer(1,330,470,800,600,false,true,event),"up");
 check(event.action==PanelAction::try_on,"try button");SelectionTransaction transaction(root);
 transaction.Handle(event);check(transaction.Previewing()&&fs::exists(root/"wardrobe/active.json"),"preview committed");
 check(!fs::exists(root/"wardrobe/confirmed.json"),"preview must not confirm");
 const auto first=transaction.Revision();transaction.Cancel();check(!transaction.Previewing(),"preview cancelled");
 transaction.Preview(event);check(first!=transaction.Revision(),"new immutable revision");transaction.Save();check(!transaction.Previewing(),"preview saved");
 {std::ifstream file(root/"wardrobe/confirmed.json");auto confirmation=nlohmann::json::parse(file);
  check(confirmation.at("schema")==1 && confirmation.at("revision")==transaction.Revision() && confirmation.at("candidates")==event.revision,"confirmed contract");}
 transaction.Preview(event);transaction.Close();check(!transaction.Previewing(),"close rolls preview back");
 transaction.Restore();check(!transaction.Previewing()&&transaction.Revision().empty(),"restore");
 {std::ifstream file(root/"wardrobe/confirmed.json");auto confirmation=nlohmann::json::parse(file);check(confirmation.at("revision").is_null(),"restore confirmation");}
 auto bad=event;bad.candidate.digest=std::string(64,'0');bool rejected=false;try{transaction.Preview(bad);}catch(const std::exception&){rejected=true;}
 check(rejected,"stale candidate rejected");std::cout<<"PASS wardrobe selection transaction\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
