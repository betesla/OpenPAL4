#include "wardrobe_panel.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace pal4::mods::wardrobe;
using Json=nlohmann::json;
namespace fs=std::filesystem;
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct Draw final:pal4::portable::DrawOverlayView {
 int rendered{},pending{};float FontLineSpacing(std::string_view)override{return 10;}
 std::array<float,2> ImageSize(std::string_view,std::string_view)override{return {1,1};}
 float MeasureText(std::string_view,std::string_view,float)override{return 10;}
 void Image(std::string_view,std::string_view,const pal4::portable::OverlayRectangle&,const pal4::portable::OverlayRectangle&,float)override{}
 void Text(std::string_view,std::string_view,const pal4::portable::OverlayRectangle&,const pal4::portable::OverlayRectangle&,float,float)override{++pending;}
 std::array<unsigned,2> ViewportSize()const noexcept override{return {1600,1200};}
 std::size_t Pending()const noexcept override{return pending;}
 void Render()override{++rendered;}void Clear()noexcept override{pending=0;}
 pal4::portable::DrawOverlaySnapshot Snapshot()const override{return {};}
};
int main(int argc,char** argv){try{
 check(argc==2,"pass an unused private test directory");fs::path root=fs::absolute(argv[1]);check(!fs::exists(root),"test directory already exists");
 fs::create_directory(root);
 {
  Panel empty;PanelEvent click;
  check(empty.Load(root)&&empty.Count()==0&&empty.Error().empty(),"no grants yet");
  empty.Open();
  check(empty.Pointer(9,700,470,800,600,true,false,click)&&empty.Pointer(9,700,470,800,600,false,true,click)
        &&click.action==PanelAction::close&&!empty.Visible(),"empty browser can close");
  check(!fs::exists(root/"wardrobe"),"browser may not create grants");
  fs::create_directory(root/"wardrobe");
  check(empty.Load(root)&&empty.Revision().empty(),"revoked catalog");
  fs::create_directory(root/"wardrobe/candidates.json");
  check(!empty.Load(root)&&!empty.Error().empty(),"invalid marker is not absence");
  fs::remove(root/"wardrobe/candidates.json");
 }
 const std::string revision(32,'a'),digest(64,'b'),signer(64,'c');fs::create_directories(root/"wardrobe/candidate-revisions"/revision);
 auto write=[](const fs::path& p,const Json& j){std::ofstream f(p);f<<j.dump();if(!f)throw std::runtime_error("write");};
 write(root/"wardrobe/candidates.json",{{"schema",1},{"revision",revision}});
 Json rows=Json::array();for(auto actor:{"103","106"})rows.push_back({{"package",std::string("aither.")+actor},{"actor",actor},{"digest",digest},{"signer",signer},{"keys",Json::array({std::string("actors/palactor/")+actor+"/"+actor+".dff"})}});
 write(root/"wardrobe/candidate-revisions"/revision/"catalog.json",{{"schema",1},{"candidates",rows}});
 Panel p;check(p.Load(root),"load");check(p.Count()==2,"count");p.Open();Draw d;p.Draw(d);check(d.rendered==1,"draw");PanelEvent e;
 auto press=[&](float x){check(p.Pointer(8,x*2,470*2,1600,1200,true,false,e),"press");check(p.Pointer(8,x*2,470*2,1600,1200,false,true,e),"release");};
 press(190);check(p.Index()==1,"next");press(330);check(e.action==PanelAction::try_on&&e.candidate.actor=="106"&&e.revision==revision,"try_on");
 check(p.Pointer(1,330*2,470*2,1600,1200,true,false,e),"down");p.CancelPointer();check(p.Pointer(1,330*2,470*2,1600,1200,false,true,e)&&e.action==PanelAction::none,"cancel");
 for(const auto x:{319.f,480.f}){
  check(p.Pointer(1,x*2,540*2,1600,1200,true,false,e) && p.Pointer(1,x*2,540*2,1600,1200,false,true,e),"component touch");
  check(e.action==(x<400?PanelAction::layer:PanelAction::remove_part) && e.candidate.actor=="106","component action");
 }
 press(450);check(e.action==PanelAction::save,"save");press(570);check(e.action==PanelAction::restore,"restore");press(700);check(e.action==PanelAction::close&&!p.Visible(),"close");
 write(root/"wardrobe/candidates.json",{{"schema",1},{"revision","../bad"}});check(!p.Load(root)&&p.Count()==2&&!p.Error().empty(),"invalid snapshot preserved");
 std::cout<<"PASS wardrobe panel interaction\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
