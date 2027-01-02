#pragma once
#include "core/mods/frame_controls.h"
#include "ui/rmlui/host/context_geometry.h"
#include <RmlUi/Core.h>

namespace pal4::rmlui::layers {
using mods::controls::Layer;
inline Layer Classify(std::string_view url){
    const auto start=url.find_last_of("/\\");
    if(start!=url.npos)url.remove_prefix(start+1);
    std::string name(url);
    for(auto& c:name)if(c>='A' && c<='Z')c=char(c-'A'+'a');
    if(name=="combatactionconsolewindow.rml")return Layer::CombatCommands;
    if(name=="combatmagicselectwindow.rml" || name=="combatstuntselectwindow.rml" ||
       name=="combatpropertyselectwindow.rml")return Layer::CombatSelection;
    if(name=="combatendingwindow.rml")return Layer::Results;
    return Layer::Interface;
}
inline bool Cursor(Rml::Context& context){
    if(!mods::controls::mask)return true;
    if(!mods::controls::visible(Layer::MenuPointer))return false;
    for(int i=0;i<context.GetNumDocuments();++i){
        const auto* doc=context.GetDocument(i);
        if(!doc || !doc->IsVisible())continue;
        const auto layer=Classify(doc->GetSourceURL());
        if((layer==Layer::CombatCommands || layer==Layer::CombatSelection) && mods::controls::visible(layer))
            return true;
    }
    return false;
}

// All pages share ONE Rml context. Hiding a page by SetPresented(false) would
// close the live input owner; visibility:hidden can invoke Rml Element::Blur.
// Instead mask unrelated documents only while submitting the retained layers.
inline void Render(Rml::Context& context){
    namespace ctl=mods::controls;
    if(!ctl::mask){RenderUiContext(context);return;}
    if(!ctl::visible(Layer::CombatCommands) && !ctl::visible(Layer::CombatSelection) &&
       !ctl::visible(Layer::Results))return;
    struct Restore {
        struct Entry {Rml::ElementDocument* doc;std::optional<Rml::Property> opacity;};
        std::vector<Entry> items;
        ~Restore(){
            for(auto& item:items){
                if(item.opacity)item.doc->SetProperty(Rml::PropertyId::Opacity,*item.opacity);
                else item.doc->RemoveProperty(Rml::PropertyId::Opacity);
                item.doc->UpdateDocument();
            }
        }
    } saved;
    bool draw=false;
    for(int i=0;i<context.GetNumDocuments();++i){
        auto* doc=context.GetDocument(i);
        if(!doc || !doc->IsVisible())continue;
        if(ctl::visible(Classify(doc->GetSourceURL()))){draw=true;continue;}
        const auto* prior=doc->GetLocalProperty(Rml::PropertyId::Opacity);
        saved.items.push_back({doc,prior?std::optional<Rml::Property>(*prior):std::nullopt});
    }
    if(!draw){saved.items.clear();return;}
    for(auto& item:saved.items){
        item.doc->SetProperty("opacity","0");
        item.doc->UpdateDocument();
    }
    const ctl::Submission selected(true);
    RenderUiContext(context);
}
} // namespace pal4::rmlui::layers
