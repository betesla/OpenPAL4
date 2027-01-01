#include "original_font_source.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/rmlui/views/session.h"
#include "overlay_captions.h"
#include "prepared_sprite.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/game/bitmap_font.h"
#include "ui/game/dialog_text.h"
#include "ui/game/source_font_metrics.h"
#include "ui/game/tutorial_assets.h"
#include <RmlUi/Core.h>
#include <tinyxml.h>
#include <lodepng.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <map>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
// Use the native glyph coverage as a height field. Only the inside of
// the stroke catches light. Flat interiors share a single jade colour.
class RaisedJade final:public Rml::FontEffect {
public:
    RaisedJade(){
        SetLayer(Layer::Front);
        SetFingerprint(std::hash<std::string_view>{}("pal4-raised-jade"));
    }
    bool HasUniqueTexture()const override{return true;}
    bool GetGlyphMetrics(Rml::Vector2i&,Rml::Vector2i& size,const Rml::FontGlyph& g)const override{
        return g.bitmap_data&&size.x>0&&size.y>0;
    }
    void GenerateGlyphTexture(Rml::byte* dest,Rml::Vector2i size,int stride,const Rml::FontGlyph& g)const override{
        const auto src=g.bitmap_dimensions;
        if(!g.bitmap_data||src.x<=0||src.y<=0)return;
        const int channels=g.color_format==Rml::ColorFormat::RGBA8?4:1;
        const auto coverage=[&](int x,int y)->int{
            if(x<0||y<0||x>=src.x||y>=src.y)return 0;
            return g.bitmap_data[(y*src.x+x+1)*channels-1];
        };
        const float radius=std::max(1.f,.022f*std::max(src.x,src.y));
        const int reach=int(std::ceil(radius));
        for(int y=0;y<std::min(size.y,src.y);++y)for(int x=0;x<std::min(size.x,src.x);++x){
            const int a=coverage(x,y);
            auto* pixel=dest+y*stride+x*4;
            float slope=0;
            for(int d=1;d<=reach;++d){
                const float weight=std::min(1.f,radius-d+1);
                slope+=weight*(.38f*(coverage(x+d,y)-coverage(x-d,y))+
                               .86f*(coverage(x,y+d)-coverage(x,y-d)));
            }
            const float light=std::clamp(slope/(255*radius),-1.f,1.f);
            const auto shade=[a,light](int base,int high,int low){
                const float channel=base+light*(light>=0?high-base:base-low);
                return Rml::byte(std::lround(channel*a/255.f));
            };
            pixel[0]=shade(88,151,26);pixel[1]=shade(166,217,104);
            pixel[2]=shade(154,204,94);pixel[3]=Rml::byte(a);
        }
    }
};
class DrawOverlay final:public portable::DrawOverlayView {
    Rml::Context& context_;portable::DialogAssets assets_;std::string root_;Session metrics_;
    std::unique_ptr<detail::OverlayCaptions> captions_;
    std::function<void(const std::function<void()>&)> submit_;
    BitmapSizing bitmap_sizing_;
    struct Font {std::optional<portable::BitmapFont> bitmap;std::shared_ptr<const portable::SourceFontMetrics> source;portable::DialogFontMetrics fallback;Rml::FontFaceHandle face{};float baseline{};};
    std::map<std::string,Font> fonts_;std::map<std::pair<std::string,std::string>,portable::UiImage> images_;
    portable::DrawOverlaySnapshot state_;
    std::map<std::string,Rml::Vector2i> atlas_sizes_;
    std::map<std::string,PreparedSprite> prepared_;
    portable::OverlayRectangle clip_{};
    void PrepareSprite(portable::UiImage& image,const std::string& member){
        PreparedSprite sprite;
        if(auto* source=dynamic_cast<PreparedSpriteSource*>(Rml::GetSystemInterface()))
            sprite=source->ResolveSprite(member);
        if(sprite.texture.empty()){
            auto path=std::filesystem::path(root_)/member;
            if(!std::filesystem::is_regular_file(path))return;
            sprite.texture=path.generic_string();
        }
        prepared_.emplace(member,std::move(sprite));
        image.member=member;
    }
    void PuzzleSprite(portable::UiImage& image,const std::string& key){
        if(key.empty()||key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=key.npos)return;
        PrepareSprite(image,"skins/puzzle-"+key+".tga");
    }
    Font& GetFont(std::string_view name){
        const std::string key(name);if(const auto found=fonts_.find(key);found!=fonts_.end())return found->second;
        Font font;
        if(key=="fontPuzzle"){
            font.face=Rml::GetFontEngineInterface()->GetFontFaceHandle("pal4-libian",Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal,42);
            if(font.face){
                // Preserve the original tile's logical text box. Its centre
                // anchors the live glyph regardless of the font's bearings.
                font.fallback.line_spacing=40.f;
                font.fallback.extent=[](std::u32string_view s){return 50.f*float(s.size());};
                return fonts_.emplace(key,std::move(font)).first->second;
            }
        }
        const auto bytes=assets_.Read("fonts/"+key+".font");TiXmlDocument xml;xml.Parse(std::string(bytes.begin(),bytes.end()).c_str(),nullptr,TIXML_ENCODING_LEGACY);
        if(xml.Error()||!xml.RootElement()||!xml.RootElement()->Attribute("Type"))throw std::runtime_error("overlay source font XML");
        if(std::string_view(xml.RootElement()->Attribute("Type"))=="Static"){
            font.bitmap=portable::ReadBitmapFont(assets_,"fonts/"+key+".font");
            if(key=="RoleHpDec"||key=="MonsterHpDec"||key=="HpInc"||key=="MpInc"){
                // Keep source advances, offsets and logical sizes. Only the
                // sampled pixels change. Both signs use the sprite name "-".
                for(auto& [code,glyph]:font.bitmap->glyphs){
                    if(code!=U'+'&&code!=U'-'&&(code<U'0'||code>U'9'))continue;
                    const char sprite=code==U'+'?'-':static_cast<char>(code);
                    PrepareSprite(glyph.image,"skins/hd-"+key+"-"+sprite+".tga");
                }
            }
        }
        else{
            const int size=int(portable::ReadTutorialFontSize(assets_,key));
            font.source=metrics_.SourceMetrics(key,size);
            if(font.source){
                if(font.source->size!=size)throw std::runtime_error("overlay source font metrics size mismatch: "+key);
            }
            std::string family="pal4-"+key;std::transform(family.begin(),family.end(),family.begin(),[](unsigned char c){return char(std::tolower(c));});
            font.face=Rml::GetFontEngineInterface()->GetFontFaceHandle(family,Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal,size);
            if(!font.face)throw std::runtime_error("overlay font face unavailable: "+key);
            if(font.source && font.source->has_baseline)font.baseline=font.source->baseline;
            else{
                const auto original=OriginalFontSource(assets_,key);
                font.baseline=OriginalFontBaseline(*original,size);
                // Stock imports may not contain a precomputed legacy catalog.
                // Keep source-font line spacing and use the loaded face for glyphs.
                if(!font.source)font.fallback=FontMetrics(family,size,*original);
            }
        }
        return fonts_.emplace(key,std::move(font)).first->second;
    }
    portable::UiImage& GetImage(std::string_view set,std::string_view name){
        const std::pair<std::string,std::string> key{set,name};const auto found=images_.find(key);if(found!=images_.end())return found->second;
        // Bitmap-font sprites have a typographic baseline. Meter layouts need
        // their source rectangles, not a new global font or a patched atlas.
        if(set.starts_with("font:")){
            const auto glyph=portable::DecodeDialogUtf8At(name,"overlay:glyph");
            auto& font=GetFont(set.substr(5));
            if(!font.bitmap || glyph.size()!=1)throw std::invalid_argument("expected one bitmap glyph");
            return images_.emplace(key,font.bitmap->glyphs.at(glyph.front()).image).first->second;
        }
        auto& image=images_.emplace(key,portable::ResolveTutorialImage(assets_,set,name)).first->second;
        if(IsBattleResultSprite(set,name) || IsBattleFeedbackSprite(set,name))
            PrepareSprite(image,"skins/result-zi0-"+key.second+".tga");
        else if(set=="youshang0" || (set=="zi0" && (name=="gamewin" || name=="gamelose")))
            PuzzleSprite(image,key.first+"-"+key.second);
        return image;
    }
    static void Validate(const portable::OverlayRectangle& rectangle,const portable::OverlayRectangle& clip,float alpha,float scale){
        for(const auto& r:{rectangle,clip})for(const auto v:r)if(!std::isfinite(v))throw std::invalid_argument("overlay rectangle is not finite");
        if(!std::isfinite(alpha)||!std::isfinite(scale)||scale<0)throw std::invalid_argument("invalid overlay appearance");
    }
    float FontScale(const portable::BitmapFont& font)const{
        if(bitmap_sizing_==BitmapSizing::explicit_scale || !font.auto_scaled)return 1.f;
        const auto dim=context_.GetDimensions();
        return std::min(float(dim.x)/font.native_width,float(dim.y)/font.native_height);
    }
    Rml::Texture Texture(Rml::RenderManager& manager,portable::UiImage& image){
        if(auto found=prepared_.find(image.member);found!=prepared_.end()){
            const auto& sprite=found->second;
            auto texture=manager.LoadTexture(sprite.texture);
            if(!texture)throw std::runtime_error("prepared overlay texture unavailable: "+sprite.texture);
            const auto size=texture.GetDimensions();
            image.x=sprite.x;image.y=sprite.y;
            image.width=sprite.width?sprite.width:size.x;
            image.height=sprite.height?sprite.height:size.y;
            return texture;
        }
        auto it=atlas_sizes_.find(image.member);
        if(it==atlas_sizes_.end()){const auto bytes=assets_.Read(image.member);lodepng::State png;unsigned w{},h{};
            if(lodepng_inspect(&w,&h,&png,bytes.data(),bytes.size())||!w||!h||w>4096||h>4096)throw std::runtime_error("overlay atlas dimensions");
            it=atlas_sizes_.emplace(image.member,Rml::Vector2i{int(w),int(h)}).first;}
        const auto size=it->second;auto atlas=image;atlas.x=atlas.y=0;atlas.width=size.x;atlas.height=size.y;
        return manager.LoadTexture(OriginalImageUri(atlas));
    }
    bool Sprite(Rml::RenderManager& manager,portable::UiImage image,const portable::OverlayRectangle& r,Rml::ColourbPremultiplied colour){
        if(r[2]<=r[0]||r[3]<=r[1]||r[2]<=clip_[0]||r[0]>=clip_[2]||r[3]<=clip_[1]||r[1]>=clip_[3])return false;
        auto texture=Texture(manager,image);
        if(!texture||texture.GetDimensions().x<=0)throw std::runtime_error("overlay texture unavailable");
        const auto size=texture.GetDimensions();
        // Imageset::draw clips, aligns the destination, then derives atlas UVs
        // from that aligned rectangle and the original unaligned destination.
        const auto pixel=[](float v){return float(static_cast<int>(v+.5f));};
        const float l=pixel(std::max(r[0],clip_[0])),t=pixel(std::max(r[1],clip_[1]));
        const float right=pixel(std::min(r[2],clip_[2])),bottom=pixel(std::min(r[3],clip_[3]));if(right<=l||bottom<=t)return false;
        const auto u=[&](float x){return (float(image.x)+(x-r[0])*image.width/(r[2]-r[0]))/size.x;};
        const auto v=[&](float y){return (float(image.y)+(y-r[1])*image.height/(r[3]-r[1]))/size.y;};
        Rml::Mesh mesh;mesh.vertices.resize(4);mesh.indices={0,1,2,0,2,3};
        const std::array<Rml::Vector2f,4> positions{{{l,t},{right,t},{right,bottom},{l,bottom}}};
        const std::array<Rml::Vector2f,4> uv{{{u(l),v(t)},{u(right),v(t)},{u(right),v(bottom)},{u(l),v(bottom)}}};
        for(unsigned i=0;i<4;++i){mesh.vertices[i].position=positions[i];mesh.vertices[i].tex_coord=uv[i];mesh.vertices[i].colour=colour;}
        auto geometry=manager.MakeGeometry(std::move(mesh));geometry.Render({},texture);return true;
    }
    template<class Visitor> static void VisitLines(std::u32string_view text,Visitor visit){
        for(;;){
            const auto end=text.find(U'\n');
            visit(text.substr(0,end));
            if(end==text.npos)break;
            text.remove_prefix(end+1);
        }
    }
    struct TileFont {
        Rml::FontFaceHandle face{};
        Rml::FontEffectsHandle effects{};
        Rml::FontEffectList style;
        std::map<std::string,Rml::Vector2f> centres;
    };
    std::map<int,TileFont> tile_fonts_;
    bool DrawTileText(Rml::RenderManager& manager,const portable::OverlayDraw& draw,Rml::ColourbPremultiplied colour){
        if(draw.scale<=0)return false;
        auto* engine=Rml::GetFontEngineInterface();
        const int size=std::clamp(int(std::lround(42*draw.scale)),1,256);
        auto& font=tile_fonts_[size];
        if(!font.face){
            font.face=engine->GetFontFaceHandle("pal4-libian",Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal,size);
            const auto px=[size](float fraction){return std::to_string(std::max(1,int(std::lround(size*fraction))))+"px";};
            // Muted jade from the original lettering. The halo has no
            // displacement and does not expand the regular face itself.
            const std::string style="glow("+px(.025f)+" "+px(.09f)+" 0px 0px #0c3c37ff)";
            Rml::PropertyDictionary props;
            if(!font.face||!Rml::StyleSheetSpecification::ParsePropertyDeclaration(props,"font-effect",style))
                throw std::runtime_error("Huarong tile font or effects unavailable");
            font.style=props.GetProperty(Rml::PropertyId::FontEffect)->Get<Rml::FontEffectsPtr>()->list;
            font.style.push_back(Rml::MakeShared<RaisedJade>());
            font.effects=engine->PrepareFontEffects(font.face,font.style);
        }
        const Rml::TextShapingContext shaping{"zh",Rml::Style::Direction::Auto,Rml::Style::FontKerning::None,0};
        // Measure the ink without the outer glow.
        auto [centre,first]=font.centres.try_emplace(draw.text);
        if(first){
            Rml::TexturedMeshList ink;
            // RmlUi populates the glyph atlas during measurement. Without
            // this pass the first render of a new character has no vertices.
            engine->GetStringWidth(font.face,draw.text,shaping,Rml::Character::Null);
            engine->GenerateString(manager,font.face,{},draw.text,{},colour,1.f,shaping,ink);
            Rml::Vector2f low{10000,10000},high{-10000,-10000};
            for(const auto& m:ink)for(const auto& v:m.mesh.vertices){
                low.x=std::min(low.x,v.position.x);low.y=std::min(low.y,v.position.y);
                high.x=std::max(high.x,v.position.x);high.y=std::max(high.y,v.position.y);
            }
            if(high.x<low.x||high.y<low.y)throw std::runtime_error("Missing Huarong glyph: "+draw.text);
            centre->second=(low+high)*.5f;
        }
        const auto& r=draw.rectangle;
        const Rml::Vector2f origin{std::round((r[0]+r[2])*.5f-centre->second.x),
                                   std::round((r[1]+r[3])*.5f-centre->second.y)};
        Rml::TexturedMeshList layers;
        engine->GenerateString(manager,font.face,font.effects,draw.text,origin,Rml::ColourbPremultiplied(0,0,0,0),draw.alpha,shaping,layers);
        for(auto& layer:layers)if(!layer.mesh.vertices.empty())
            manager.MakeGeometry(std::move(layer.mesh)).Render({},layer.texture);
        return !layers.empty();
    }
    bool DrawText(Rml::RenderManager& manager,const portable::OverlayDraw& draw,Rml::ColourbPremultiplied colour){
        auto& font=GetFont(draw.resource);const auto text=portable::DecodeDialogUtf8At(draw.text,"overlay:draw");
        if(draw.rectangle[0]>clip_[2]||draw.rectangle[1]>clip_[3])return false;
        if(draw.resource=="fontPuzzle"&&font.face)return DrawTileText(manager,draw,colour);
        bool submitted{};
        const auto left=float(static_cast<int>(draw.rectangle[0]+.5f)),top=draw.rectangle[1];
        if(font.bitmap){
            const float scale=FontScale(*font.bitmap)*draw.scale;
            const auto layout=portable::LayoutBitmapText(*font.bitmap,text,0,0,0,0);
            for(const auto& p:layout.glyphs){const auto& image=font.bitmap->glyphs.at(p.codepoint).image;
                submitted|=Sprite(manager,image,{left+p.x*scale,top+p.y*scale,left+(p.x+image.logical_width)*scale,top+(p.y+image.logical_height)*scale},colour);}
        }else{
            const Rml::TextShapingContext shaping{"zh",Rml::Style::Direction::Auto,Rml::Style::FontKerning::None,0};
            const auto draw_run=[&](std::u32string_view run,float advance,float line){
                if(run.empty())return;
                Rml::TexturedMeshList meshes;const auto utf8=portable::EncodeDialogUtf8(run);
                Rml::GetFontEngineInterface()->GenerateString(manager,font.face,{},utf8,{0,font.baseline},colour,std::clamp(draw.alpha,0.f,1.f),shaping,meshes);
                for(auto& item:meshes){for(auto& v:item.mesh.vertices){v.position.x=left+(advance+v.position.x)*draw.scale;v.position.y=top+(line+v.position.y)*draw.scale;}
                    auto geometry=manager.MakeGeometry(std::move(item.mesh));geometry.Render({},item.texture);submitted=true;}
            };
            float line{};
            if(font.source){
                float advance{};
                for(const auto code:text){if(code==U'\n'){advance=0;line+=font.source->line_spacing;continue;}
                    if(!font.source->glyphs.contains(code))continue;
                    draw_run(std::u32string_view(&code,1),advance,line);
                    advance+=font.source->Advance(code);
                }
            }else VisitLines(text,[&](auto run){draw_run(run,0,line);line+=font.fallback.line_spacing;});
        }
        return submitted;
    }
public:
    DrawOverlay(Rml::Context& context,std::string root,portable::UiReader reader,std::function<void(const std::function<void()>&)> submit,BitmapSizing sizing)
        :context_(context),assets_(std::move(reader)),root_(root),metrics_(context,std::move(root)),submit_(std::move(submit)),bitmap_sizing_(sizing){if(!submit_)throw std::invalid_argument("overlay requires platform render scope");}
    float FontLineSpacing(std::string_view name)override{auto& font=GetFont(name);return font.bitmap?font.bitmap->line_spacing*FontScale(*font.bitmap):font.source?font.source->line_spacing:font.fallback.line_spacing;}
    std::array<float,2> ImageSize(std::string_view set,std::string_view name)override{const auto& image=GetImage(set,name);return {image.logical_width,image.logical_height};}
    float MeasureText(std::string_view name,std::string_view utf8,float scale)override{
        if(!std::isfinite(scale)||scale<0)throw std::invalid_argument("overlay text scale");auto& font=GetFont(name);const auto text=portable::DecodeDialogUtf8At(utf8,"overlay:measure");
        if(font.bitmap)return font.bitmap->TextExtent(text)*FontScale(*font.bitmap)*scale;
        if(font.source)return font.source->TextExtent(text)*scale;
        float width{};VisitLines(text,[&](auto line){width=std::max(width,font.fallback.extent(line));});
        return width*scale;
    }
    void Image(std::string_view set,std::string_view name,const portable::OverlayRectangle& r,const portable::OverlayRectangle& clip,float alpha)override{
        Validate(r,clip,alpha,1);(void)GetImage(set,name);state_.pending.push_back({portable::OverlayDraw::Kind::image,std::string(set),std::string(name),{},r,clip,alpha,1});++state_.image_submissions;
    }
    void Text(std::string_view font,std::string_view text,const portable::OverlayRectangle& r,const portable::OverlayRectangle& clip,float alpha,float scale)override{
        Validate(r,clip,alpha,scale);if(text.empty())return;(void)GetFont(font);state_.pending.push_back({portable::OverlayDraw::Kind::text,std::string(font),{},std::string(text),r,clip,alpha,scale});++state_.text_submissions;
    }
    bool SupportsCaptions()const noexcept override{return true;}
    std::array<unsigned,2> ViewportSize()const noexcept override{const auto d=context_.GetDimensions();return {unsigned(d.x),unsigned(d.y)};}
    void Caption(UiOverlayCaption caption,const portable::OverlayRectangle& r,const portable::OverlayRectangle& clip,float alpha)override{
        Validate(r,clip,alpha,1);
        portable::OverlayDraw draw;draw.kind=portable::OverlayDraw::Kind::caption;
        draw.rectangle=r;draw.clip=clip;draw.alpha=alpha;draw.caption=caption;
        state_.pending.push_back(std::move(draw));++state_.caption_submissions;
    }
    std::size_t Pending()const noexcept override{return state_.pending.size();}
    void Render()override{
        if(state_.pending.empty())return;
        submit_([&]{auto& manager=context_.GetRenderManager();const auto dim=context_.GetDimensions();manager.PrepareRender(dim);
            struct Reset{Rml::RenderManager& manager;~Reset(){manager.ResetState();}} reset{manager};
            for(const auto& draw:state_.pending){const auto& c=draw.clip;
                clip_={std::clamp(c[0],0.f,float(dim.x)),std::clamp(c[1],0.f,float(dim.y)),std::clamp(c[2],0.f,float(dim.x)),std::clamp(c[3],0.f,float(dim.y))};
                if(clip_[2]<=clip_[0]||clip_[3]<=clip_[1]||draw.alpha<=0)continue;
                if(draw.kind==portable::OverlayDraw::Kind::caption){
                    manager.ResetState();
                    if(!captions_)captions_=std::make_unique<detail::OverlayCaptions>(root_);
                    if(captions_->Render(draw.caption,draw.rectangle,clip_,draw.alpha,dim.x,dim.y))
                        ++state_.rendered_captions[std::to_string(static_cast<unsigned>(draw.caption.kind))+":"+std::to_string(draw.caption.variant)];
                    manager.PrepareRender(dim);continue;
                }
                const int l=int(std::floor(clip_[0])),t=int(std::floor(clip_[1])),r=int(std::ceil(clip_[2])),b=int(std::ceil(clip_[3]));
                manager.SetScissorRegion(Rml::Rectanglei::FromCorners({l,t},{r,b}));
                const auto alpha=static_cast<Rml::byte>(double(std::clamp(draw.alpha,0.f,1.f))*255.0);const Rml::ColourbPremultiplied colour{alpha,alpha,alpha,alpha};
                if(draw.kind==portable::OverlayDraw::Kind::image){if(Sprite(manager,GetImage(draw.resource,draw.name),draw.rectangle,colour))++state_.rendered_images[draw.resource+"/"+draw.name];}
                else if(DrawText(manager,draw,colour))++state_.rendered_fonts[draw.resource];
            }
        });++state_.renders;
    }
    void Clear()noexcept override{state_.pending.clear();}
    portable::DrawOverlaySnapshot Snapshot()const override{return state_;}
};
}
std::shared_ptr<portable::DrawOverlayView> CreateDrawOverlayView(Rml::Context& context,std::string root,portable::UiReader reader,std::function<void(const std::function<void()>&)> submit,BitmapSizing sizing){
    return std::make_shared<DrawOverlay>(context,std::move(root),std::move(reader),std::move(submit),sizing);
}
}
