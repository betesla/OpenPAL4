#pragma once
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include "../../third_party/tinyxml-2.5.3/tinyxml.h"
#include <array>
#include <cmath>
#include <fstream>
namespace pal4::rmlui::test {
struct OverlayAlphaOracle {
    std::array<float,4> rect{};std::array<float,2> opaque{},transparent{};
    std::array<std::string,4> hits;std::string targets;std::array<std::vector<std::string>,3> gestures;
};
inline OverlayAlphaOracle ReadOverlayAlpha(NativeCeguiUiSession& ui,unsigned address,std::vector<std::string>& events,const std::filesystem::path& output){
    using pal4::detail::Export;OverlayAlphaOracle result;auto* button=reinterpret_cast<void*>(address);const auto base=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");auto* system=reinterpret_cast<void*>(ui.SystemAddress());
    const auto move=Export<bool (__thiscall*)(void*,float,float)>(base,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z");
    const auto down=Export<bool (__thiscall*)(void*,unsigned)>(base,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z"),up=Export<bool (__thiscall*)(void*,unsigned)>(base,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto hit=Export<bool (__thiscall*)(const void*,const pal4::CeguiPoint*)>(look,"?isHit@OLButton@CEGUI@@UBE_NABVVector2@2@@Z");
    const auto enabled=Export<void (__thiscall*)(void*,bool)>(base,"?setEnabled@Window@CEGUI@@QAEX_N@Z");
    const auto target=Export<void* (__thiscall*)(const void*,const pal4::CeguiPoint*)>(base,"?getTargetWindow@System@CEGUI@@ABEPAVWindow@2@ABVVector2@2@@Z");
    const auto alpha=Export<bool (__thiscall*)(const void*,const pal4::CeguiPoint*)>(base,"?pixelAlphaTest@Image@CEGUI@@QBE_NABVVector2@2@@Z");
    std::array<const void*,3> images{};unsigned k{};for(const char* name:{"?NormalImage@OLButton@CEGUI@@QBEPBVImage@2@XZ","?HoverImage@OLButton@CEGUI@@QBEPBVImage@2@XZ","?PushedImage@OLButton@CEGUI@@QBEPBVImage@2@XZ"})images[k++]=Export<const void* (__thiscall*)(const void*)>(look,name)(button);
    const auto origin=NativeCeguiWindowPointerEvents(base).AbsolutePosition(address);const auto w=*reinterpret_cast<const float*>(address+268),h=*reinterpret_cast<const float*>(address+272);result.rect={origin.x,origin.y,w,h};
    bool opaque{},transparent{};for(int y=0;y<int(h);++y)for(int x=0;x<int(w);++x){const CeguiPoint local{(x+.25f)/w,(y+.25f)/h};bool solid=true,empty=true;for(auto* image:images){if(!image)throw std::runtime_error("original Help image missing");const auto clear=alpha(image,&local);solid&=!clear;empty&=clear;}if(solid&&!opaque){result.opaque={origin.x+x+.25f,origin.y+y+.25f};opaque=true;}if(empty&&!transparent){result.transparent={origin.x+x+.25f,origin.y+y+.25f};transparent=true;}}
    if(!opaque||!transparent)throw std::runtime_error("original Help needs stable opaque and transparent samples");
    const auto reset=[&]{(void)up(system,0);(void)move(system,799,599);enabled(button,true);};
    for(unsigned state=0;state<4;++state){reset();if(state==1||state==2)(void)move(system,result.opaque[0],result.opaque[1]);if(state==2)(void)down(system,0);if(state==3)enabled(button,false);
        for(int y=-1;y<=int(h);++y)for(int x=-1;x<=int(w);++x){const CeguiPoint point{origin.x+x+.25f,origin.y+y+.25f};result.hits[state]+=hit(button,&point)?'1':'0';if(state==0)result.targets+=target(system,&point)==button?'1':'0';}
    }reset();
    for(unsigned i=0;i<3;++i){events.clear();const auto start=i==1?result.opaque:result.transparent,end=i==2?result.opaque:result.transparent;(void)move(system,start[0],start[1]);(void)down(system,0);(void)move(system,end[0],end[1]);(void)up(system,0);result.gestures[i]=events;}
    reset();events.clear();std::ofstream gestures(output/"help-alpha-gestures.json");gestures<<"{\"rect\":["<<origin.x<<','<<origin.y<<','<<w<<','<<h<<"],\"opaque\":["<<result.opaque[0]<<','<<result.opaque[1]<<"],\"transparent\":["<<result.transparent[0]<<','<<result.transparent[1]<<"],\"original_gesture_event_counts\":["<<result.gestures[0].size()<<','<<result.gestures[1].size()<<','<<result.gestures[2].size()<<"]}";if(!gestures)throw std::runtime_error("Help gesture evidence");std::ofstream f(output/"original-help-alpha.txt");f<<w<<' '<<h<<'\n';for(const auto& bits:result.hits)f<<bits<<'\n';f<<result.targets<<'\n';if(!f)throw std::runtime_error("original Help alpha evidence");return result;
}
inline void ValidateOverlayAlpha(portable::SystemOverlayView& view,portable::UiReader reader,const OverlayAlphaOracle& reference,const std::filesystem::path& output){
    if(!view.Snapshot().presented[0])throw std::runtime_error("Help alpha validation requires presented source page");const auto r=view.Rectangle(portable::SystemOverlayPanel::info);for(unsigned i=0;i<4;++i)if(std::abs(r[i]-reference.rect[i])>.02f)throw std::runtime_error("Help precise source geometry differs");
    portable::DialogAssets assets(reader);const auto bytes=assets.Read("layouts/gameInfo.xml");TiXmlDocument xml;xml.Parse(std::string(bytes.begin(),bytes.end()).c_str());if(xml.Error()||!xml.RootElement())throw std::runtime_error("Help alpha test source XML");std::map<std::string,std::string> properties;
    std::function<void(const TiXmlElement*)> visit=[&](const TiXmlElement* n){for(;n;n=n->NextSiblingElement("Window")){if(n->Attribute("Name")&&std::string_view(n->Attribute("Name"))=="btnHelp")for(const auto* p=n->FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))if(p->Attribute("Name")&&p->Attribute("Value"))properties[p->Attribute("Name")]=p->Attribute("Value");visit(n->FirstChildElement("Window"));}};visit(xml.RootElement()->FirstChildElement("Window"));
    const char* keys[]{"olNormalImage","olHighlightImage","olPushedImage","olDisabledImage"};std::ofstream masks(output/"modern-help-alpha.txt");masks<<r[2]<<' '<<r[3]<<'\n';
    for(unsigned state=0;state<4;++state){const auto& ref=properties.at(keys[state]);const auto split=ref.find(" image:");const auto image=portable::ResolveTutorialImage(assets,ref.substr(4,split-4),ref.substr(split+7));const auto pixels=ReadOriginalImage(reader,OriginalImageUri(image));std::string bits;for(int y=-1;y<=int(r[3]);++y)for(int x=-1;x<=int(r[2]);++x)bits+=OriginalImageAlphaHit(pixels,(x+.25f)/r[2],(y+.25f)/r[3])?'1':'0';if(bits!=reference.hits[state])throw std::runtime_error("Help original DLL mask differs for image state "+std::to_string(state));masks<<bits<<'\n';}
    std::ofstream view_masks(output/"view-help-alpha.txt");
    for(unsigned state=0;state<3;++state){view.PointerCancel();view.PointerMove(799,599);if(state) view.PointerMove(reference.opaque[0],reference.opaque[1]);if(state==2)view.PointerDown();std::string bits;for(int y=-1;y<=int(r[3]);++y)for(int x=-1;x<=int(r[2]);++x)bits+=view.Hit(r[0]+x+.25f,r[1]+y+.25f)?'1':'0';view_masks<<bits<<'\n';if(bits!=reference.hits[state])throw std::runtime_error("Help view hit differs in original state "+std::to_string(state));if(state==0){if(bits!=reference.targets)throw std::runtime_error("Help target-window mask differs");masks<<bits<<'\n';}}
    view.PointerCancel();view.PointerMove(400,300);if(!masks)throw std::runtime_error("modern Help alpha evidence");
}
}
