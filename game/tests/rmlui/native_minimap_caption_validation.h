#pragma once
#include "ui/game/native_minimap_renderer.h"
#include "core/scene/minimap_icon_object.h"
#include "core/scene/minimap_manager.h"
#include "core/scene/minimap_texture_state.h"
#include <cstring>

namespace pal4::rmlui::test {
// Exercise the actual native manager/collection/icon drawing chain. This is
// a numeric fixture, not proof that every game's scene marker is enumerated.
template<class Capture>
void ValidateNativeMinimapCaptions(portable::DrawOverlayView& view,RwCamera* camera,Capture capture){
    const auto check=[](bool ok){if(!ok)throw std::runtime_error("native minimap caption contract");};
    const auto address=[](const auto* p){return reinterpret_cast<std::uint32_t>(p);};
    struct Icons final:IMinimapIconRuntime {
        MinimapIconState& Access(std::uint32_t a)override{return *reinterpret_cast<MinimapIconState*>(a);}
        std::uint32_t ReadDword(std::uint32_t a)override{return *reinterpret_cast<const std::uint32_t*>(a);}
        void ConstructString(std::uint32_t)override{throw std::logic_error("unexpected icon allocation");}
        int CleanupString(std::uint32_t)override{throw std::logic_error("unexpected icon cleanup");}
        void InitializeString(std::uint32_t,std::string_view)override{throw std::logic_error("unexpected icon string mutation");}
        int DestroyTexture(std::uint32_t)override{throw std::logic_error("unexpected icon texture mutation");}
        void ProcessPackageScripts()override{throw std::logic_error("unexpected icon reload");}
        void CleanupPackageScripts()override{throw std::logic_error("unexpected icon reload cleanup");}
        std::uint32_t LookupTexture(std::string_view)override{throw std::logic_error("unexpected icon lookup");}
        int Free(std::uint32_t)override{throw std::logic_error("unexpected icon free");}
    } icons;
    struct Upload final:IMinimapRasterUpload {
        void SetRasterFromImage(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected map upload");}
    } upload;
    auto* image=RwImageCreate(16,16,32);check(image&&RwImageAllocatePixels(image));
    std::memset(RwImageGetPixels(image),0,std::size_t(RwImageGetStride(image))*16);
    auto* raster=RwRasterCreate(16,16,32,rwRASTERTYPETEXTURE|rwRASTERFORMAT8888);
    check(raster&&RwRasterSetFromImage(raster,image));RwImageDestroy(image);
    auto* texture=RwTextureCreate(raster);check(texture!=nullptr);
    struct TextureOwner {RwTexture* value;~TextureOwner(){RwTextureDestroy(value);}} owned{texture};
    std::array<MinimapIconState,6> states{};
    std::array<std::uint32_t,6> pointers{};
    for(unsigned i=0;i<states.size();++i){
        auto& s=states[i];s.WriteDword(0,255);s.WriteDword(0x20,address(texture));
        s.WriteDword(0x24,30+i*18);s.WriteDword(0x28,40);
        s.WriteDword(0x2c,16);s.WriteDword(0x30,16);pointers[i]=address(&s);
    }
    std::array<std::uint32_t,5> group{1,0,address(pointers.data()),address(pointers.data()+pointers.size()),address(pointers.data()+pointers.size())};
    MinimapTextureRecord record;record.region={10,20,180,100};record.texture=address(texture);
    MinimapTextureState map_texture(record);
    MinimapManagerObjectState manager;manager.WriteDword(4,address(group.data()));manager.WriteDword(8,address(group.data()+group.size()));
    manager.WriteDword(0x28,address(&map_texture));manager.WriteDword(0x2c,100);manager.WriteDword(0x30,350);
    manager.WriteDword(0x34,180);manager.WriteDword(0x38,100);manager.Bytes()[0x54]=1;manager.Bytes()[0x55]=255;
    const std::array<unsigned,5> variants{2,5,6,7,9};
    const MinimapCaptionResolver resolve=[&](std::uint32_t icon)->std::optional<UiOverlayCaption>{
        for(unsigned i=0;i<variants.size();++i)if(icon==pointers[i])return UiOverlayCaption{UiOverlayCaption::Kind::minimap_service,variants[i],UiOverlayCaption::Space::physical};
        return {};
    };
    const auto before=states;
    view.Clear();capture("native-minimap-services",[&]{DrawNativeMinimap(address(&manager),address(&camera),icons,upload,&view,resolve);});
    const auto pending=view.Snapshot().pending;check(pending.size()==5);
    for(unsigned i=0;i<variants.size();++i){
        const auto& p=pending[i];const float x=120.f+18*i;
        check(p.caption==UiOverlayCaption{UiOverlayCaption::Kind::minimap_service,variants[i],UiOverlayCaption::Space::physical});
        check(p.rectangle==portable::OverlayRectangle{x,370,x+16,386}&&p.alpha==1);
        check(states[i].Bytes()==before[i].Bytes());
    }
    states[0].WriteDword(0x24,0); // Outside the map: original containment rejects it.
    view.Clear();capture("native-minimap-clipped",[&]{DrawNativeMinimap(address(&manager),address(&camera),icons,upload,&view,resolve);});
    check(view.Snapshot().pending.size()==4);
    states[0].WriteDword(0x24,12); // Inside but close to edge: original fade applies.
    view.Clear();capture("native-minimap-edge-fade",[&]{DrawNativeMinimap(address(&manager),address(&camera),icons,upload,&view,resolve);});
    const auto faded=view.Snapshot().pending;check(faded.size()==5&&faded[0].alpha>0&&faded[0].alpha<1);
    manager.Bytes()[0x54]=0;
    view.Clear();capture("native-minimap-hidden",[&]{DrawNativeMinimap(address(&manager),address(&camera),icons,upload,&view,resolve);});
    check(!view.Pending());
}
}
