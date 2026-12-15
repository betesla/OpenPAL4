#include "ui/rmlui/views/viewport.h"
#include "system_options_panel.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include <RmlUi/Core.h>
#include <tinyxml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
std::string BoxStyle(float x,float y,float w,float h){return "position:absolute;left:"+std::to_string(x)+"dp;top:"+std::to_string(y)+"dp;width:"+std::to_string(w)+"dp;height:"+std::to_string(h)+"dp;pointer-events:none;";}
}
SystemOptionsPanel::SystemOptionsPanel(Rml::Context& context,Session& session,portable::DialogAssets& assets,portable::SystemMenuSnapshot& state):context_(context),session_(session),assets_(assets),state_(state){
    const auto bytes=assets.Read("layouts/SystemSetting.xml");TiXmlDocument xml;xml.Parse(std::string(bytes.begin(),bytes.end()).c_str());if(xml.Error()||!xml.RootElement())throw std::runtime_error("invalid original SystemSetting XML");
    std::array<bool,2> found{};
    std::function<void(const TiXmlElement&)> visit=[&](const TiXmlElement& node){
        const auto* name=node.Attribute("Name");for(unsigned i=0;name&&i<2;++i)if(std::string_view(name)==SystemSliderNames[i]){
            const auto image=[&](const char* property){for(auto* p=node.FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))if(p->Attribute("Name")&&std::string_view(p->Attribute("Name"))==property){
                const std::string value=p->Attribute("Value");const auto split=value.find(" image:");if(!value.starts_with("set:")||split==value.npos)break;
                return portable::ResolveTutorialImage(assets_,value.substr(4,split-4),value.substr(split+7));}
                throw std::runtime_error("original system slider skin missing");};
            skins_[i]={image("olContainerImage"),image("olxThumbNormalImage"),image("olxThumbHighlightImage")};found[i]=true;
        }
        for(auto* child=node.FirstChildElement("Window");child;child=child->NextSiblingElement("Window"))visit(*child);
    };if(auto* root=xml.RootElement()->FirstChildElement("Window"))visit(*root);
    if(!found[0]||!found[1])throw std::runtime_error("original system sliders missing");
}
void SystemOptionsPanel::Bind(std::function<void(unsigned,float,bool)> callback){changed_=std::move(callback);}
void SystemOptionsPanel::Open(){for(auto name:SystemSliderNames)session_.UseManualControl("system",name);dirty_=true;}
std::array<float,4> SystemOptionsPanel::Box(unsigned index){context_.Update();auto& e=session_.Element("system",SystemSliderNames.at(index));const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border);const auto size=e.GetBox().GetSize(Rml::BoxArea::Border);return {p.x,p.y,size.x,size.y};}
std::array<float,4> SystemOptionsPanel::DesignBox(unsigned index){auto box=Box(index);const auto size=context_.GetDimensions();return UiViewport(size.x,size.y).ToSourceRectangle(box[0],box[1],box[2],box[3]);}
float SystemOptionsPanel::ThumbLeft(unsigned i){const auto box=DesignBox(i);return std::floor(std::max(0.f,box[2]-skins_[i].normal.logical_width)*(1.f-state_.slider_values[i])+.5f);}
std::array<float,4> SystemOptionsPanel::Thumb(unsigned i){const auto box=DesignBox(i);return {box[0]+ThumbLeft(i),box[1],float(skins_[i].normal.logical_width),float(skins_[i].normal.logical_height)};}
void SystemOptionsPanel::Build(){if(!dirty_||!state_.document_open)return;for(unsigned i=0;i<2;++i){const auto box=DesignBox(i);const auto& skin=skins_[i];
        const auto& thumb=(state_.slider_highlighted[i]||hot_==int(i)||drag_==int(i))?skin.highlight:skin.normal;
        // Original source stores 1 - volume; its transparent container and
        // baked track supply no filled region. Fill the thumb's travel from
        // the left endpoint, underneath the original thumb, without rescaling it.
        const float travel=std::max(0.f,box[2]-skin.normal.logical_width);
        const float filled=travel*(1.f-std::clamp(state_.slider_values[i],0.f,1.f));
        session_.Element("system",SystemSliderNames[i]).SetInnerRML("<img src=\""+OriginalImageUri(skin.container)+"\" style=\""+BoxStyle(0,0,box[2],box[3])+"\"/><div class=\"system-slider-fill\" style=\""+BoxStyle(skin.normal.logical_width*.5f,box[3]*.5f-3.f,filled,6.f)+"background-color:#3acbb5d0;\"></div><img src=\""+OriginalImageUri(thumb)+"\" style=\""+BoxStyle(ThumbLeft(i),0,thumb.logical_width,thumb.logical_height)+"\"/>");
    }dirty_=false;}
void SystemOptionsPanel::Change(unsigned i,float value){value=std::clamp(value,0.f,1.f);if(value==state_.slider_values[i])return;dirty_=true;if(changed_){const auto callback=changed_;callback(i,value,false);}else state_.slider_values[i]=value;}
void SystemOptionsPanel::Move(float x,float y){x_=x;y_=y;if(!state_.options)return;
    if(drag_>=0){const auto box=DesignBox(unsigned(drag_));const auto range=box[2]-skins_[drag_].normal.logical_width;if(range>0)Change(unsigned(drag_),1.f-(x-box[0]-drag_offset_)/range);}
    int hot=-1;for(unsigned i=0;i<2;++i){const auto box=DesignBox(i);const auto left=box[0]+ThumbLeft(i);if(x>=left&&x<left+skins_[i].normal.logical_width&&y>=box[1]&&y<box[1]+box[3])hot=int(i);}
    if(hot!=hot_){hot_=hot;dirty_=true;}}
bool SystemOptionsPanel::Down(){if(!state_.options)return false;for(unsigned i=0;i<2;++i){const auto box=DesignBox(i);if(x_>=box[0]&&x_<box[0]+box[2]&&y_>=box[1]&&y_<box[1]+box[3]){
            const auto left=box[0]+ThumbLeft(i);if(x_>=left&&x_<left+skins_[i].normal.logical_width){drag_=int(i);drag_offset_=x_-left;dirty_=true;}
            else Change(i,state_.slider_values[i]+(x_<left?.01f:-.01f));return true;}}
    return false;}
bool SystemOptionsPanel::Up(){if(drag_<0)return false;const auto index=unsigned(drag_);drag_=-1;dirty_=true;if(changed_){const auto callback=changed_;callback(index,state_.slider_values[index],true);}return true;}
void SystemOptionsPanel::Cancel(){drag_=-1;hot_=-1;dirty_=true;}
}
