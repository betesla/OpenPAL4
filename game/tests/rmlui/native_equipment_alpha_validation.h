#pragma once
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include "../../third_party/tinyxml-2.5.3/tinyxml.h"

inline void EquipmentAlphaValidation(pal4::portable::InventoryPageView& view,pal4::portable::UiReader reader,const std::filesystem::path& output){
    pal4::portable::DialogAssets assets(reader);const auto source=assets.Read("layouts/EquipmentWindow.xml");
    TiXmlDocument xml;xml.Parse(std::string(source.begin(),source.end()).c_str());
    if(xml.Error()||!xml.RootElement())throw std::runtime_error("Equipment alpha source XML");
    std::ofstream masks(output/"precise-masks.json");masks<<'[';bool comma{};
    std::function<void(const TiXmlElement*)> visit=[&](const TiXmlElement* node){for(;node;node=node->NextSiblingElement("Window")){
        const auto* name=node->Attribute("Name");if(name&&std::string_view(name).starts_with("BtnEquipmentClass")){
            for(const auto* property=node->FirstChildElement("Property");property;property=property->NextSiblingElement("Property")){
                const auto* key=property->Attribute("Name");if(!key)continue;const std::string_view prop=key;
                if(prop!="olNormalImage"&&prop!="olHighlightImage"&&prop!="olPushedImage"&&prop!="olDisabledImage")continue;
                const std::string ref=property->Attribute("Value");const auto split=ref.find(" image:");
                const auto image=pal4::portable::ResolveTutorialImage(assets,ref.substr(4,split-4),ref.substr(split+7));
                const auto pixels=pal4::rmlui::ReadOriginalImage(reader,pal4::rmlui::OriginalImageUri(image));
                if(comma)masks<<',';comma=true;masks<<"{\"control\":\""<<name<<"\",\"property\":\""<<key<<"\",\"hits\":\"";
                for(int y=-1;y<=65;++y)for(int x=-1;x<=65;++x)masks<<(pal4::rmlui::OriginalImageAlphaHit(pixels,(x+.25f)/65,(y+.25f)/65)?'1':'0');
                masks<<"\"}";
            }
        }
        visit(node->FirstChildElement("Window"));
    }};visit(xml.RootElement()->FirstChildElement("Window"));masks<<']';
    view.PointerCancel();std::ofstream targets(output/"precise-targets.txt");
    for(unsigned i=0;i<6;++i){const auto r=view.Rectangle("BtnEquipmentClass"+std::to_string(i));
        for(int y=-1;y<=65;++y)for(int x=-1;x<=65;++x){const auto hit=view.HitControl(r[0]+x+.25f,r[1]+y+.25f);targets<<(hit.starts_with("BtnEquipmentClass")?hit.back():'-');}
    }
    if(!masks||!targets)throw std::runtime_error("Equipment alpha validation receipt");
}
