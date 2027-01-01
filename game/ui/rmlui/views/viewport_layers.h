#pragma once
#include "core/session/quality_policy.h"
#include <RmlUi/Core.h>
#include <unordered_map>

namespace pal4::rmlui::detail {
// Keep original hit targets, event listeners and keyboard focus. Only edit
// properties and immediate sprite children owned by the named control.
inline void ViewProperty(Rml::Element& e,const char* name,const std::string& value,bool enable){
    const std::string backup=std::string("data-viewport-old-")+name;
    if(enable){
        if(!e.HasAttribute(backup)){
            const auto* p=e.GetLocalProperty(name);
            e.SetAttribute(backup,p?p->ToString():Rml::String{});
        }
        e.SetProperty(name,value);
    }else if(e.HasAttribute(backup)){
        const auto old=e.GetAttribute<Rml::String>(backup,"");
        if(old.empty())e.RemoveProperty(name);else e.SetProperty(name,old);
        e.RemoveAttribute(backup);
    }
}
inline void ApplyViewRect(Rml::Element& e,const std::array<float,4>& box,bool on){
    const char* fields[]={"left","top","width","height"};
    for(unsigned i=0;i<4;++i)ViewProperty(e,fields[i],std::to_string(box[i])+"dp",on);
    for(auto k:{"margin-left","margin-right","margin-top","margin-bottom"})ViewProperty(e,k,"0dp",on);
    for(auto k:{"right","bottom"})ViewProperty(e,k,"auto",on);
}
inline void ViewBox(Rml::Element& e,const portable::quality::Placement& r,float padding,bool on){
    ApplyViewRect(e,r.resolve(padding),on);
}
inline void ViewSkin(Rml::ElementDocument& doc,Rml::Element& e,const portable::quality::Placement& rule,bool on){
    if(rule.skins.empty())return;
    auto missing=rule.skins;
    bool composite=false;
    for(int i=e.GetNumChildren();i-->0;){
        auto* child=e.GetChild(i);
        if(child->HasAttribute("data-name"))continue;
        if(child->HasAttribute("data-viewport-sprite")){e.RemoveChild(child);continue;}
        if(child->GetTagName()!="img"){
            if(child->IsClassSet("sprite"))for(const auto& [state,path]:rule.skins)
                if(child->IsClassSet(state))ViewProperty(*child,"display","none",on);
            continue;
        }
        if(!child->IsClassSet("sprite")){
            if(rule.skins.contains("normal")){ViewProperty(*child,"display","none",on);composite=true;}
            continue;
        }
        for(const auto& [state,path]:rule.skins)if(child->IsClassSet(state)){
            if(on){
                if(!child->HasAttribute("data-viewport-src"))
                    child->SetAttribute("data-viewport-src",child->GetAttribute<Rml::String>("src",""));
                child->SetAttribute("src",path);
            }else if(child->HasAttribute("data-viewport-src")){
                child->SetAttribute("src",child->GetAttribute<Rml::String>("data-viewport-src",""));
                child->RemoveAttribute("data-viewport-src");
            }
            missing.erase(state);
        }
    }
    if(composite)for(int i=0;i<e.GetNumChildren();++i)
        if(e.GetChild(i)->IsClassSet("content"))ViewProperty(*e.GetChild(i),"display","none",on);
    if(on)for(const auto& [state,path]:missing){
        auto image=doc.CreateElement("img");
        image->SetClassNames("sprite "+state);
        image->SetAttribute("src",path);
        image->SetAttribute("data-viewport-sprite",1);
        e.InsertBefore(std::move(image),e.GetFirstChild());
    }
}
inline void ApplyView(Rml::ElementDocument& doc,Rml::Element& canvas,
                      const std::unordered_map<std::string,Rml::Element*>& controls,int width,int height){
    const auto* p=portable::quality::active;
    if(!p||p->viewport.pages.empty())return;
    const auto& view=p->viewport;
    const bool on=view.matches(width,height);
    view.applied=on;
    const auto it=view.pages.find(canvas.GetAttribute<Rml::String>("data-viewport-page",""));
    if(it==view.pages.end())return;
    if(!on&&!canvas.HasAttribute("data-viewport-width"))return;
    if(on){
        if(canvas.GetAttribute<int>("data-viewport-width",0)==width&&canvas.GetAttribute<int>("data-viewport-height",0)==height)return;
        canvas.SetAttribute("data-viewport-width",width);
        canvas.SetAttribute("data-viewport-height",height);
    }else canvas.RemoveAttribute("data-viewport-width");
    const float padding=std::max(0.f,(float(width)*600.f/float(height)-800.f)*.5f);
    for(const auto& rule:it->second){
        const auto pos=controls.find(rule.under.empty()?rule.name:rule.under);
        if(pos==controls.end())continue;
        auto& e=*pos->second;
        if(rule.under.empty()){
            if(!rule.responsive.empty()){
                ApplyViewRect(e,rule.responsive.front().resolve(width,height),on);
                // A screen-docked root can legitimately be authored at local
                // Y=0; its docking is supplied by the native template, not XML.
                if(e.IsClassSet("screen-bottom-left")){
                    ViewProperty(e,"top","auto",on);
                    ViewProperty(e,"bottom","0dp",on);
                }
            }
            else ViewBox(e,rule,padding,on);
            ViewSkin(doc,e,rule,on);
            continue;
        }
        // A new decorative slice cannot impersonate a window or consume input.
        for(int i=0;i<e.GetNumChildren();++i){
            auto* c=e.GetChild(i);
            if(c->GetAttribute<Rml::String>("data-viewport-extra","")==rule.name){e.RemoveChild(c);break;}
        }
        if(!on)continue;
        Rml::Element* before=nullptr;
        for(int i=0;i<e.GetNumChildren();++i)if(e.GetChild(i)->HasAttribute("data-name")){before=e.GetChild(i);break;}
        auto box=rule.responsive.empty()?rule.resolve(padding):rule.responsive.front().resolve(width,height);
        const bool clipped=rule.responsive.size()==2;
        std::array<float,4> clip{};
        if(clipped){
            clip=rule.responsive[1].resolve(width,height);
            box[0]-=clip[0];box[1]-=clip[1];
            if(box[0]>=clip[2]||box[1]>=clip[3]||box[0]+box[2]<=0||box[1]+box[3]<=0)continue;
        }
        auto image=doc.CreateElement("img");
        image->SetAttribute("src",rule.skins.at("normal"));
        image->SetProperty("position","absolute");
        image->SetProperty("pointer-events","none");
        ApplyViewRect(*image,box,true);
        if(clipped){
            // Arbitrary artwork stays non-interactive. Do not clip original
            // controls (or siblings) just to mask an inserted decorative tile.
            auto group=doc.CreateElement("div");
            group->SetAttribute("data-viewport-extra",rule.name);
            group->SetProperty("position","absolute");
            group->SetProperty("pointer-events","none");
            group->SetProperty("overflow","hidden");
            ApplyViewRect(*group,clip,true);
            group->AppendChild(std::move(image));
            e.InsertBefore(std::move(group),before);
        }else{
            image->SetAttribute("data-viewport-extra",rule.name);
            e.InsertBefore(std::move(image),before);
        }
    }
}
}
