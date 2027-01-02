#include "adaptive_renderer.h"
#include "../../ui/rmlui/views/font_effects.h"
#include "../../ui/rmlui/views/layout_sprite.h"
#include "../../ui/rmlui/views/viewport.h"
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/FontGlyph.h>
#include <RmlUi/Core/Transform.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
Rml::Element* CheckCaption(Rml::ElementDocument& doc,const std::string& name) {
    auto* control=doc.QuerySelector("[data-name="+name+"]");
    auto* label=control?control->QuerySelector("span.caption-glyph"):nullptr;
    if(!label || label->GetInnerRML().empty() || control->QuerySelector("img"))
        throw std::runtime_error("expected live text: "+name);
    return label;
}

enum class Heading { clock, magic, mission, brown, column, role };
void CheckOutline(const Rml::FontEffect& declaration,int pixels,int reference) {
    using pal4::rmlui::detail::ResolveRelativeOutline;
    const auto outline=ResolveRelativeOutline(declaration,pixels);
    if(!outline || outline!=ResolveRelativeOutline(declaration,pixels) ||
       outline->GetColour()!=declaration.GetColour() || outline->GetLayer()!=Rml::FontEffect::Layer::Back ||
       !outline->HasUniqueTexture() || outline->GetFingerprint()!=declaration.GetFingerprint())
        throw std::runtime_error("missing or uncached relative outline");
    const Rml::byte dot=255;
    Rml::FontGlyph glyph;glyph.bitmap_data=&dot;glyph.bitmap_dimensions={1,1};
    const int pad=(pixels*2+reference-1)/reference;
    Rml::Vector2i origin{0,0},size{1,1};
    if(!outline->GetGlyphMetrics(origin,size,glyph) || origin!=Rml::Vector2i(-pad) || size!=Rml::Vector2i(2*pad+1))
        throw std::runtime_error("incorrect proportional outline padding");
    const int stride=size.x*4+4;
    std::vector<Rml::byte> texture(stride*size.y,77);
    outline->GenerateGlyphTexture(texture.data(),size,stride,glyph);
    // Include the fractional outermost pixel on each side of the mask.
    int coverage=0;
    for(int x=1;x<=pad;++x){
        const int right=pad*stride+4*(pad+x),left=pad*stride+4*(pad-x);
        if(texture[right+3]!=texture[left+3] || texture[right]!=texture[right+3])
            throw std::runtime_error("asymmetric or non-premultiplied outline");
        coverage+=texture[right+3];
    }
    if(std::abs(coverage-255.f*pixels*2.f/reference)>1.f || texture[stride-1]!=77)
        throw std::runtime_error("outline did not scale with font size");
}
void CheckHeading(Rml::Element* label,float scale,Heading kind,bool lisu=false) {
    if(!label)throw std::runtime_error("missing heading");
    const auto& style=label->GetComputedValues();
    const auto text=label->GetInnerRML();
    const auto family=kind==Heading::brown && lisu?"pal4-lisu":"pal4-libian";
    if(style.font_family()!=family)throw std::runtime_error("wrong family for "+text+": "+style.font_family());
    const auto weight=(kind==Heading::column || kind==Heading::magic)?Rml::Style::FontWeight(600):
        kind==Heading::role?Rml::Style::FontWeight(500):Rml::Style::FontWeight::Normal;
    if(style.font_weight()!=weight || style.transform())
        throw std::runtime_error("unexpected heading weight or transform: "+text);
    const auto* prop=label->GetProperty(Rml::PropertyId::FontEffect);
    auto effects=prop?prop->Get<Rml::FontEffectsPtr>():nullptr;
    const bool role=kind==Heading::role;
    if(role){
        const auto offset=label->GetAbsoluteOffset(Rml::BoxArea::Border)-label->GetParentNode()->GetAbsoluteOffset(Rml::BoxArea::Border);
        if(style.text_align()!=Rml::Style::TextAlign::Center || std::abs(offset.y-2.5f*scale)>1.f)
            throw std::runtime_error("incorrect character name alignment");
    }
    const Rml::Colourb edge=role?Rml::Colourb(255,255,255,255):Rml::Colourb(255,253,251,255);
    if(!effects || effects->list.size()!=2 || effects->list[0]->GetColour()!=edge ||
       !pal4::rmlui::detail::ReplacesGlyphFill(*effects->list[1]))
        throw std::runtime_error("expected only white outline and gradient: "+text);
    Rml::Vector2i origin{0,0},size{20,20};
    const int reference=kind==Heading::column?25:kind==Heading::clock?21:kind==Heading::magic?23:
        kind==Heading::brown&&!lisu?27:30;
    CheckOutline(*effects->list[0],int(style.font_size()),reference);
    CheckOutline(*effects->list[0],2*int(style.font_size()),reference);
    // Weight comes from the font face. Preserve even partially covered pixels
    // when applying the gradient, including on bold headings.
    constexpr std::array<Rml::byte,9> mask{0,48,0,95,255,159,0,223,0};
    Rml::FontGlyph glyph;glyph.bitmap_data=mask.data();glyph.bitmap_dimensions={3,3};glyph.advance=25;
    origin={0,0};size=glyph.bitmap_dimensions;
    if(!effects->list[1]->GetGlyphMetrics(origin,size,glyph) || origin!=Rml::Vector2i(0,0) ||
       size!=glyph.bitmap_dimensions)throw std::runtime_error("gradient changed heading bounds: "+text);
    std::array<Rml::byte,36> pixels{};
    effects->list[1]->GenerateGlyphTexture(pixels.data(),size,12,glyph);
    for(std::size_t i=0;i<mask.size();++i)
        if(pixels[4*i+3]!=mask[i])throw std::runtime_error("gradient changed heading coverage: "+text);
}

