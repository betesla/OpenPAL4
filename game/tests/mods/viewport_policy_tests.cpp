// Standalone, no window. Arguments: pal4plus project, optional Aither projects.
#include "core/mods/quality_contract.h"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace pal4::mods::quality;
namespace fs=std::filesystem;
static Json load(const fs::path& file){std::ifstream stream(file);return Json::parse(stream);}
static void reject(const auto& f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("accepted malformed viewport");
}
int main(int argc,char** argv)try{
    require(argc==2||argc==4||argc==5);
    for(int arg=1;arg<argc;++arg){
        const fs::path folder=argv[arg];
        const auto manifest=load(folder/"mod.json");
        auto doc=load(folder/"content/viewport.json");
        Json resources=Json::object();
        for(auto& [key,path]:manifest.at("resources").items())resources[key]=manifest.at("id");
        Json settings={{"ui_nearest",true}};
        auto validate=[&](){
            Policy p;
            parse(p,"render/quality/viewport",doc,settings,manifest.at("id").get<std::string>(),resources);
            return p;
        };
        const auto p=validate();
        const auto& v=p.viewport;
        if(v.responsive){
            require(v.matches(800,600)&&v.matches(1920,1080)&&v.matches(3200,900)&&v.matches(900,1600));
            require(!v.matches(800,0)&&!v.matches(-5,600));
            require(v.pages.size()==56&&v.tiles.size()==134);
            std::size_t count=0,decorations=0,clips=0;
            for(const auto& [page,rules]:v.pages)for(const auto& r:rules){
                ++count;decorations+=!r.under.empty();clips+=r.responsive.size()==2;
                require(!r.responsive.empty());
                for(auto b:{r.responsive[0].resolve(800,600),r.responsive[0].resolve(3200,900),
                             r.responsive[0].resolve(900,1600)})
                    require(b[2]>=0&&b[3]>=0);
            }
            require(count==1829&&decorations==626&&clips==264);
            const auto& root=v.pages.at("mainwindow").at(0).responsive.front();
            require(root.resolve(800,600)[2]==800&&root.resolve(1067,600)[2]==1067);
            require(root.resolve(3200,900)[2]>2133&&root.resolve(900,1600)[3]>1422);
            auto& row=doc.at("pages").at("mainwindow").at(0);
            const Json before=row;
            row[2][0]=16385;reject(validate);row=before;
            row[2][2]=-1;reject(validate);row=before;
            row.push_back(before[2]);reject(validate);row=before;
            doc["aspect"]="wide";reject(validate);doc["aspect"]="responsive";
            const auto key="stream/"+doc.at("images")[0][0].get<std::string>();
            resources[key]="other.owner";reject(validate);
            std::cout<<manifest.at("id")<<" responsive pages="<<v.pages.size()<<" placements="<<count<<"\n";
            continue;
        }
        require(!v.matches(800,600)&&v.matches(1920,1080)&&v.matches(1366,768)&&v.matches(1067,600));
        require(!v.matches(0,0)&&v.matches(2560,1080)==(arg==1));
        require(v.nearest==(arg==2));
        std::size_t count=0,decorative=0;
        for(auto& [page,rows]:v.pages)for(auto& row:rows){++count;decorative+=!row.under.empty();}
        if(arg==1){
            require(count==135&&v.pages.size()==31&&v.tiles.empty());
            const auto bar=v.pages.at("combatrolestate").at(0).resolve(120.f);
            require(bar[0]==0&&bar[2]==1040.f);
            require(v.pages.at("combatmagicselectwindow").at(0).resolve(120)[1]==149.f);
            require(v.pages.at("portrait").at(0).resolve(120)[0]==240.f);
        }else{
            require(v.pages.size()==61&&count==(arg==2?1211u:1276u)&&decorative==(arg==2?22u:87u));
            require(v.tiles.size()==(arg==2?755u:811u));
            pal4::portable::quality::Bind guard(&p);
            require(pal4::portable::quality::find("imagesets/view_0.png",{0,0,1,1,0})!=nullptr);
            auto source="stream/"+doc.at("images")[0][0].get<std::string>();
            auto original=resources.at(source);
            resources[source]="other.owner";reject(validate);resources[source]=original;
            auto rect=doc.at("images")[0][1];
            doc["images"][0][1][0]=4096;reject(validate);doc["images"][0][1]=rect;
        }
        auto& entries=doc.at("pages").at("mainwindow");
        entries[0][3]["normal"]=doc.at("images").size();reject(validate);
        entries[0][3]=Json::object();
        const Json duplicate=entries[0];entries.push_back(duplicate);reject(validate);
        std::cout<<manifest.at("id")<<" placements="<<count<<" decorations="<<decorative<<"\n";
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
