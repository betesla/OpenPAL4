#include "rmlui_combat_actor_overlay.h"
#include "core/mods/frame_controls.h"
#include "ui/game/draw_overlay_view.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "core/objects/object_memory.h"
#include "ui/game/native_ui_text_image_activities.h"
#include "ui/game/ui_text_image_overlay.h"
#include <utility>
#include <bit>
#include <map>
#include <stdexcept>
#include <string>

namespace pal4::sdl_game {
namespace {
void Require(bool value,const char* error){if(!value)throw std::logic_error(error);}
portable::OverlayRectangle Rect(const UiOverlayRect& value){return {value.left,value.top,value.right,value.bottom};}

class RmlCombatActorOverlay final : public ICombatActorOverlay,private IUiTextImageOverlayRuntime {
    portable::ObjectMemory& memory;
    std::shared_ptr<portable::DrawOverlayView> view;
    NativeUiTextImageActivities activity;
    bool rendering{},source_canvas{};
    std::map<std::uint32_t,std::u32string> names;
    std::map<std::uint32_t,std::string> texts;
    std::map<std::uint32_t,std::string> fonts;
    std::map<std::uint32_t,std::pair<std::string,std::string>> images;
    std::uint32_t next_name{1},next_text{0x80000000u},next_font{0xf0000000u},next_image{0xf1000000u};
public:
    RmlCombatActorOverlay(portable::ObjectMemory& m,std::shared_ptr<portable::DrawOverlayView> overlay,bool source)
        :memory(m),view(std::move(overlay)),activity(*this,[this](std::uint32_t address){(void)memory.Free(address);}),source_canvas(source) {
        if(!view)throw std::invalid_argument("Combat actor overlay requires a live draw view");
    }
    IUiTextImageOverlayRuntime& Overlay() override {return *this;}
    IAnimationEventQueueActivityRuntime& Activities() override {return activity;}
    bool RequiresDeviceResume() const noexcept override {return false;}
    void Render(const std::function<void()>& dispatch) override {
        if(!dispatch || rendering || view->Pending())
            throw std::logic_error("Combat actor overlay requires an idle batch and live dispatch");
        rendering=true;
        struct Finish {
            RmlCombatActorOverlay& owner;
            ~Finish(){owner.view->Clear();owner.rendering=false;}
        } finish{*this};
        dispatch();
        const mods::controls::Submission values(mods::controls::visible(mods::controls::Layer::CombatValues));
        if(view->Pending())view->Render();
    }
private:
    std::uint8_t ReadByte(std::uint32_t a)override{
        if(texts.contains(a+1u))return 0;
        return memory.ReadByte(a);
    }
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>=208u){auto font=fonts.find(a-208u);if(font!=fonts.end())return std::bit_cast<std::uint32_t>(view->FontLineSpacing(font->second));}
        if(a>=28u){auto image=images.find(a-28u);if(image!=images.end())return std::bit_cast<std::uint32_t>(view->ImageSize(image->second.first,image->second.second)[0]);}
        if(a>=32u){auto image=images.find(a-32u);if(image!=images.end())return std::bit_cast<std::uint32_t>(view->ImageSize(image->second.first,image->second.second)[1]);}
        return memory.ReadDword(a);
    }
    void WriteByte(std::uint32_t a,std::uint8_t v)override{
        auto it=texts.upper_bound(a);
        if(it!=texts.begin()){--it;const auto offset=a-it->first;if(offset<=it->second.size()){
            if(offset==it->second.size())Require(v==0,"Combat actor text terminator");else it->second[offset]=static_cast<char>(v);return;}}
        memory.WriteByte(a,v);
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void CopyText(std::uint32_t destination,std::string_view value)override{texts.at(destination)=value;}
    void SetTextErrorFlag(std::uint32_t record,std::uint8_t value)override{WriteByte(record,value);}
    void ReallocateText(std::uint32_t record,std::uint32_t length)override{
        Require(length<1024u && next_text<0xe0000000u,"Combat actor text length or identity");
        const auto token=next_text;next_text+=0x1000u;texts.emplace(token,std::string(length,'\0'));
        const auto old=ReadWord(record+4u);if(old)Require(texts.erase(old)==1,"Combat actor previous text");
        WriteWord(record+4u,token);WriteWord(record+12u,length);
    }
    std::uint32_t CreateCeguiString(std::u32string_view value)override{
        if(!next_name)throw std::overflow_error("Combat actor CEGUI name identity");
        const auto id=next_name++;names.emplace(id,value);return id;
    }
    std::string Name(std::uint32_t id) {
        std::string result;
        for(const auto c:names.at(id)) {
            if(!c || c>127)throw std::invalid_argument("Combat actor resource name");
            result.push_back(static_cast<char>(c));
        }
        return result;
    }
    std::uint32_t GetFont(std::uint32_t id)override{
        auto value=Name(id);
        for(const auto& [token,font]:fonts)if(font==value)return token;
        (void)view->FontLineSpacing(value);
        if(next_font>=0xf1000000u)throw std::overflow_error("Combat actor font identity");
        const auto token=next_font;next_font+=0x100u;fonts.emplace(token,std::move(value));return token;
    }
    std::uint32_t GetImage(std::uint32_t id,std::string_view name)override{
        auto value=std::pair{Name(id),std::string(name)};
        for(const auto& [token,image]:images)if(image==value)return token;
        (void)view->ImageSize(value.first,value.second);
        if(next_image>0xfffffeffu)throw std::overflow_error("Combat actor image identity");
        const auto token=next_image;next_image+=0x100u;images.emplace(token,std::move(value));return token;
    }
    void DestroyCeguiString(std::uint32_t id)override{Require(names.erase(id)==1,"Combat actor name lifetime");}
    void CleanupTextBuffer(std::uint32_t record)override{const auto data=ReadWord(record+4u);if(data)Require(texts.erase(data)==1,"Combat actor text lifetime");WriteWord(record+4u,0);WriteWord(record+8u,0);WriteWord(record+12u,0);}
    std::uint32_t FreeTextAllocation(std::uint32_t address)override{Require(texts.erase(address+1u)==1,"Combat actor text allocation");return 0;}
    std::uint32_t RenderWidth()override {const auto extent=view->ViewportSize();Require(extent[0]!=0,"Combat overlay viewport width");return source_canvas?800u:extent[0];}
    std::uint32_t RenderHeight()override {const auto extent=view->ViewportSize();Require(extent[1]!=0,"Combat overlay viewport height");return source_canvas?600u:extent[1];}
    std::string ConvertToUtf8(std::uint32_t data)override{return data?texts.at(data):std::string{};}
    float MeasureText(std::uint32_t font,std::string_view text,float scale)override{return view->MeasureText(fonts.at(font),text,scale);}
    portable::OverlayRectangle OutputRect(const UiOverlayRect& r) const {
        if(!source_canvas)return Rect(r);
        const auto size=view->ViewportSize();const pal4::rmlui::UiViewport viewport{int(size[0]),int(size[1])};
        const auto a=viewport.ToPixels(r.left,r.top),b=viewport.ToPixels(r.right,r.bottom);
        return {a[0],a[1],b[0],b[1]};
    }
    void DrawImage(std::uint32_t image,const UiOverlayRect& bounds,const UiOverlayRect& clip,float alpha)override{
        Require(rendering,"Combat image submitted outside its overlay batch");
        const auto& [set,name]=images.at(image);
        if(pal4::rmlui::IsBattleResultSprite(set,name)){
            // Both native dispatchers author banners and seals in 800x600,
            // even when the actor overlays use physical screen coordinates.
            const auto size=view->ViewportSize();
            const pal4::rmlui::UiViewport viewport{int(size[0]),int(size[1])};
            const float dy=size[0]*3u<size[1]*4u?20.f:0.f;
            const auto a=viewport.ToPixels(bounds.left,bounds.top+dy);
            const auto b=viewport.ToPixels(bounds.right,bounds.bottom+dy);
            view->Image(set,name,{a[0],a[1],b[0],b[1]},{0,0,float(size[0]),float(size[1])},alpha);
            return;
        }
        // Desktop actor anchors already use screen pixels. Only scale the
        // animated extents here. Source-canvas platforms scale both below.
        if(!source_canvas && pal4::rmlui::IsBattleFeedbackSprite(set,name)){
            const auto size=view->ViewportSize();
            const float scale=pal4::rmlui::UiViewport(int(size[0]),int(size[1])).Scale();
            const float dx=(bounds.right-bounds.left)*(scale-1.f)*.5f;
            const float dy=(bounds.bottom-bounds.top)*(scale-1.f)*.5f;
            view->Image(set,name,{bounds.left-dx,bounds.top-dy,bounds.right+dx,bounds.bottom+dy},Rect(clip),alpha);
            return;
        }
        view->Image(set,name,OutputRect(bounds),OutputRect(clip),alpha);
    }
    void DrawOverlayText(std::uint32_t font,std::string_view text,const UiOverlayRect& origin,const UiOverlayRect& clip,float alpha,float scale)override{
        Require(rendering,"Combat text submitted outside its overlay batch");
        if(source_canvas){const auto size=view->ViewportSize();scale*=pal4::rmlui::UiViewport(int(size[0]),int(size[1])).Scale();}
        view->Text(fonts.at(font),text,OutputRect(origin),OutputRect(clip),alpha,scale);
    }
};
}
std::unique_ptr<ICombatActorOverlay> CreateRmlCombatActorOverlay(portable::ObjectMemory& memory,
    std::shared_ptr<portable::DrawOverlayView> view,bool source_canvas) {
    return std::make_unique<RmlCombatActorOverlay>(memory,std::move(view),source_canvas);
}
}