void CheckSidebar(Rml::ElementDocument& doc,float scale,unsigned count) {
    auto* host=doc.QuerySelector(".sidebar-title");
    if(!host || host->GetZIndex()<=0)
        throw std::runtime_error("side title must sit above the corner decoration");
    Rml::ElementList labels;
    host->QuerySelectorAll(labels,".hd-sidebar > .side-caption");
    if(labels.size()!=count)throw std::runtime_error("missing side title variants");
    unsigned active=0;
    for(auto* label:labels){
        const auto& style=label->GetComputedValues();
        const auto* prop=label->GetProperty(Rml::PropertyId::FontEffect);
        auto effects=prop?prop->Get<Rml::FontEffectsPtr>():nullptr;
        if(style.font_family()!="pal4-libian" || style.font_weight()!=Rml::Style::FontWeight::Normal ||
           std::abs(style.font_size()-27*scale)>1 || style.transform() ||
           style.text_align()!=Rml::Style::TextAlign::Center ||
           !effects || effects->list.size()!=3 ||
           effects->list[0]->GetColour()!=Rml::Colourb(255,246,137,206) ||
           effects->list[1]->GetColour()!=Rml::Colourb(255,241,160,255) ||
           !pal4::rmlui::detail::ReplacesGlyphFill(*effects->list[2]))
            throw std::runtime_error("inconsistent side title style: "+label->GetInnerRML());
        CheckOutline(*effects->list[1],int(style.font_size()),40);
        Rml::ElementList letters;
        label->QuerySelectorAll(letters,".side-letter");
        const bool compact=label->IsClassSet("side-caption-compact");
        if(letters.size()!=(compact?4u:2u))
            throw std::runtime_error("each side title letter must occupy one row");
        for(auto* letter:letters){
            const auto& glyph=letter->GetComputedValues();
            const auto* glyphEffects=letter->GetProperty(Rml::PropertyId::FontEffect);
            if(glyph.font_family()!=style.font_family() || glyph.font_size()!=style.font_size() ||
               glyph.font_weight()!=style.font_weight() || glyph.transform() ||
               glyph.text_align()!=Rml::Style::TextAlign::Center ||
               !glyphEffects || glyphEffects->Get<Rml::FontEffectsPtr>()!=effects)
                throw std::runtime_error("side letter did not inherit the title style");
        }
        auto* beam=label->GetParentNode()->QuerySelector("img");
        if(!beam || label->GetZIndex()<=beam->GetZIndex())
            throw std::runtime_error("side title behind the beam");
        if(!label->GetParentNode()->IsClassSet("variant-active"))continue;
        ++active;
        const auto pos=label->GetAbsoluteOffset(Rml::BoxArea::Border);
        const float axis=compact?22.f:23.f;
        const float center=pos.x+label->GetBox().GetSize(Rml::BoxArea::Border).x*.5f;
        if(std::abs(center-axis*scale)>1.f)
            throw std::runtime_error("incorrect side title axis: "+label->GetInnerRML());
    }
    if(active!=1)throw std::runtime_error("expected one active side title");
}

