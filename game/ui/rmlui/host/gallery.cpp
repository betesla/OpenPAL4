#include "ui/rmlui/views/session.h"
#include "ui/rmlui/host/host_runtime.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi_Backend.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
void ConfigureGalleryWindow(bool show);
#endif

namespace fs=std::filesystem;
using namespace pal4::rmlui;
struct CatalogEntry { std::string name,path; };
struct GalleryEvents final:Rml::EventListener {
    int request{-1};
    void ProcessEvent(Rml::Event& event) override {
        auto* target=event.GetTargetElement();
        if(target->GetId()=="pages" && event.GetId()==Rml::EventId::Change)
            request=std::stoi(event.GetParameter<Rml::String>("value","0"));
        if(target->GetId()=="quit") Backend::RequestExit();
    }
};
void Capture(Rml::Context& context,const fs::path& destination) {
    auto size=context.GetDimensions();
    std::vector<unsigned char> pixels(std::size_t(size.x)*size.y*4);
    glReadPixels(0,0,size.x,size.y,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    for(std::size_t i=0;i<pixels.size();i+=4)std::swap(pixels[i],pixels[i+2]);
    fs::create_directories(destination.parent_path());
    std::ofstream output(destination,std::ios::binary);
    unsigned char header[18]{};header[2]=2;header[12]=size.x&255;header[13]=size.x>>8;
    header[14]=size.y&255;header[15]=size.y>>8;header[16]=32;header[17]=8;
    output.write(reinterpret_cast<char*>(header),18);
    output.write(reinterpret_cast<char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
    if(!output)throw std::runtime_error("capture write failed");
}
void Click(Rml::Context& context,Rml::Element& element) {
    auto position=element.GetAbsoluteOffset(Rml::BoxArea::Border);
    auto size=element.GetBox().GetSize(Rml::BoxArea::Border);
    context.ProcessMouseMove(int(position.x+size.x/2),int(position.y+size.y/2),0);
    context.ProcessMouseButtonDown(0,0);context.ProcessMouseButtonUp(0,0);context.Update();
}
unsigned CheckMenuForeground(Rml::Context& context,Session& ui) {
    constexpr auto layout="MainWindow.xml";
    unsigned checked{};
    for(const auto* name:{"BtnMovie","BtnInfomation","BtnAboutPal","BtnQuest",
                         "BtnNewGame","BtnLoadGame","BtnExit","BtnPicture"}) {
        auto& button=ui.Element(layout,name);
        auto* normal=button.QuerySelector(".menu-foreground-normal");
        if(!normal)continue; // Previous widescreen exports have no foreground layers.
        auto* hover=button.QuerySelector(".menu-foreground-hover");
        auto* pressed=button.QuerySelector(".menu-foreground-pressed");
        auto* disabled=button.QuerySelector(".menu-foreground-disabled");
        if(!hover||!pressed||!disabled)throw std::runtime_error("incomplete menu foreground states");
        const auto check=[&](Rml::Element* expected) {
            for(const auto* layer:{normal,hover,pressed,disabled})
                if(layer->IsVisible(true)!=(layer==expected))
                    throw std::runtime_error(std::string(name)+": incorrect menu foreground state");
            ++checked;
        };
        const auto position=button.GetAbsoluteOffset(Rml::BoxArea::Border);
        const auto size=button.GetBox().GetSize(Rml::BoxArea::Border);
        context.ProcessMouseMove(0,context.GetDimensions().y-1,0);
        context.Update();check(normal);
        context.ProcessMouseMove(int(position.x+size.x/2),int(position.y+size.y/2),0);
        context.Update();check(hover);
        context.ProcessMouseButtonDown(0,0);
        context.Update();check(pressed);
        context.ProcessMouseButtonUp(0,0);
        const auto clicks=ui.DrainEvents();
        if(std::none_of(clicks.begin(),clicks.end(),[&](const auto& event){return event.control==name&&event.type=="click";}))
            throw std::runtime_error(std::string(name)+": foreground intercepted pointer");
        ui.SetEnabled(layout,name,false);
        context.Update();check(disabled);
        ui.SetEnabled(layout,name,true);
        context.ProcessMouseMove(0,context.GetDimensions().y-1,0);
        context.Update();
    }
    return checked;
}
int main(int argc,char** argv) {
    fs::path data,log_dir,captures;
    bool test=false,show=false;int width=1280,height=800;
    bool backend_ready=false;
    try {
        for(int i=1;i<argc;++i) {
            const std::string arg=argv[i];
            if(arg=="--data" && i+1<argc)data=fs::absolute(argv[++i]);
            else if(arg=="--logs" && i+1<argc)log_dir=fs::absolute(argv[++i]);
            else if(arg=="--captures" && i+1<argc)captures=fs::absolute(argv[++i]);
            else if(arg=="--self-test")test=true;
            else if(arg=="--show")show=true;
            else if(arg.starts_with("--size=")) {
                auto value=arg.substr(7);auto split=value.find('x');
                if(split==value.npos)throw std::invalid_argument("invalid size");
                width=std::stoi(value.substr(0,split));height=std::stoi(value.substr(split+1));
            } else throw std::invalid_argument("usage: pal4-rmlui-gallery --data directory [--self-test] [--size=1280x800] [--logs directory] [--captures directory]");
        }
        if(data.empty() || width<320 || height<240 || width>7680 || height>4320)throw std::invalid_argument("missing data or invalid dimensions");
        if(log_dir.empty())log_dir=data.parent_path()/"logs";
        fs::create_directories(log_dir);
        if(captures.empty())captures=data.parent_path()/"captures"/(std::to_string(width)+"x"+std::to_string(height));
        std::vector<CatalogEntry> catalog;
        std::ifstream catalog_file(data/"catalog.txt");std::string line;
        while(std::getline(catalog_file,line)) {
            const auto tab=line.find('\t');
            if(tab!=line.npos)catalog.push_back({line.substr(0,tab),line.substr(tab+1)});
        }
        if(catalog.empty())throw std::runtime_error("empty UI catalog; run the XML converter first");
        fs::current_path(data);
#ifdef _WIN32
        ConfigureGalleryWindow(show && !test);
#endif
        backend_ready=Backend::Initialize("OpenPAL4 - RmlUi / All original XML layouts",width,height,true);
        if(!backend_ready){Backend::Shutdown();throw std::runtime_error("cannot initialize gallery renderer");}
        auto host=std::make_unique<HostRuntime>(data.generic_string(),(log_dir/"rmlui-gallery.log").string(),*Backend::GetRenderInterface());
        auto* context=&host->Context();context->SetDimensions({width,height});
        unsigned checks{},pages_tested{};std::size_t controls{};
        std::ofstream geometry(log_dir/"layout-geometry.tsv");
        geometry<<"layout\tcontrol\tx\ty\twidth\theight\tvisible\n";
        {
            Session ui(*context,data.generic_string());
            GalleryEvents events;
            std::string options;
            for(std::size_t i=0;i<catalog.size();++i)
                options+="<option value=\""+std::to_string(i)+"\">"+EscapeText(catalog[i].name)+"</option>";
            auto* toolbar=context->LoadDocumentFromMemory("<rml><head><style>body{margin:0;width:100%;height:100%;font-family:pal4-system;font-size:14px;pointer-events:none;}#bar{position:absolute;top:0;left:0;right:0;height:42px;background-color:#12272cf0;pointer-events:auto;}select{position:absolute;left:12px;top:7px;width:270px;height:28px;background-color:#254646;color:white;pointer-events:auto;}selectbox{background-color:#254646;color:white;}#note{position:absolute;left:298px;top:12px;color:#e4d6ac;}#quit{position:absolute;right:10px;top:8px;color:white;background-color:#315353;pointer-events:auto;}</style></head><body><div id=\"bar\"><select id=\"pages\">"+options+"</select><span id=\"note\">原版 XML → RmlUi · 布局浏览，未接入游戏回调</span><button id=\"quit\">关闭</button></div></body></rml>");
            if(!toolbar)throw std::runtime_error("gallery toolbar load failed");
            toolbar->AddEventListener(Rml::EventId::Change,&events);
            toolbar->AddEventListener(Rml::EventId::Click,&events);
            int index=0;
            for(std::size_t i=0;i<catalog.size();++i)if(catalog[i].name=="MainWindow.xml")index=static_cast<int>(i);
            auto open=[&](int page) {
                ui.CloseAll();context->Update();
                index=page;
                auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(toolbar->GetElementById("pages"));
                if(select && select->GetSelection()!=index)select->SetSelection(index);
                ui.Open(catalog[index].name,catalog[index].path);
                // Gallery captures have no game controller. Present the same
                // buy state on both resource sides; the real controller owns it.
                if(catalog[index].name=="TradeWindow.xml")
                    ui.SetVisible(catalog[index].name,"StaticSell",false);
                // The original atlas includes these four names already. The HD
                // roster uses live player text, so seed only its static fixture.
                if(catalog[index].name=="RoleStateWindow.xml" && !fs::exists(data/"original-ui-source.json")){
                    constexpr const char* names[]{"云天河","慕容紫英","韩菱纱","柳梦璃"};
                    for(unsigned i=0;i<4;++i)
                        ui.SetText(catalog[index].name,"RoleName"+std::to_string(i+1),names[i]);
                }
                ui.Resize(context->GetDimensions().x,context->GetDimensions().y);
                if(test)toolbar->Hide();else{toolbar->Show();toolbar->PullToFront();}
                context->Update();
            };
            open(index);
            bool running=true;unsigned frame{};
            double last_time=Rml::GetSystemInterface()->GetElapsedTime();
            while(running) {
                running=Backend::ProcessEvents(context,nullptr,false);
                if(events.request>=0 && events.request<static_cast<int>(catalog.size())){open(events.request);events.request=-1;}
                if(test && frame%3==0 && pages_tested<catalog.size()) {
                    open(static_cast<int>(pages_tested));
                    controls+=ui.ControlCount(catalog[index].name);++pages_tested;
                }
                const double now=Rml::GetSystemInterface()->GetElapsedTime();
                const float elapsed=test?1.f/60:static_cast<float>(now-last_time);last_time=now;
                auto dimensions=context->GetDimensions();ui.Resize(dimensions.x,dimensions.y);ui.AdvanceTime(elapsed);context->Update();
                // The host sees event identities without embedding game behavior
                // into generated documents. Real controllers bind these later.
                for(const auto& event:ui.DrainEvents()) {
                    std::ofstream event_log(log_dir/"gallery-events.tsv",std::ios::app);
                    event_log<<event.layout<<'\t'<<event.control<<'\t'<<event.type<<'\t'<<event.value<<'\n';
                }
                Backend::BeginFrame();context->Render();
                if(test && frame%3==2){
                    Capture(*context,captures/(catalog[index].name+".tga"));
                    Rml::ElementList elements;ui.Document(catalog[index].name).QuerySelectorAll(elements,"[data-name]");
                    for(auto* element:elements){
                        const auto position=element->GetAbsoluteOffset(Rml::BoxArea::Border),size=element->GetBox().GetSize(Rml::BoxArea::Border);
                        geometry<<catalog[index].name<<'\t'<<element->GetAttribute<Rml::String>("data-name","")<<'\t'
                            <<position.x<<'\t'<<position.y<<'\t'<<size.x<<'\t'<<size.y<<'\t'<<element->IsVisible()<<'\n';
                    }
                }
                Backend::PresentFrame();++frame;
                if(test && pages_tested==catalog.size() && frame%3==0) {
                    // Real pointer dispatch to source control, not synthetic callbacks.
                    auto found=std::find_if(catalog.begin(),catalog.end(),[](const auto& p){return p.name=="MainWindow.xml";});
                    if(found==catalog.end())throw std::runtime_error("main layout missing");
                    open(static_cast<int>(found-catalog.begin()));
                    if(!fs::exists(data/"original-ui-source.json"))checks+=CheckMenuForeground(*context,ui);
                    auto& button=ui.Element("MainWindow.xml","BtnNewGame");
                    Click(*context,button);
                    const auto clicked=ui.DrainEvents();
                    if(std::none_of(clicked.begin(),clicked.end(),[](const auto& e){return e.type=="click" && e.control=="BtnNewGame";}))throw std::runtime_error("original button pointer routing failed");
                    ++checks;
                    ui.SetEnabled("MainWindow.xml","BtnNewGame",false);
                    Click(*context,button);
                    for(const auto& e:ui.DrainEvents())if(e.type=="click")throw std::runtime_error("disabled button emitted click");
                    ++checks;
                    ui.SetText("MainWindow.xml","BtnNewGame","<plain> & text");
                    if(button.QuerySelector(".content")->GetNumChildren()!=1)throw std::runtime_error("text was interpreted as markup");
                    ++checks;
                    ui.SetOpacity("MainWindow.xml","BtnNewGame",0.5f);++checks;
                    ui.CloseAll();context->Update();
                    open(static_cast<int>(found-catalog.begin()));++checks;
                    ui.Open("selection-test","layouts/CombatMagicSelectWindow.rml");
                    ui.SetVisible("selection-test","Root",true);
                    ui.SetRows("selection-test","List",{{"rain",{"雨润","神 15"},true},{"locked",{"未习得"},false}});
                    ui.SelectRow("selection-test","List",0);context->Update();
                    auto* row=ui.Element("selection-test","List").QuerySelector(".row");
                    Click(*context,*row);
                    const auto selection=ui.DrainEvents();
                    if(std::none_of(selection.begin(),selection.end(),[](const auto& e){return e.type=="click" && e.control=="List" && e.row==0 && e.value=="rain";}))throw std::runtime_error("list selection event failed");
                    ++checks;
                    ui.SetPageVisible("selection-test",false);++checks;
                    ui.Open("audio-test","layouts/SystemSetting.rml");
                    ui.SetValue("audio-test","ScroolAudio1","0.75");
                    if(std::abs(std::stof(ui.GetValue("audio-test","ScroolAudio1"))-.75f)>.02f)throw std::runtime_error("slider value failed");
                    ++checks;
                    running=false;
                }
            }
            toolbar->RemoveEventListener(Rml::EventId::Change,&events);
            toolbar->RemoveEventListener(Rml::EventId::Click,&events);toolbar->Close();
        }
        std::ofstream report(log_dir/("runtime-"+std::to_string(width)+"x"+std::to_string(height)+".json"));
        report<<"{\"self_test\":"<<(test?"true":"false")<<",\"pages\":"<<pages_tested<<",\"controls\":"<<controls<<",\"interaction_checks\":"<<checks<<",\"status\":\"passed\",\"gameplay_verified\":false}\n";
        host.reset();Backend::Shutdown();backend_ready=false;
        return 0;
    } catch(const std::exception& error) {
        if(backend_ready)Backend::Shutdown();
        if(!log_dir.empty()){fs::create_directories(log_dir);std::ofstream(log_dir/"fatal.txt")<<error.what();}
        std::cerr<<error.what()<<'\n';return 1;
    }
}
