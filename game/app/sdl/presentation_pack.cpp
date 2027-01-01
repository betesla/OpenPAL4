#include "presentation_pack.h"
#include "app/mods/p0_bridge.h"
#include "core/mods/presentation_pack.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <optional>
#include <iostream>

namespace pal4::sdl_game {
namespace {
namespace pp=pal4::presentation::pack;
using Observer=Rml::ObserverPtr<Rml::Element>;
struct Applied {
    Observer element;
    Rml::PropertyId property;
    std::optional<Rml::Property> prior;
    Rml::Property installed;
};
std::string escape(std::string_view text){
    std::string out;
    for(const auto c:text){
        if(c=='&')out+="&amp;";
        else if(c=='<')out+="&lt;";
        else if(c=='>')out+="&gt;";
        else out+=c;
    }
    return out;
}
// Never expose LoadDocument(path), FileInterface or an unrestricted RCSS
// url() to a pack. Layout leaves are text-only; all styles come from bounded
// values and the elements inherit no native events or data model.
std::string document(const pp::Layer& layer){
    std::string body="<rml><head><title>Layer</title></head><body style=\"position:absolute;pointer-events:none;"
                     "width:100%;height:100%;margin:0px;font-family:pal4-system;z-index:"+
                     std::to_string(100+layer.z)+";\">";
    for(const auto& item:layer.controls){
        body+="<div id=\""+item.id+"\" style=\"position:absolute;pointer-events:none;overflow:hidden;"
            "text-align:center;white-space:nowrap;left:"+std::to_string(item.rect[0])+"px;top:"+std::to_string(item.rect[1])+
            "px;width:"+std::to_string(item.rect[2])+"px;height:"+std::to_string(item.rect[3])+"px;"
            "background-color:"+item.bg+";color:"+item.fg+";font-size:"+std::to_string(item.font)+"px;\">"+
            escape(item.text)+"</div>";
    }
    return body+"</body></rml>";
}
class Layers final:public PackLayers {
    Rml::Context& ctx;
    std::optional<std::uint64_t> revision;
    std::vector<Observer> documents,seen;
    std::vector<Applied> applied;
    std::shared_ptr<const pp::Pack> active;
    int width{},height{};
    bool visible{};
    const pp::Control* held{};
    std::map<std::string,bool> enabled;
    void restore(){
        for(auto& a:applied)if(a.element){
            const auto* current=a.element->GetLocalProperty(a.property);
            if(!current || *current!=a.installed)continue;
            if(a.prior)a.element->SetProperty(a.property,*a.prior);
            else a.element->RemoveProperty(a.property);
        }
        applied.clear();seen.clear();
    }
    void clear(){
        held=nullptr;
        restore();enabled.clear();
        for(auto& doc:documents)if(doc)static_cast<Rml::ElementDocument*>(doc.get())->Close();
        documents.clear();
        if(active && pp::active==active)pp::active.reset();
        active.reset();visible=false;width=height=0;
    }
    void load(){
        mods::presentation_docs::Builder builder;
        for(auto prefix:{"media/voices/","media/movie/","ui/layers/","ui/layout/"})
            for(const auto& [key,file]:mods::SelectedContent(prefix)){
                if(file.author.empty())throw std::invalid_argument("unverified presentation content");
                // The same selected resources and ui.actions were validated
                // against their signed owners in the active lock.
                builder.add(key,file.package,mods::Json::parse(file.text),[](const auto&){},[](const auto&){});
            }
        if(!builder.count)return;
        auto& data=builder.data;
        data.revision=*revision;
        enabled=data.enabled;
        std::stable_sort(data.layers.begin(),data.layers.end(),[](const auto& a,const auto& b){return a.z<b.z;});
        for(const auto& layer:data.layers){
            auto* doc=ctx.LoadDocumentFromMemory(document(layer),"pal4layer-"+layer.owner+"-"+std::to_string(documents.size()));
            if(!doc)throw std::runtime_error("RML layer creation failed");
            documents.push_back(doc->GetObserverPtr());
        }
        active=std::make_shared<const pp::Pack>(std::move(data));
        pp::active=active;
        std::clog<<"presentation mounted layers="<<documents.size()<<" layouts="<<active->layouts.size()
                 <<" voices="<<active->voices.size()<<" movies="<<active->movies.size()<<std::endl;
    }
    void bind(Rml::Element& el,const std::string& name){
        const auto selector=el.GetId()=="canvas"?Rml::String("@canvas"):el.GetAttribute<Rml::String>("data-name","");
        if(!selector.empty())for(const auto& rule:active->layouts){
            if(rule.document!=name || rule.selector!=selector || !enabled.at(rule.key))continue;
            for(const auto& [key,value]:rule.properties){
                const auto id=Rml::StyleSheetSpecification::GetPropertyId(key);
                const auto* before=el.GetLocalProperty(id);
                std::optional<Rml::Property> prior;
                if(before)prior=*before;
                if(!el.SetProperty(key,value))throw std::runtime_error("invalid layer property");
                const auto* current=el.GetLocalProperty(id);
                if(!current)throw std::runtime_error("missing layout property");
                applied.push_back({el.GetObserverPtr(),id,std::move(prior),*current});
            }
            std::clog<<"presentation layout document="<<name<<" control="<<selector<<std::endl;
        }
        for(int i=0;i<el.GetNumChildren();++i)bind(*el.GetChild(i),name);
    }
    void refresh(){
        if(active->layouts.empty())return;
        std::erase_if(seen,[](const auto& doc){return !doc;});
        std::erase_if(applied,[](const auto& a){return !a.element;});
        // Native page updates can reset layout between frames. Retain
        // the latest native value for restoration instead of a stale rect.
        for(auto& a:applied){
            const auto* current=a.element->GetLocalProperty(a.property);
            if(current && *current==a.installed)continue;
            if(current)a.prior=*current;
            else a.prior.reset();
            a.element->SetProperty(a.property,a.installed);
        }
        for(int i=0;i<ctx.GetNumDocuments();++i){
            auto* doc=ctx.GetDocument(i);
            if(!doc || std::find(seen.begin(),seen.end(),doc)!=seen.end())continue;
            seen.push_back(doc->GetObserverPtr());
            const auto& url=doc->GetSourceURL();
            const auto name=pp::fold(url.substr(url.find_last_of("/\\")+1));
            if(std::any_of(active->layouts.begin(),active->layouts.end(),[&](const auto& s){return s.document==name;}))bind(*doc,name);
        }
    }
    void layout(){
        const auto dim=ctx.GetDimensions();
        if(dim.x<=0 || dim.y<=0 || (dim.x==width && dim.y==height))return;
        width=dim.x;height=dim.y;
        const auto scale=std::min(width/800.f,height/600.f);
        for(std::size_t i=0;i<documents.size();++i)if(documents[i]){
            for(const auto& c:active->layers[i].controls){
                auto* el=documents[i]->GetElementById(c.id);
                if(!el)throw std::runtime_error("missing RML layer control");
                auto set=[&](const char* property,float value){el->SetProperty(property,std::to_string(value)+"px");};
                set("left",(width-800.f*scale)*.5f+c.rect[0]*scale);
                set("top",(height-600.f*scale)*.5f+c.rect[1]*scale);
                set("width",c.rect[2]*scale);set("height",c.rect[3]*scale);
                set("font-size",c.font*scale);set("line-height",c.rect[3]*scale);
            }
        }
    }
public:
    explicit Layers(Rml::Context& context):ctx(context){tick(false);}
    ~Layers() override{clear();}
    bool tick(bool show)override{
        try{
            if(!revision || *revision!=mods::contentRevision){
                clear();revision=mods::contentRevision;load();
            }
            if(!active)return false;
            refresh();layout();
            if(show!=visible){
                held=nullptr;visible=show;
                for(auto& entry:documents)if(entry){
                    auto* doc=static_cast<Rml::ElementDocument*>(entry.get());
                    if(show)doc->Show(Rml::ModalFlag::None,Rml::FocusFlag::None);
                    else doc->Hide();
                }
            }
            return !documents.empty();
        }catch(const std::exception& e){
            std::clog<<"presentation disabled: "<<e.what()<<std::endl;clear();return false;
        }
    }
    bool pointer(float x,float y,bool down,const mods::ui::Action& invoke)override{
        if(!visible || !active || revision!=mods::contentRevision){held=nullptr;return false;}
        const auto* previous=held;held=nullptr;
        for(auto l=active->layers.rbegin();l!=active->layers.rend();++l)
            for(auto c=l->controls.rbegin();c!=l->controls.rend();++c){
                const auto& b=c->rect;
                if((c->action.empty() && c->toggle.empty()) || !(x>=b[0] && y>=b[1] && x<b[0]+b[2] && y<b[1]+b[3]))continue;
                if(down)held=&*c;
                else if(previous==&*c && !c->toggle.empty()){
                    restore();
                    enabled[c->toggle]=!enabled[c->toggle];
                    std::clog<<"presentation layout toggle key="<<c->toggle<<" enabled="<<enabled[c->toggle]<<std::endl;
                }else if(previous==&*c){
                    invoke(l->owner,c->action,c->value);
                    std::clog<<"presentation action dispatched owner="<<l->owner<<" method="<<c->action<<std::endl;
                }
                return true;
            }
        return false;
    }
};
}
std::unique_ptr<PackLayers> MakePackLayers(Rml::Context& context){return std::make_unique<Layers>(context);}
}