void CheckSystemText(Rml::Context& context,Rml::ElementDocument& doc,bool lisu) {
    const auto checkLabels=[&](const char* selector,unsigned count,const char* face){
        Rml::ElementList labels;
        doc.QuerySelectorAll(labels,selector);
        if(labels.size()!=count)throw std::runtime_error(std::string("missing system labels: ")+selector);
        for(auto* label:labels){
            const auto& style=label->GetComputedValues();
            if(label->GetInnerRML().empty() || style.transform() || style.font_family()!=face ||
               style.font_weight()!=Rml::Style::FontWeight::Normal)
                throw std::runtime_error("incorrect system type: "+label->GetInnerRML());
        }
    };
    checkLabels(".system-panel-caption",4,"pal4-libian");
    checkLabels(".caption-audio",1,"pal4-libian");
    checkLabels(".option-text-button .content",10,lisu?"pal4-lisu":"pal4-libian");
    checkLabels(".hd-system-disc .system-button-line",8,"pal4-libian");
    auto ramp=[&](Rml::Element* label,Rml::Colourb top,Rml::Colourb bottom){
        const auto* prop=label->GetProperty(Rml::PropertyId::FontEffect);
        const auto effects=prop?prop->Get<Rml::FontEffectsPtr>():nullptr;
        if(!effects || effects->list.size()!=2 || effects->list[0]->GetColour()!=top)
            throw std::runtime_error("incorrect system disc state");
        const int em=int(label->GetComputedValues().font_size());
        const auto rim=pal4::rmlui::detail::ResolveRelativeOutline(*effects->list[0],em);
        if(!rim || rim->GetLayer()!=Rml::FontEffect::Layer::Back)
            throw std::runtime_error("missing relative disc outline");
        const Rml::byte mask[]{255,255,255};
        Rml::FontGlyph glyph;glyph.bitmap_dimensions={1,3};glyph.bitmap_data=mask;
        Rml::Vector2i origin{0,0},size=glyph.bitmap_dimensions;
        const int pad=int(std::ceil(1.23f*em/17.f));
        if(!rim->GetGlyphMetrics(origin,size,glyph) || origin!=Rml::Vector2i(-pad))
            throw std::runtime_error("disc outline scale mismatch");
        const int stride=size.x*4+4;
        std::vector<Rml::byte> pixels(stride*size.y);
        rim->GenerateGlyphTexture(pixels.data(),size,stride,glyph);
        const auto matches=[&](int y,Rml::Colourb colour){
            const auto* p=pixels.data()+(pad+y)*stride+pad*4;
            return p[3]==colour.alpha && p[0]==(colour.red*p[3]+127)/255 &&
                   p[1]==(colour.green*p[3]+127)/255 && p[2]==(colour.blue*p[3]+127)/255;
        };
        if(!matches(0,top)||!matches(2,bottom))throw std::runtime_error("incorrect disc outline gradient");
        // A common fractional ink edge is especially important on BtnExit,
        // which uses a larger font and used to have a separate thin edge.
        const auto edge=pal4::rmlui::detail::ResolveRelativeOutline(*effects->list[1],em);
        origin={0,0};size=glyph.bitmap_dimensions;
        if(!edge || !edge->GetGlyphMetrics(origin,size,glyph))
            throw std::runtime_error("missing disc ink edge");
        edge->GenerateGlyphTexture(pixels.data(),size,stride,glyph);
        int coverage=0;
        for(int x=0;x<-origin.x;++x)coverage+=pixels[(1-origin.y)*stride+4*x+3];
        if(std::abs(coverage-255.f*.15f*em/17.f)>1.f)
            throw std::runtime_error("inconsistent disc ink edge");
    };
    context.ProcessMouseMove(0,0,0);
    Rml::ElementList discs;
    doc.QuerySelectorAll(discs,".hd-system-disc");
    if(discs.size()!=4)throw std::runtime_error("missing system disc");
    for(auto* button:discs){
        Rml::ElementList lines,faces;
        button->QuerySelectorAll(lines,".system-button-line");
        button->QuerySelectorAll(faces,".sprite");
        if(lines.size()!=2 || faces.size()!=5)throw std::runtime_error("incomplete disc");
        // Only the live caption uses a finer glyph grid. Its on-screen
        // width must still match the untransformed, clickable disc.
        auto* caption=lines[0]->GetParentNode();
        const auto transform=caption->GetComputedValues().transform();
        if(!transform || transform->GetNumPrimitives()!=1 || button->GetComputedValues().transform())
            throw std::runtime_error("incorrect disc sampling target");
        const auto& scale=transform->GetPrimitive(0);
        if(scale.type!=Rml::TransformPrimitive::SCALE2D)
            throw std::runtime_error("missing disc sampling scale");
        const auto factor=scale.scale_2d.values[0];
        const float dpi=context.GetDensityIndependentPixelRatio();
        const float samples=dpi<1.35f?3.f:dpi<2.f?2.5f:dpi<2.75f?2.f:1.5f;
        const float em=button->IsClassSet("system-exit-button")?19.f:17.f;
        if(std::abs(factor*samples-1.f)>.0001f || scale.scale_2d.values[1]!=factor ||
           std::abs(lines[0]->GetComputedValues().font_size()*factor-em*dpi)>1.f ||
           std::abs(caption->GetBox().GetSize(Rml::BoxArea::Border).x*factor-
                    button->GetBox().GetSize(Rml::BoxArea::Border).x)>1.f)
            throw std::runtime_error("distorted disc caption");
        auto state=[&](const char* face,Rml::Colourb top,Rml::Colourb mid,Rml::Colourb bottom){
            context.Update();
            for(auto* layer:faces)
                if(layer->IsVisible()!=layer->IsClassSet(face))
                    throw std::runtime_error(button->GetAttribute<Rml::String>("data-name","")+" wrong face: "+face+
                        " checking "+layer->GetClassNames()+" chosen="+std::to_string(button->IsClassSet("chosen"))+
                        " hover="+std::to_string(button->IsPseudoClassSet("hover"))+
                        " focus="+std::to_string(button->IsPseudoClassSet("focus"))+
                        " active="+std::to_string(button->IsPseudoClassSet("active")));
            ramp(lines[0],top,mid);
            ramp(lines[1],mid,bottom);
        };
        const auto normal=[&]{state("normal",{144,226,255,240},{92,202,255,240},{54,178,233,240});};
        const auto hover=[&]{state("hover",{255,255,134,240},{247,248,83,240},{228,225,43,240});};
        const auto pressed=[&]{state("pressed",{125,250,248,255},{78,219,228,255},{44,189,206,255});};
        normal();
        for(bool selected:{false,true}){
            button->SetClass("chosen",selected);
            button->SetPseudoClass("hover",true);hover();
            button->SetPseudoClass("active",true);pressed();
            button->SetPseudoClass("active",false);hover();
            button->SetPseudoClass("hover",false);
            button->SetPseudoClass("focus",true);hover();
            button->SetPseudoClass("focus",false);
            if(selected){
                if(button->IsClassSet("system-save-button"))
                    state("selected",{231,208,255,240},{225,170,255,240},{217,137,255,240});
                else if(button->GetAttribute<Rml::String>("data-name","")=="BtnLoadData")
                    state("selected",{160,254,215,240},{83,231,177,240},{6,210,135,240});
                else state("selected",{242,246,121,240},{220,221,80,240},{202,199,44,240});
            }
        }
        button->SetClass("chosen",false);
        normal();
    }
}

