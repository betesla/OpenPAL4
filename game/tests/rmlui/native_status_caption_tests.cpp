#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/role_selector_view.h"
#include "ui/rmlui/views/role_state_view.h"
#include "ui/game/tutorial_assets.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
using Pixels=std::vector<std::uint8_t>;
using Box=std::array<float,4>;
struct Letter {Rml::Element* label;Box area;};
struct Group {Rml::Element* parent;std::vector<Letter> letters;};
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,
         const std::filesystem::path& output,int width,int height){
    using namespace pal4;
    std::filesystem::create_directories(output);
    portable::UiReader reader=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
        std::ifstream f(original/std::filesystem::path(name),std::ios::binary);
        if(!f)return {};return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});
    };
    portable::DialogAssets source(reader);
    test::NativeFrameSession frame;Check(frame.Start(width,height),"status caption device");
    rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),
                         assets.generic_string(),(output/"rmlui.log").string(),reader);
    host.Context().SetDimensions({width,height});
    const float density=std::min(width/800.f,height/600.f);
    auto capture=[&](const std::string& name,const std::function<void()>& draw){
        Check(frame.Begin(),"status caption begin");host.Draw(draw);auto pixels=frame.ReadPixels();
        Check(pixels.size()==std::size_t(width)*height*4,"status caption readback");
        std::ofstream f(output/(name+".rgba"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"status capture");
        std::ofstream(output/(name+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        return pixels;
    };
    auto element=[&](std::string_view name){
        auto* e=host.Context().GetDocument(0)->QuerySelector("[data-name='"+std::string(name)+"']");
        Check(e!=nullptr,"status source control missing");return e;
    };
    auto meter_group=[&](const std::string& control,const std::string& kind,float left,float top,float step){
        Group g{element(control),{}};
        for(unsigned i=0;i<3;++i){
            auto* label=g.parent->QuerySelector("."+kind+"-meter-"+std::to_string(i));
            Check(label&&label->GetInnerRML()==std::array{"精","气","神"}[i],"meter word identity");
            g.letters.push_back({label,{left,top+i*step,left+20,top+i*step+21}});
        }
        return g;
    };
    unsigned checked_letters{};
    auto verify=[&](const std::string& name,std::vector<Group>& groups,const std::function<void()>& draw){
        const auto painted=capture(name+"-live",draw);
        for(auto& g:groups)for(auto& l:g.letters){Check(l.label->IsVisible(),"status label hidden");l.label->SetProperty("opacity","0");}
        const auto blank=capture(name+"-blank",draw);
        for(auto& g:groups)for(auto& l:g.letters)l.label->RemoveProperty("opacity");
        for(auto& g:groups){
            // Direct skins must remain authored after real old-image requests.
            for(int i=0;i<g.parent->GetNumChildren();++i){auto* e=g.parent->GetChild(i);
                if(e->GetTagName()=="img"&&e->IsClassSet("normal"))Check(e->GetAttribute<Rml::String>("src","").starts_with("../skins/"),"old image restored baked status letters");}
            const auto origin=g.parent->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto size=g.parent->GetBox().GetSize(Rml::BoxArea::Border);
            std::vector<unsigned> counts(g.letters.size());
            for(int y=std::max(0,int(origin.y)-3);y<std::min(height,int(origin.y+size.y)+3);++y)
                for(int x=std::max(0,int(origin.x)-3);x<std::min(width,int(origin.x+size.x)+3);++x){
                    const auto n=(std::size_t(y)*width+x)*4;bool changed{};
                    for(unsigned c=0;c<3;++c)changed|=std::abs(int(painted[n+c])-int(blank[n+c]))>6;
                    if(!changed)continue;
                    const float sx=(x-origin.x)/density,sy=(y-origin.y)/density;bool inside{};
                    for(unsigned i=0;i<g.letters.size();++i){const auto& b=g.letters[i].area;
                        if(sx>=b[0]&&sx<=b[2]&&sy>=b[1]&&sy<=b[3]){++counts[i];inside=true;}}
                    Check(inside,"live glyph pixels escaped original status artwork region");
                }
            for(auto count:counts)Check(count>4,"status word painted no independent glyph pixels");
            checked_letters+=unsigned(g.letters.size());
        }
    };
    for(const auto* page:{"CombatEndingWindow","TradeWindow"}){
        auto view=rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,page);
        view->SetPresented(true);std::vector<Group> groups;
        const bool ending=std::string_view(page)=="CombatEndingWindow";
        for(unsigned i=0;i<4;++i){
            const auto control=(ending?"PanelRole":"Icon")+std::to_string(ending?i:i+1);
            view->SetVisible(control,true);
            view->SetImage(control,portable::ResolveTutorialImage(source,ending?"duihuakuang0":"gy0",ending?"zhangdoutouxiangkuang":"he"));
            if(ending)groups.push_back(meter_group(control,"ending",68,40,25));
            else{
                Group g{element(control),{}};
                for(unsigned j=0;j<5;++j){auto* label=g.parent->QuerySelector(".trade-attribute-"+std::to_string(j));
                    Check(label&&label->GetInnerRML()==std::array{"武","防","速","运","灵"}[j],"trade attribute word identity");
                    g.letters.push_back({label,{43,2+17.f*j,68,22+17.f*j}});}
                auto* level=g.parent->QuerySelector(".trade-panel-level");Check(level&&level->GetInnerRML()=="级","trade level suffix");
                g.letters.push_back({level,{60,92,80,108}});groups.push_back(std::move(g));
            }
        }
        verify(page,groups,[&]{view->Draw(0);});
        view->SetPresented(false);view->SetPresented(true);
        capture(std::string(page)+"-reopen",[&]{view->Draw(0);});
        view.reset();host.Context().Update();
    }
    {
        auto view=rmlui::CreateRoleSelectorView(host.Context(),assets.generic_string(),reader);view->SetPresented(true);
        std::vector<Group> groups;
        for(unsigned i=0;i<4;++i){const auto name="StaticRoleState"+std::to_string(i);view->SetVisible("PanelRole"+std::to_string(i),true);
            view->SetVisible(name,true);view->SetImage(name,portable::ResolveTutorialImage(source,"gy0","jqs"));
            groups.push_back(meter_group(name,"selector",18,3,26));}
        verify("selector",groups,[&]{view->Draw(0);});
        view->SetPresented(false);view->SetPresented(true);capture("selector-reopen",[&]{view->Draw(0);});
        view.reset();host.Context().Update();
    }
    {
        auto view=rmlui::CreateRoleStateView(host.Context(),assets.generic_string(),reader,{});view->SetPresented(true);
        for(unsigned rotation=0;rotation<4;++rotation){
            for(unsigned slot=0;slot<4;++slot){const auto name="RolePanel"+std::to_string(slot+1);
                view->SetVisible(name,true);view->SetVariant(name,(slot+rotation)%4);
                view->SetVisible("ImgCurtain"+std::to_string(slot+1),false);
                view->SetImage("baise"+std::to_string(slot+1),std::nullopt);
                // Deliberately unrelated original resource: semantic identity wins.
                view->SetImage(name,portable::ResolveTutorialImage(source,"kuang0","tianhe1"));}
            host.Context().Update();
            std::vector<Group> groups;
            for(unsigned slot=0;slot<4;++slot){auto g=meter_group("RolePanel"+std::to_string(slot+1),"roster",19,235,26);
                Rml::ElementList variants;g.parent->QuerySelectorAll(variants,"[data-variant]");unsigned visible{};
                for(auto* v:variants)if(v->IsVisible()){++visible;
                    const auto actual=v->GetAttribute<Rml::String>("data-variant","");
                    if(actual!=std::to_string((slot+rotation)%4))throw std::runtime_error("roster slot "+std::to_string(slot)+" rotation "+std::to_string(rotation)+" shows "+actual+"; expected "+std::to_string((slot+rotation)%4));}
                Check(visible==1,"roster must paint exactly one portrait per slot");
                auto* level=g.parent->QuerySelector(".roster-panel-level");Check(level&&level->GetInnerRML()=="级","roster level suffix");
                g.letters.push_back({level,{120,75,143,94}});groups.push_back(std::move(g));}
            verify("roster-"+std::to_string(rotation),groups,[&]{view->Draw(0);});
        }
        view->SetPresented(false);view->SetPresented(true);
        capture("roster-reopen",[&]{view->Draw(0);});
        for(unsigned slot=0;slot<4;++slot){auto* p=element("RolePanel"+std::to_string(slot+1));
            auto* v=p->QuerySelector(".variant-active");Check(v&&v->GetAttribute<Rml::String>("data-variant","")==std::to_string((slot+3)%4),"roster reopen lost semantic portrait");}
        view.reset();host.Context().Update();
    }
    Check(checked_letters==112&&host.Context().GetNumDocuments()==0,"status coverage or document retirement");
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","pages":4,"independent_glyph_checks":112,"portrait_slot_identity_combinations":16,"old_image_update_protection":true,"reopen":true,"pixel_footprints":true,"original_visual_parity":false})";
}
}
int main(int argc,char** argv)try{
    Check(argc==6,"usage: status-captions ASSETS ORIGINAL OUTPUT WIDTH HEIGHT");
    Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),std::stoi(argv[4]),std::stoi(argv[5]));
    std::cout<<"PASS status glyph pixels, semantic portraits and source ownership\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