void CheckPortrait(Rml::Context& context,const std::string& path) {
    auto* doc=context.LoadDocument(path+"/portrait.rml");
    if(!doc)throw std::runtime_error("missing portrait.rml");
    doc->SetProperty("pointer-events","none");
    doc->Show();
    const auto control=[&](const std::string& name){
        auto* node=doc->QuerySelector("[data-name="+name+"]");
        if(!node)throw std::runtime_error("missing HUD control: "+name);
        return node;
    };
    const auto variants=[&](const std::string& name,int expected){
        const auto* node=control(name);
        int count=0;
        for(const auto& entry:node->GetAttributes()){
            if(!entry.first.starts_with("data-hud-"))continue;
            auto crop=entry.first.substr(9);
            std::replace(crop.begin(),crop.end(),'-',',');
            const auto uri="pal4-ui:imagesets/zhujiemian0.png?"+crop;
            const auto hd=pal4::rmlui::detail::HudSprite(*node,uri+",0");
            if(!hd.starts_with("../skins/hd-zhujiemian0-") ||
               !pal4::rmlui::detail::HudSprite(*node,uri+",1").empty())
                throw std::runtime_error("invalid HUD crop mapping: "+name);
            ++count;
        }
        if(count!=expected)throw std::runtime_error("missing HUD states: "+name);
    };
    variants("BtnSystem",21);
    variants("BtnRun",9);
    variants("ImgHpMask",10);
    variants("ImgRageMask",10);
    for(auto [w,h]:{std::array{800,600},std::array{1280,800},std::array{1600,900},
                    std::array{3440,1440},std::array{576,768},std::array{800,600}}){
        const float scale=pal4::rmlui::UiViewport(w,h).Scale();
        context.SetDimensions({w,h});
        context.SetDensityIndependentPixelRatio(scale);
        context.Update();
        const auto box=[&](const std::string& name,int inset,int top,int width,int height){
            auto* e=control(name);
            const auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border),s=e->GetBox().GetSize(Rml::BoxArea::Border);
            if(std::abs(p.x-(w-inset*scale))>1 || std::abs(p.y-top*scale)>1 ||
               std::abs(s.x-width*scale)>1 || std::abs(s.y-height*scale)>1)
                throw std::runtime_error("misplaced HUD control: "+name);
        };
        box("youshang",96,0,96,126);
        box("xuecao",89,20,68,68);
        box("BtnSystem",85,15,68,68);
        box("BtnHelp",46,8,38,36);
        box("BtnRun",36,110,34,34);
        box("StaticTimer",257,0,83,48);
        const auto hit=[&](int inset,int y){return context.GetElementAtPoint({w-inset*scale,y*scale});};
        auto* avatar=control("BtnSystem");
        auto* help=control("BtnHelp");
        if(hit(51,49)!=avatar)throw std::runtime_error("incorrect portrait hit");
        if(hit(30,30)!=help)throw std::runtime_error("help must take priority over portrait");
        if(hit(19,127)!=control("BtnRun"))throw std::runtime_error("incorrect movement hit");
        if(auto* gauge=hit(87,35);gauge && gauge->GetOwnerDocument()==doc)
            throw std::runtime_error("noninteractive gauge captures input");
        help->SetProperty("display","none");
        context.Update();
        if(hit(30,30)!=avatar)throw std::runtime_error("hidden help still blocks portrait");
        help->RemoveProperty("display");
        context.Update();
    }
    doc->Close();
    context.Update();
    std::cout<<"portrait passed\n";
}

void CheckPage(Rml::Context& context, const std::string& path, const std::string& page,unsigned captions) {
    auto* frame=context.LoadDocument(path+"/frameToolbar.rml");
    auto* info=context.LoadDocument(path+"/gameInfo.rml");
    auto* doc=context.LoadDocument(path+"/"+page+".rml");
    if(!doc || !frame || !info)throw std::runtime_error("missing layout for "+page);
    for(auto* layer:{frame,info,doc})layer->SetProperty("pointer-events","none");
    frame->Show();
    info->Show();
    doc->Show();
    const bool lisu=std::filesystem::exists(path+"/../fonts/pal4-lisu.ttf");
    for(auto [w,h]:{std::array{800,600},std::array{1280,800},std::array{1600,900},
                    std::array{1920,1080},std::array{2560,1440},std::array{3840,2160},
                    std::array{3440,1440},std::array{1280,1024},std::array{720,720},
                    std::array{800,1000},std::array{576,768},std::array{432,768},std::array{800,600}}) {
        const float scale=pal4::rmlui::UiViewport(w,h).Scale();
        const float width=w/scale,padding=(width-800)/2,extra=(h/scale-600)/2;
        context.SetDimensions({w,h});
        context.SetDensityIndependentPixelRatio(scale);
        context.Update();
        CheckSidebar(*doc,scale,captions);
        if(page=="RoleStateWindow")continue;
        auto check=[&](const std::string& name,float x,float y,float sx,float sy,bool hit=false) {
            auto* e=doc->QuerySelector("[data-name="+name+"]");
            if(!e)throw std::runtime_error("missing "+name);
            const auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto extent=e->GetBox().GetSize(Rml::BoxArea::Border);
            if(std::abs(p.x-x*scale)>1 || std::abs(p.y-y*scale)>1 ||
               std::abs(extent.x-sx*scale)>1 || std::abs(extent.y-sy*scale)>1)
                throw std::runtime_error("bounds: "+name+" at "+std::to_string(w)+"x"+std::to_string(h));
            if(hit) {
                const auto center=p+extent*.5f;
                context.ProcessMouseMove(int(center.x),int(center.y),0);
                context.Update();
                if(context.GetElementAtPoint(center)!=e || !e->IsPseudoClassSet("hover"))
                    throw std::runtime_error("hit: "+name);
            }
            return e;
        };
        if(page=="SystemSetting"){
            const float height=h/scale;
            check("Root",0,0,width,height-75);
            check("SettingWindow0",padding+41,0,643,126);
            check("SettingWindow1",padding+40,125,642,135);
            check("SettingWindow2",padding+40,257,641,227);
            check("Savewindowblanknew",padding+9,0,700,39);
            check("kuang",width-80,height-411,80,374);
            check("BtnSaveData",width-57,height-387,52,52,true);
            check("BtnLoadData",width-71,height-296,52,52,true);
            check("BtnSystemSetting",width-56,height-214,52,52,true);
            check("BtnExit",width-68,height-137,60,60,true);
            CheckSystemText(context,*doc,lisu);
            continue;
        }
        for(auto name:{"staticTime","staticGameTime"})CheckHeading(CheckCaption(*info,name),scale,Heading::clock);
        if(page=="EquipmentWindow" || page=="magicWindow")
            CheckHeading(doc->QuerySelector("[data-name=StaticRoleName].hd-character-name .content"),scale,Heading::role);
        if(page=="magicWindow"){
            for(auto name:{"dianshuzi","dianshuzi1","dianshuzi12","jinengmingcheng1"})
                CheckHeading(CheckCaption(*doc,name),scale,Heading::magic);
        }else if(page=="MissionWindow"){
            Rml::ElementList labels;
            doc->QuerySelectorAll(labels,".caption-glyph.caption-lilac");
            if(labels.size()!=3)throw std::runtime_error("missing mission headings");
            for(auto* label:labels)CheckHeading(label,scale,Heading::mission);
        }else{
            Rml::ElementList columns;
            doc->QuerySelectorAll(columns,".inventory-column-label");
            if(columns.size()!=(page=="SmithWindow"?9u:2u))throw std::runtime_error("missing column headings: "+page);
            for(auto* label:columns)CheckHeading(label,scale,Heading::column);
            if(page!="EquipmentWindow"){
                Rml::ElementList categories;
                doc->QuerySelectorAll(categories,".caption-glyph.caption-brown");
                if(categories.size()!=(page=="SmithWindow"?11u:6u))throw std::runtime_error("missing brown headings: "+page);
                for(auto* label:categories)CheckHeading(label,scale,Heading::brown,lisu);
            }
        }
        // Cancel a close-button gesture, then navigate back to a category.
        // Focus changes must not lift the translucent rail over the icons.
        auto* close=frame->QuerySelector("[data-name=btnClose]");
        if(!close)throw std::runtime_error("missing close button");
        const auto pos=close->GetAbsoluteOffset(Rml::BoxArea::Border)+close->GetBox().GetSize(Rml::BoxArea::Border)*.5f;
        context.ProcessMouseMove(int(pos.x),int(pos.y),0);
        context.Update();
        if(context.GetElementAtPoint(pos)!=close)throw std::runtime_error("close button obscured");
        context.ProcessMouseButtonDown(0,0);
        context.ProcessMouseMove(w/2,h/2,0);
        context.ProcessMouseButtonUp(0,0);
        context.Update();
        if(frame->GetZIndex()>=doc->GetZIndex())throw std::runtime_error("frame overlaps "+page);
        auto category=[&](const std::string& name,float y) {
            auto* button=check(name,width-76,y,65,65,true);
            if(!button->QuerySelector(".sequence-frame[data-sequence-frame=\"1\"]"))
                throw std::runtime_error("missing hover frame: "+name);
        };
        if(page=="SmithWindow"){
            check("WindowEquipment",padding+8,0,379,237);
            check("WindowPrescription",padding+338,0,379,237);
            check("WindowEquipmentInfo",padding+39,235,321,131);
            check("WindowPrescriptionInfo",padding+369,235,321,131);
            check("WindowEquipmentAttr",padding+39,365,321,150);
            check("WindowPrescriptionAttr",padding+369,365,321,150);
            check("ListEquipment",padding+47,35,306,189);
            check("ListPrescription",padding+377,35,306,189);
            check("ButtonLeft",padding+48,2,28,34,true);
            check("ButtonRight",padding+322,2,28,34,true);
            category("ButtonFound",165);category("ButtonSmithery",221);category("ButtonAddMagic",273);
        }else if(page=="MissionWindow"){
            check("PanelPicture",padding+39,71,322,328);
            check("PanelDesc",padding+37,396,325,106);
            check("ListWindow",padding+338,0,379,509);
            check("PanelScenario",padding+8,0,379,509);
            check("List",padding+383,35,300,461);
            check("ListStory",padding+53,35,300,461);
            category("BtnMission",165);category("BtnScenario",221);
        }else if(page=="EquipmentWindow") {
            check("PanelList",338+padding,0,379,199);
            check("PanelDesc",369+padding,180,321,103);
            check("PanelProp",369+padding,282,321,103);
            check("List",379+padding,35,304,135);
            check("BtnLeftArrow",378+padding,2,28,34,true);
            check("BtnRightArrow",652+padding,2,28,34,true);
            // Portrait and stats stay on the same strip as the six slots,
            // even at the aspect ratio where the vertical offset saturates.
            const float row=385+2*extra-std::min(36.f,extra*.18f);
            auto* strip=check("ImageRoleDataPanel",0,row,706,137);
            if(!strip->QuerySelector("img[src$=kuang7.tga]"))
                throw std::runtime_error("missing joint stats and equipment frame");
            check("touxiang",12,row-44,169,185);
            check("StaticAttr1",189,row+5,72,23);
            constexpr float x[]{378,377,540,540,378,540}, y[]{14,55,55,14,95,95};
            constexpr float categories[]{229,289,349,414,484,165};
            for(int i=0;i<6;i++){
                category("BtnEquipmentClass"+std::to_string(i),categories[i]);
                auto* slot=check("ImageRoleEquip"+std::to_string(i+1),x[i],row+y[i],138,24,true);
                if(slot->GetParentNode()!=strip)throw std::runtime_error("detached slot");
            }
        } else if(page=="PropertyWindow") {
            check("PropertyWindow",338+padding,0,379,240);
            check("PropertyList",377+padding,35,306,189);
            check("PropertyWindow2",369+padding,236,321,131);
            check("PropertyWindow3",369+padding,366,321,105);
            category("NewProp",165);category("PropCure",230);category("Attack",289);
            category("Auxiliary",352);category("PropMaterial",414);category("PropScenario",484);
        } else {
            check("ImageWuling",27+padding,65,321,432);
            check("MagicInfoPanel",338+padding,0,378,277);
            check("EditMagicInfo",370+padding,275,321,131);
            check("EditMagicProp",370+padding,405,321,103);
            category("BtnStunt",165);category("BtnMagicWater",221);category("BtnMagicFire",276);
            category("BtnMagicThunder",332);category("BtnMagicAir",388);category("BtnMagicEarth",445);
        }
    }
    doc->Close();
    frame->Close();
    info->Close();
    context.Update();
    std::cout<<page<<" passed\n";
}
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    AdaptiveRenderer renderer;
    Rml::SystemInterface system;
    Rml::FontEngineInterface fonts;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if(!Rml::Initialise())return 2;
    auto gradient=pal4::rmlui::detail::CreateVerticalGradientFontEffectInstancer();
    Rml::Factory::RegisterFontEffectInstancer("vertical-gradient",gradient.get());
    auto outline=pal4::rmlui::detail::CreateRelativeOutlineInstancer();
    Rml::Factory::RegisterFontEffectInstancer("relative-outline",outline.get());
    int status=0;
    try {
        auto* context=Rml::CreateContext("adaptive-system",{800,600});
        if(!context)throw std::runtime_error("cannot create context");
        CheckPage(*context,argv[1],"EquipmentWindow",7);
        CheckPage(*context,argv[1],"PropertyWindow",7);
        CheckPage(*context,argv[1],"magicWindow",3);
        CheckPage(*context,argv[1],"SmithWindow",4);
        CheckPage(*context,argv[1],"MissionWindow",3);
        CheckPage(*context,argv[1],"RoleStateWindow",1);
        CheckPage(*context,argv[1],"SystemSetting",4);
        CheckPortrait(*context,argv[1]);
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        status=1;
    }
    Rml::Shutdown();
    return status;
}
