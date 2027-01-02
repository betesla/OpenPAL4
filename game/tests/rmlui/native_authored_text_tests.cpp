#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/forge_columns.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/slot_list_view.h"
#include "ui/rmlui/views/original_image.h"
#include <algorithm>
#include <cmath>
#include "ui/rmlui/views/inventory_view.h"
#include "ui/rmlui/views/property_view.h"
#include "ui/rmlui/views/role_state_view.h"
#include "ui/rmlui/views/system_menu_view.h"
#include "core/characters/native_player_display_name.h"
#include "core/inventory/trade_window_page_presentation.h"
#include "ui/game/tutorial_assets.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/StringUtilities.h>
#include <d3d9.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
void Capture(pal4::test::NativeFrameSession& frame,pal4::rmlui::D3D9Host& host,
             const std::function<void()>& draw,const std::filesystem::path& output,
             const std::string& name,int width,int height){
    Check(frame.Begin(),"authored text camera begin");host.Draw(draw);const auto pixels=frame.ReadPixels();
    Check(pixels.size()==std::size_t(width)*height*4,"authored text GPU capture size");
    const auto file=output/(name+".rgba");std::ofstream raw(file,std::ios::binary);
    raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"authored text capture");
    std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
}
void CheckVariant(Rml::ElementDocument& doc,const std::string& control,unsigned value){
    auto* container=doc.QuerySelector("[data-name='"+control+"']");Check(container!=nullptr,"caption control missing");
    Rml::ElementList variants;container->QuerySelectorAll(variants,"[data-variant]");unsigned visible{};
    for(auto* variant:variants)if(variant->IsVisible()){
        ++visible;Check(variant->GetAttribute<Rml::String>("data-variant","")==std::to_string(value),"wrong caption variant is visible");
    }
    Check(visible==1,"caption must show exactly one declared value");
}
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,const std::filesystem::path& output,int width,int height){
    std::filesystem::create_directories(output);
    pal4::portable::UiReader reader=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
        const auto path=(original/std::filesystem::path(name)).lexically_normal();
        std::ifstream file(path,std::ios::binary);if(!file)return std::nullopt;
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file),{});
    };
    pal4::test::NativeFrameSession frame;Check(frame.Start(width,height),"modern command device");
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string(),reader);
    host.Context().SetDimensions({width,height});
    auto view=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"CombatActionConsoleWindow");
    constexpr std::array names{"BtnAttack","BtnDefend","BtnStunt","BtnMagic","BtnArticle","BtnFlee"};
    constexpr std::array source_names{"zhangdou","fanyu","jineng","shuanniu","wupinanniu","taopao"};
    pal4::portable::DialogAssets source(reader);
    for(unsigned n=0;n<names.size();++n){
        view->SetEnabled(names[n],true);view->SetVisible(names[n],true);
        std::array<pal4::portable::UiImage,4> images;
        for(unsigned state=0;state<4;++state)images[state]=pal4::portable::ResolveTutorialImage(source,"jingquedianji0",std::string(source_names[n])+std::to_string(state+1));
        view->SetButtonImages(names[n],images);
    }
    view->SetVisible("StaticControlPanel",true);view->SetPresented(true);
    auto* document=host.Context().GetDocument(0);Rml::ElementList buttons;
    document->QuerySelectorAll(buttons,".command-button");Check(buttons.size()==6,"command text button count");
    for(auto* button:buttons){
        auto* text=button->QuerySelector(".content");Check(text&&text->GetNumChildren()==1,"command literal was lost");
        Rml::ElementList images;button->QuerySelectorAll(images,".sprite img");Check(images.size()==8,"command face/rim layers");
        for(auto* image:images)Check(image->GetAttribute<Rml::String>("src","").starts_with("../skins/command-"),"source image replaced authored command skin");
    }
    unsigned clicks{};
    view->BindInput([&](const auto& event){if(event.kind==pal4::portable::ControlPointerEvent::Kind::activate)++clicks;});
    auto capture=[&](const char* name){
        Check(frame.Begin(),"command camera begin");host.Draw([&]{view->Draw(0);});
        auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"command GPU readback");
        std::ofstream raw(output/(std::string(name)+".rgba"),std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"command capture");
        std::ofstream(output/(std::string(name)+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
    };
    const auto center=[&](const char* name){const auto r=view->Rectangle(name);return std::array{r[0]+r[2]/2,r[1]+r[3]/2};};
    view->PointerMove(-1000,-1000);capture("normal");
    for(const auto* name:names){const auto p=center(name);Check(view->HitControl(p[0],p[1])==name,"command alpha hit/anchor");view->PointerMove(p[0],p[1]);view->PointerDown();view->PointerUp();}
    Check(clicks==6,"command synchronous activation");
    if(auto* focused=host.Context().GetFocusElement())focused->Blur();
    const auto point=center(names[0]);view->PointerMove(point[0],point[1]);capture("hover");view->PointerDown();capture("pressed");view->PointerUp();Check(clicks==7,"command pressed release");
    for(const auto* name:names)view->SetEnabled(name,false);
    capture("disabled");view->PointerDown();view->PointerUp();Check(clicks==7,"disabled command activated");
    view->SetPresented(false);host.Context().Update();Check(host.Context().GetNumDocuments()==0,"command document retirement");
    for(const auto* page:{"CombatMagicSelectWindow","CombatPropertySelectWindow","CombatStuntSelectWindow"}){
        auto selector=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,page);
        selector->SetPresented(true);selector->SetVisible("WinSelect",true);
        selector->SetTextColour("WinSelect",0xffff0000u);
        const bool magic=std::string_view(page)=="CombatMagicSelectWindow",property=std::string_view(page)=="CombatPropertySelectWindow";
        const std::vector<std::string> names=magic?std::vector<std::string>{"BtnWater","BtnFire","BtnThunder","BtnAir","BtnEarth"}:property?std::vector<std::string>{"BtnCure","BtnAuxiliary","BtnAttackable"}:std::vector<std::string>{};
        auto* doc=host.Context().GetDocument(0);
        auto* badge=doc->QuerySelector(".battle-badge-label");
        Check(badge&&badge->GetInnerRML()==(magic?"术":property?"物":"技"),"battle selector badge literal mismatch");
        unsigned activations{};selector->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)++activations;});
        for(const auto& name:names){
            selector->SetVisible(name,true);selector->SetEnabled(name,true);
            auto* button=doc->QuerySelector("[data-name='"+name+"']");
            auto* content=button->QuerySelector(".content");Check(content!=nullptr,"battle category literal text missing");
            const auto colour=content->GetProperty("color")->Get<Rml::Colourb>();
            Check(colour.red!=255||colour.green!=0||colour.blue!=0,"ancestor recoloured an authored category label");
            const auto r=selector->Rectangle(name);
            const float density=std::min(width/800.f,height/600.f);
            Check(content->GetFirstChild()!=nullptr,"battle category text node missing");
            const auto& computed=content->GetComputedValues();
            const Rml::TextShapingContext shaping{computed.language(),computed.direction(),computed.font_kerning(),computed.letter_spacing()};
            const float text_extent=float(Rml::GetFontEngineInterface()->GetStringWidth(content->GetFontFaceHandle(),content->GetInnerRML(),shaping));
            Check(text_extent>0&&text_extent<=button->GetBox().GetSize(Rml::BoxArea::Border).x-2*density,"battle category text plus outline exceeds source button width");
            selector->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);selector->PointerDown();
            if(name==names.front())Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-pressed",width,height);
            selector->PointerUp();
        }
        Check(activations==names.size(),"category text layer blocked input");selector->PointerMove(-1000,-1000);
        if(auto* focused=host.Context().GetFocusElement())focused->Blur();
        Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-normal",width,height);
        for(const auto& name:names)selector->SetHighlighted(name,true);
        Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-hover",width,height);
        for(const auto& name:names){selector->SetHighlighted(name,false);selector->SetSelected(name,true);}
        Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-selected",width,height);
        if(!names.empty()){
            const auto r=selector->Rectangle(names.front());selector->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);selector->PointerDown();
            Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-selected-pressed",width,height);
            auto* button=doc->QuerySelector("[data-name='"+names.front()+"']");Check(button->QuerySelector(".pressed")->IsVisible()&&!button->QuerySelector(".selected")->IsVisible(),"selected category obscured pressed state");selector->PointerUp();selector->Update(0);
        }
        for(const auto& name:names){auto* button=doc->QuerySelector("[data-name='"+name+"']");Check(button->QuerySelector(".selected")->IsVisible()&&!button->QuerySelector(".normal")->IsVisible(),"battle category lost selected state");selector->SetEnabled(name,false);}
        Capture(frame,host,[&]{selector->Draw(0);},output,std::string(page)+"-text-disabled",width,height);
        for(const auto& name:names){
            auto* button=doc->QuerySelector("[data-name='"+name+"']");Check(button->QuerySelector(".disabled")->IsVisible()&&!button->QuerySelector(".selected")->IsVisible(),"selected battle category hid disabled state");
            const auto r=selector->Rectangle(name);selector->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);selector->PointerDown();selector->PointerUp();
        }
        Check(activations==names.size()+(names.empty()?0u:1u),"disabled category activated");selector.reset();host.Context().Update();
    }
    {
        auto roles=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"CombatRoleState");
        roles->SetVisible("PanelRoleState",true);
        constexpr std::array frames{"zhangdoukuang","zhangdoukuang2","touxiangkuang3"};
        for(unsigned i=1;i<=3;++i){roles->SetVisible("ImageFrame"+std::to_string(i),true);roles->SetVisible("BtnSubstitution"+std::to_string(i),true);roles->SetEnabled("BtnSubstitution"+std::to_string(i),true);
            roles->SetText("StaticRoleHp"+std::to_string(i),"77 / 100");roles->SetText("StaticRoleRage"+std::to_string(i),"33 / 50");roles->SetText("StaticRoleMp"+std::to_string(i),"66 / 80");
            roles->SetImage(frames[i-1],pal4::portable::ResolveTutorialImage(source,"kuang20","touxiangkuang"));}
        roles->SetPresented(true);auto* doc=host.Context().GetDocument(0);Rml::ElementList meters;doc->QuerySelectorAll(meters,".battle-meter-label");Check(meters.size()==9,"three actor frames must retain nine meter labels");
        for(const auto* name:frames){auto* control=doc->QuerySelector("[data-name='"+std::string(name)+"']");Check(control->QuerySelector("img")->GetAttribute<Rml::String>("src","").starts_with("../skins/battle-text-"),"legacy frame update restored baked meter letters");}
        unsigned activations{};roles->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)++activations;});
        Capture(frame,host,[&]{roles->Draw(0);},output,"battle-meters-substitution-normal",width,height);
        for(unsigned i=1;i<=3;++i){const auto n="BtnSubstitution"+std::to_string(i);const auto r=roles->Rectangle(n);roles->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);roles->PointerDown();roles->PointerUp();roles->SetHighlighted(n,true);}
        Check(activations==3,"substitution text blocked actor input");
        Capture(frame,host,[&]{roles->Draw(0);},output,"battle-meters-substitution-hover",width,height);
        for(unsigned i=1;i<=3;++i)roles->SetEnabled("BtnSubstitution"+std::to_string(i),false);
        Capture(frame,host,[&]{roles->Draw(0);},output,"battle-meters-substitution-disabled",width,height);
        roles.reset();host.Context().Update();
    }
    {
        auto ending=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"CombatEndingWindow");
        const std::array<std::string,4> names{"云天河","慕容紫英","韩菱纱","柳梦璃"};
        constexpr std::array images{"yuntianheheng","murongziyinheng","hanlingshaheng","liumengliheng"};
        for(unsigned i=0;i<4;++i){ending->SetText("ImgName"+std::to_string(i),names[i]);ending->SetText("StaticName"+std::to_string(i),"45");ending->SetVisible("PanelRole"+std::to_string(i),true);}
        ending->SetPresented(true);
        auto check_names=[&](const std::array<std::string,4>& expected){
            auto* doc=host.Context().GetDocument(0);
            for(unsigned i=0;i<4;++i){auto* caption=doc->QuerySelector("[data-name='ImgName"+std::to_string(i)+"']");
                Check(caption&&caption->QuerySelector(".content")->GetInnerRML()==expected[i]&&!caption->QuerySelector("img"),"ending name restored baked image or lost actor text");
                Check(caption->QuerySelector(".ending-level-label")->GetInnerRML()=="级","ending name update removed level suffix");
                Check(doc->QuerySelector("[data-name='StaticName"+std::to_string(i)+"'] .content")->GetInnerRML()=="45","name update overwrote numeric level");
            }
        };
        for(unsigned i=0;i<4;++i)ending->SetImage("ImgName"+std::to_string(i),pal4::portable::ResolveTutorialImage(source,"zi0",images[i]));
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-names-initial",width,height);check_names(names);
        const auto before=ending->Rectangle("ImgName0");
        for(unsigned i=0;i<4;++i)ending->SetPosition("PanelRole"+std::to_string(i),{79.f+178.f*i,220.f});
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-names-expanded",width,height);
        const auto after=ending->Rectangle("ImgName0");Check(std::abs(after[1]-before[1]-190.f)<.5f,"ending name did not travel with animated panel");
        const std::array<std::string,4> renamed{"测试天河","真实队员","角色甲","角色乙"};
        for(unsigned i=0;i<4;++i)ending->SetText("ImgName"+std::to_string(i),renamed[i]);
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-names-renamed",width,height);check_names(renamed);
        ending->SetPresented(false);ending->SetPresented(true);
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-names-reopened",width,height);check_names(renamed);
        constexpr std::array rank_images{"tedeng","yideng","erdeng","sandeng","sideng"};
        constexpr std::array rank_words{"特\n等","一\n等","二\n等","三\n等","四\n等"};
        ending->SetVisible("PanelScoreLv",true);
        std::ofstream rank_lines(output/"ending-rank-line-bytes.txt");
        for(unsigned rank=0;rank<rank_images.size();++rank){
            ending->SetVariant("ImgScoreLv",rank);
            ending->SetImage("ImgScoreLv",pal4::portable::ResolveTutorialImage(source,"zi0",rank_images[rank]));
            Capture(frame,host,[&]{ending->Draw(0);},output,"ending-live-rank-"+std::to_string(rank),width,height);
            auto& doc=*host.Context().GetDocument(0);CheckVariant(doc,"ImgScoreLv",rank);
            auto* field=doc.QuerySelector("[data-name='ImgScoreLv']");
            Check(!field->QuerySelector("img"),"legacy ending rank request restored baked glyphs");
            auto* text=field->QuerySelector(".variant-active");
            const auto* node=dynamic_cast<Rml::ElementText*>(text->GetFirstChild());
            Check(node!=nullptr,"rank text node missing");
            const auto& lines=node->GetLines();Check(lines.size()==2,"rank text must render as two vertical lines");
            // Layout lines retain trailing formatting whitespace. Compare the
            // actual glyphs after the library trims only line-edge whitespace.
            const std::string expected=rank_words[rank];
            for(const auto& line:lines){rank_lines<<rank<<":";for(unsigned char byte:line.text)rank_lines<<" "<<std::hex<<unsigned(byte);rank_lines<<std::dec<<"\n";}
            const auto first_line=Rml::StringUtilities::StripWhitespace(lines[0].text);
            const auto second_line=Rml::StringUtilities::StripWhitespace(lines[1].text);
            Check(first_line==expected.substr(0,3)&&second_line==expected.substr(4),"rendered rank glyphs differ from original cache order");
            Check(std::abs((lines[1].position.y-lines[0].position.y)/std::min(width/800.f,height/600.f)-44.f)<.5f,"rank lines lost original vertical spacing");
            const auto& computed=text->GetComputedValues();
            const Rml::TextShapingContext shaping{computed.language(),computed.direction(),computed.font_kerning(),computed.letter_spacing()};
            const std::string first=std::string(rank_words[rank]).substr(0,3);
            const float extent=float(Rml::GetFontEngineInterface()->GetStringWidth(text->GetFontFaceHandle(),first,shaping));
            Check(extent>0&&extent<=field->GetBox().GetSize(Rml::BoxArea::Border).x-2*std::min(width/800.f,height/600.f),"ending rank glyph does not fit source width with outline");
        }
        const auto rank_before=ending->Rectangle("ImgScoreLv");
        ending->SetPosition("PanelScoreLv",{0,180});
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-live-rank-moved",width,height);
        const auto rank_after=ending->Rectangle("ImgScoreLv");
        Check(std::abs(rank_after[1]-rank_before[1]-180.f)<.01f,"rank text did not travel with animated parent");
        ending->SetPresented(false);ending->SetPresented(true);
        Capture(frame,host,[&]{ending->Draw(0);},output,"ending-live-rank-reopened",width,height);
        CheckVariant(*host.Context().GetDocument(0),"ImgScoreLv",4);
        Check(std::abs(ending->Rectangle("ImgScoreLv")[1]-rank_after[1])<.01f,"rank animation position lost on reopen");
        std::ofstream(output/"ending-rank-receipt.json")<<R"({"status":"passed","report_ranks":5,"legacy_image_requests_preserve_text":true,"parent_motion_design_pixels":180,"reopen_variant_and_position":true,"scope":"modern GPU presentation; full gameplay ending sequence pending"})";
        ending.reset();host.Context().Update();
    }
    {
        auto trade=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"TradeWindow");
        trade->SetPresented(true);
        constexpr std::array families{pal4::TradePageFamily::Equipment,pal4::TradePageFamily::Property,pal4::TradePageFamily::Prescription};
        constexpr std::array counts{8u,5u,3u};
        for(unsigned family=0;family<families.size();++family)for(unsigned category=0;category<counts[family];++category){
            const auto key=pal4::TradePageCaptionKey(families[family],category);
            trade->SetVariant("StaticGoodsType",key);
            trade->SetImage("StaticGoodsType",pal4::portable::ResolveTutorialImage(source,"zi0","rongzhutupu"));
            Capture(frame,host,[&]{trade->Draw(0);},output,"trade-category-"+std::to_string(key),width,height);
            auto& doc=*host.Context().GetDocument(0);
            CheckVariant(doc,"StaticGoodsType",key);
            Check(!doc.QuerySelector("[data-name='StaticGoodsType']")->QuerySelector("img"),"legacy trade image restored baked category text");
        }
        const std::array<std::vector<float>,5> fractions{{{.45f,.25f,.20f},{.38f,.20f,.15f,.17f},{.45f,.15f,.15f,.15f},{.40f,.30f,.20f},{.40f,.30f,.20f}}};
        const std::array<std::vector<std::string>,5> labels{{{"名称","等级","价格"},{"名称","数量","存量","价格"},{"名称","类别","等级","价格"},{"名称","需要潜力","价格"},{"名称","需要灵蕴","价格"}}};
        for(unsigned mode=0;mode<fractions.size();++mode){
            trade->SetListRows("List",{});
            trade->SetVariant("List",mode);
            std::vector<pal4::portable::ControlListColumn> columns;
            for(const auto fraction:fractions[mode])columns.push_back({"",fraction,pal4::portable::ResolveTutorialImage(source,"zi0","mingcheng")});
            trade->SetListColumns("List",columns,true);
            std::vector<pal4::portable::ControlListRow> rows(30);
            for(unsigned row=0;row<rows.size();++row){rows[row].key=row;rows[row].cells.resize(columns.size());for(auto& cell:rows[row].cells)cell.text="123";}
            trade->SetListRows("List",rows);
            auto check_header=[&]{
                auto& doc=*host.Context().GetDocument(0);CheckVariant(doc,"List",mode);
                auto* list=doc.QuerySelector("[data-name='List']");
                auto* content=list->QuerySelector(".control-list-content");
                Check(content&&!content->QuerySelector(".control-list-header"),"authored trade headers entered transient row container");
                Rml::ElementList headers;list->QuerySelector(".variant-active")->QuerySelectorAll(headers,".inventory-column-label");
                Check(headers.size()==columns.size(),"trade header count differs from actual row columns");
                const auto snapshot=trade->ListSnapshot("List");
                Check(snapshot.column_widths.size()==columns.size(),"trade row columns missing");
                const auto origin=list->GetAbsoluteOffset(Rml::BoxArea::Border);
                const float scale=std::min(width/800.f,height/600.f);float left=2;
                for(unsigned column=0;column<headers.size();++column){
                    Check(headers[column]->GetInnerRML()==labels[mode][column],"wrong trade header wording");
                    Check(std::abs((headers[column]->GetAbsoluteOffset(Rml::BoxArea::Border).x-origin.x)/scale-left)<1.5f,"trade header does not follow actual row column start");
                    Check(std::abs(headers[column]->GetBox().GetSize(Rml::BoxArea::Border).x/scale-snapshot.column_widths[column])<1,"trade header width differs from row column");
                    left+=snapshot.column_widths[column];
                }
                Rml::ElementList images;content->QuerySelectorAll(images,"img");
                for(auto* image:images)Check(image->GetAttribute<Rml::String>("src","")!=pal4::rmlui::OriginalImageUri(*columns[0].image),"trade rows restored baked column labels");
            };
            Capture(frame,host,[&]{trade->Draw(0);},output,"trade-columns-"+std::to_string(mode),width,height);check_header();
            Check(trade->ListSnapshot("List").maximum>0,"trade scroll fixture must overflow");
            trade->ScrollListRow("List",29,true);
            Capture(frame,host,[&]{trade->Draw(0);},output,"trade-columns-scrolled-"+std::to_string(mode),width,height);check_header();
            Check(trade->ListSnapshot("List").scroll>0,"trade rows did not scroll");
            trade->SetListRows("List",{});
            Capture(frame,host,[&]{trade->Draw(0);},output,"trade-columns-empty-"+std::to_string(mode),width,height);check_header();
            trade->SetListRows("List",rows);trade->SetPresented(false);trade->SetPresented(true);
            Capture(frame,host,[&]{trade->Draw(0);},output,"trade-columns-reopened-"+std::to_string(mode),width,height);check_header();
            CheckVariant(*host.Context().GetDocument(0),"StaticGoodsType",514);
        }
        trade.reset();host.Context().Update();
        std::ofstream(output/"trade-caption-receipt.json")<<R"({"status":"passed","category_variants":16,"column_layouts":5,"actual_row_widths":true,"scroll_empty_rebuild_reopen":true,"legacy_image_requests":true,"scope":"modern presentation and source column geometry; full gameplay pending"})";
    }
    {
        auto save=pal4::rmlui::CreateSlotListView(host.Context(),assets.generic_string(),reader,{},pal4::portable::SlotListKind::save);
        for(int page=0;page<10;++page)save->SetPageLabel(page,std::to_string(page*10+1)+"~"+std::to_string(page*10+10));
        save->SetPresented(true);
        auto check_heading=[&]{
            auto* label=host.Context().GetDocument(0)->QuerySelector("[data-name='chucunyouxi']");
            Check(label&&!label->QuerySelector("img"),"save heading restored baked sprite");
            auto* text=label->QuerySelector(".slot-list-heading");Check(text&&text->GetInnerRML()=="储存进度","save heading literal differs from original");
            const auto& computed=text->GetComputedValues();
            const Rml::TextShapingContext shaping{computed.language(),computed.direction(),computed.font_kerning(),computed.letter_spacing()};
            const float extent=float(Rml::GetFontEngineInterface()->GetStringWidth(text->GetFontFaceHandle(),text->GetInnerRML(),shaping));
            Check(extent>0&&extent<=label->GetBox().GetSize(Rml::BoxArea::Border).x,"save heading exceeds source rectangle");
        };
        Capture(frame,host,[&]{save->Draw(0);},output,"save-live-heading",width,height);check_heading();
        save->SetPage(9);
        Capture(frame,host,[&]{save->Draw(0);},output,"save-live-heading-page9",width,height);check_heading();
        save->SetPresented(false);save->SetPresented(true);
        Capture(frame,host,[&]{save->Draw(0);},output,"save-live-heading-reopened",width,height);check_heading();
        Check(save->Snapshot().page==9,"save heading migration lost selected page on reopen");
        save.reset();host.Context().Update();
    }
    {
        auto picture=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"PictureViewWindow");
        picture->SetPresented(true);
        unsigned activations{};picture->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)++activations;});
        constexpr std::array names{"BtnLeft","BtnRight"};
        constexpr std::array words{"上一页","下一页"};
        for(unsigned i=0;i<names.size();++i){
            picture->SetEnabled(names[i],true);
            std::array<pal4::portable::UiImage,4> old;
            for(unsigned state=0;state<4;++state)old[state]=source.Image("imagesets/biaoti2_0.imageset",std::string(i?"xiayiye":"shangyiye")+std::array{"1","2","no","3"}[state]);
            picture->SetButtonImages(names[i],old);
        }
        auto check_buttons=[&]{
            auto* doc=host.Context().GetDocument(0);
            for(unsigned i=0;i<names.size();++i){
                auto* button=doc->QuerySelector("[data-name='"+std::string(names[i])+"']");
                Check(button&&button->QuerySelector(".content")->GetInnerRML()==words[i],"gallery page button lost authored wording");
                Rml::ElementList images;button->QuerySelectorAll(images,"img");Check(images.size()==4,"gallery page button state count");
                for(auto* image:images)Check(image->GetAttribute<Rml::String>("src","").starts_with("../buttons/"),"legacy gallery request restored baked button");
                const auto r=picture->Rectangle(names[i]);Check(std::abs(r[2]-106.f)<.01f&&std::abs(r[3]-45.f)<.01f,("page text migration changed source hit size: "+std::to_string(r[2])+"x"+std::to_string(r[3])).c_str());
            }
        };
        Capture(frame,host,[&]{picture->Draw(0);},output,"gallery-page-buttons-normal",width,height);check_buttons();
        {const auto r=picture->Rectangle("BtnLeft");std::ofstream(output/"gallery-page-button-geometry.json")<<std::setprecision(9)<<"{\"width\":"<<r[2]<<",\"height\":"<<r[3]<<",\"tolerance_design_pixels\":0.01}";}

        for(const auto* name:names){const auto r=picture->Rectangle(name);picture->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);Check(picture->HitControl(r[0]+r[2]*.5f,r[1]+r[3]*.5f)==name,"gallery page button hit geometry");picture->PointerDown();picture->PointerUp();}
        Check(activations==2,"gallery live button text blocked page activation");
        if(auto* focused=host.Context().GetFocusElement())focused->Blur();
        for(const auto* name:names)picture->SetHighlighted(name,true);
        Capture(frame,host,[&]{picture->Draw(0);},output,"gallery-page-buttons-hover",width,height);
        for(const auto* name:names)picture->SetHighlighted(name,false);
        auto* doc=host.Context().GetDocument(0);
        for(const auto* name:names)doc->QuerySelector("[data-name='"+std::string(name)+"']")->SetPseudoClass("active",true);
        Capture(frame,host,[&]{picture->Draw(0);},output,"gallery-page-buttons-pressed",width,height);
        for(const auto* name:names){doc->QuerySelector("[data-name='"+std::string(name)+"']")->SetPseudoClass("active",false);picture->SetEnabled(name,false);}
        Capture(frame,host,[&]{picture->Draw(0);},output,"gallery-page-buttons-disabled",width,height);
        for(const auto* name:names){const auto r=picture->Rectangle(name);picture->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);picture->PointerDown();picture->PointerUp();}
        Check(activations==2,"disabled gallery button activated");
        picture->SetPresented(false);picture->SetPresented(true);
        Capture(frame,host,[&]{picture->Draw(0);},output,"gallery-page-buttons-reopened",width,height);check_buttons();
        for(const auto* name:names)Check(!picture->IsEnabled(name),"gallery disabled state lost on reopen");
        picture.reset();host.Context().Update();
    }
    unsigned shared_buttons{};
    for(const auto* page:{"CommonDialog","CommonDialog2","SystemSetting","TradeWindow","TutorialWindow","PalTestWindow"}){
        // Prompt, system and tutorial have distinct game controllers. Inspect
        // their shared production Session instead of constructing a wrong controller.
        pal4::rmlui::Session shared(host.Context(),assets.generic_string());
        shared.Open("shared",(assets/"layouts"/(std::string(page)+".rml")).generic_string());
        if(std::string_view(page)=="TradeWindow"){
            shared.SetImage("shared","LabelMoney",pal4::rmlui::OriginalImageUri(pal4::portable::ResolveTutorialImage(source,"zi0","bengcizongjijinqian")));
            auto& label=shared.Element("shared","LabelMoney");
            Check(!label.QuerySelector("img")&&label.QuerySelector(".caption-glyph")->GetInnerRML()=="本次总计金钱","trade total caption lost exact source wording or restored baked image");
        }
        shared.Resize(width,height);auto* doc=&shared.Document("shared");Rml::ElementList authored;
        doc->QuerySelectorAll(authored,".text-button");
        for(auto* button:authored){
            const auto name=button->GetAttribute<Rml::String>("data-name","");
            const auto skin=button->QuerySelector(".normal")->GetAttribute<Rml::String>("src","");
            shared.SetEnabled("shared",name,true);shared.SetVisible("shared",name,true);
            shared.SetImage("shared",name,"original-packed-button.tga");
            Check(button->QuerySelector(".normal")->GetAttribute<Rml::String>("src","")==skin,"shared source update replaced authored skin");
            ++shared_buttons;
        }
        auto shared_capture=[&](const char* state){
            Check(frame.Begin(),"shared text camera begin");host.Draw([&]{host.Context().Update();host.Context().Render();});const auto pixels=frame.ReadPixels();
            Check(pixels.size()==std::size_t(width)*height*4,"shared text readback");
            const auto file=output/(std::string(page)+"-"+state+".rgba");
            std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"shared text capture");
            std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        };
        shared_capture("normal");
        for(auto* button:authored)button->SetPseudoClass("focus",true);
        shared_capture("highlight");
        for(auto* button:authored){button->SetPseudoClass("focus",false);button->SetClass("chosen",true);}
        shared_capture("selected");
        for(auto* button:authored)shared.SetEnabled("shared",button->GetAttribute<Rml::String>("data-name",""),false);
        shared_capture("disabled");
        shared.CloseAll();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"shared text document retirement");
    }
    Check(shared_buttons==19,"shared authored text coverage");
    for(const auto* page:{"PropertyWindow","EquipmentWindow"}){
        std::shared_ptr<pal4::portable::InventoryPageView> inventory;
        if(std::string_view(page)=="PropertyWindow")inventory=pal4::rmlui::CreatePropertyView(host.Context(),assets.generic_string(),reader);
        else inventory=pal4::rmlui::CreateEquipmentView(host.Context(),assets.generic_string(),reader);
        inventory->SetPresented(true);
        const std::string badge_name=std::string_view(page)=="PropertyWindow"?"NewProp":"BtnEquipmentClass5";
        inventory->SetEnabled(badge_name,true);inventory->SetVisible(badge_name,true);
        inventory->SetImage(badge_name,pal4::portable::ResolveTutorialImage(source,"jingquedianji0","xinzeng1"));
        auto* badge=host.Context().GetDocument(0)->QuerySelector("[data-name='"+badge_name+"']");
        auto* badge_text=badge->QuerySelector(".content");
        Check(badge_text&&badge_text->GetInnerRML()=="新","new badge live caption missing");
        Rml::ElementList badge_images;badge->QuerySelectorAll(badge_images,"img");
        Check(badge_images.size()==6,"new badge must preserve five source states and both hover frames");
        for(auto* image:badge_images)Check(image->GetAttribute<Rml::String>("src","").starts_with("../skins/new-badge-"),"source update restored baked new badge");
        for(unsigned state=0;state<5;++state){
            inventory->SetHighlighted(badge_name,state==1);inventory->SetSelected(badge_name,state==3);inventory->SetEnabled(badge_name,state!=4);
            if(state==2){const auto r=inventory->Rectangle(badge_name);inventory->PointerMove(r[0]+37,r[1]+43);inventory->PointerDown();}
            Capture(frame,host,[&]{inventory->Draw(0);},output,std::string(page)+"-new-badge-"+std::to_string(state),width,height);
            const auto parent=badge->GetAbsoluteOffset(Rml::BoxArea::Border),text=badge_text->GetAbsoluteOffset(Rml::BoxArea::Border);
            const float d=std::min(width/800.f,height/600.f);
            Check(std::abs((text.x-parent.x)/d-23)<1.1f&&std::abs((text.y-parent.y)/d-32)<1.1f,"new badge text escaped pouch surface");
            Check(badge_text->IsVisible(),"new badge state hid live words");
            if(state==2)Check(badge->QuerySelector(".pressed")->IsVisible()&&!badge->QuerySelector(".hover")->IsVisible(),"precise inventory button lost pressed state on mouse down");
            const auto lettered=frame.ReadPixels();badge_text->SetProperty("opacity","0");
            Capture(frame,host,[&]{inventory->Draw(0);},output,std::string(page)+"-new-badge-blank-"+std::to_string(state),width,height);
            const auto blank=frame.ReadPixels();badge_text->RemoveProperty("opacity");unsigned glyph_pixels{};
            for(int y=std::max(0,int(parent.y)-5);y<std::min(height,int(parent.y+70*d));++y)
                for(int x=std::max(0,int(parent.x)-5);x<std::min(width,int(parent.x+70*d));++x){
                    const auto n=(std::size_t(y)*width+x)*4;bool changed{};
                    for(unsigned c=0;c<3;++c)changed|=std::abs(int(lettered[n+c])-int(blank[n+c]))>5;
                    if(changed){++glyph_pixels;const float sx=(x-parent.x)/d,sy=(y-parent.y)/d;
                        Check(sx>=22&&sx<=52&&sy>=30&&sy<=56,"new badge glyph pixels escaped pouch surface");}
                }
            Check(glyph_pixels>10,"new badge text did not paint pixels");
            if(state==2){inventory->PointerUp();inventory->PointerMove(-1000,-1000);}
        }
        inventory->SetEnabled(badge_name,true);inventory->SetSelected(badge_name,false);inventory->SetHighlighted(badge_name,false);
        const unsigned categories=7u;
        for(unsigned category=0;category<categories;++category){
            inventory->SetVariant("PropertyClassImage",category);
            if(std::string_view(page)=="PropertyWindow"&&category<6){
                inventory->SetVariant("PropertyText",category);
                inventory->SetImage("PropertyText",pal4::portable::ResolveTutorialImage(source,"zi0","peidaia"));
            }
            Capture(frame,host,[&]{inventory->Draw(0);},output,std::string(page)+"-sidebar-"+std::to_string(category),width,height);
            CheckVariant(*host.Context().GetDocument(0),"PropertyClassImage",category);
            if(std::string_view(page)=="PropertyWindow"&&category<6)
                CheckVariant(*host.Context().GetDocument(0),"PropertyText",category);
        }
        if(std::string_view(page)=="EquipmentWindow"){
            pal4::PlayerManagerObjectState players;
            const std::array<std::string,4> names{"Custom A","Custom B","Custom C","Custom D"};
            for(unsigned i=0;i<names.size();++i){
                players.Word((i*sizeof(pal4::PlayerManagerSlotState)+0x9fcu)/4u)=reinterpret_cast<std::uint32_t>(names[i].c_str());
                const auto name=pal4::NativePlayerDisplayNameUtf8(players,i);Check(name==names[i],"name was derived from portrait instead of owned player data");
                inventory->SetText("StaticRoleName",name);
                inventory->SetImage("StaticRoleName",pal4::portable::ResolveTutorialImage(source,"zi0","yuntianhe"));
                auto* label=host.Context().GetDocument(0)->QuerySelector("[data-name='StaticRoleName']");
                Check(label&&label->QuerySelector(".content")->GetInnerRML()==name&&!label->QuerySelector("img"),"equipment player caption reverted to baked image");
            }
            inventory->SetText("StaticRoleName","慕容紫英");
        }
        std::vector<pal4::portable::InventoryRow> rows;
        for(unsigned i=0;i<30;++i)rows.push_back({i,"测试物品","12",false,false});
        for(unsigned pass=0;pass<3;++pass){
            inventory->SetRows(pass==1?std::span<const pal4::portable::InventoryRow>{}:std::span<const pal4::portable::InventoryRow>(rows));
            inventory->SetScroll(pass==2?100.f:0.f);
            Check(frame.Begin(),"inventory text camera begin");host.Draw([&]{inventory->Draw(0);});
            Rml::ElementList headings;host.Context().GetDocument(0)->QuerySelectorAll(headings,".inventory-column-label");
            Check(headings.size()==2&&headings[0]->GetInnerRML()=="名称","inventory rebuild discarded authored column labels");
            Check(headings[1]->GetInnerRML()==(std::string_view(page)=="PropertyWindow"?"数量":"等级"),"inventory column semantics changed");
            if(pass==2){
                const auto pixels=frame.ReadPixels();const auto file=output/(std::string(page)+"-headers.rgba");
                std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"inventory header capture");
                std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
            }
        }
        unsigned activated_rows{};
        inventory->BindInput([&](const pal4::portable::InventoryPointerEvent& event){
            if(event.kind==pal4::portable::InventoryPointerEvent::Kind::activate)++activated_rows;
        });
        inventory->SetScroll(0);inventory->Update(0);
        const auto list=inventory->Rectangle(std::string_view(page)=="PropertyWindow"?"PropertyList":"List");
        const auto state=inventory->Snapshot();
        inventory->PointerMove(list[0]+20,list[1]+state.area[0]+state.row_height/2);
        Check(inventory->HoveredSequence()==rows[0].sequence,"inventory header layer changed row hit coordinates");
        inventory->PointerDown();inventory->PointerUp();Check(activated_rows==1,"inventory dynamic subtree lost row activation");
        inventory->SetPresented(false);inventory->SetPresented(true);inventory->Update(0);
        Check(host.Context().GetDocument(0)->QuerySelector("[data-name='PropertyClassImage'] .variant-active")->GetAttribute<Rml::String>("data-variant","")==std::to_string(categories-1),"inventory reopen lost caption selection");
        Rml::ElementList reopened;host.Context().GetDocument(0)->QuerySelectorAll(reopened,".inventory-column-label");
        Check(reopened.size()==2,"inventory reopen lost column labels");
        inventory.reset();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"inventory header document retirement");
    }
    {
        auto magic=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,"magicWindow");
        magic->SetPresented(true);magic->SetText("StaticRoleName","韩菱纱");
        for(unsigned value=0;value<3;++value){magic->SetVariant("zuozi",value);
            Capture(frame,host,[&]{magic->Draw(0);},output,"magic-sidebar-"+std::to_string(value),width,height);
            CheckVariant(*host.Context().GetDocument(0),"zuozi",value);
        }
        magic->SetImage("StaticRoleName",pal4::portable::ResolveTutorialImage(source,"zi0","yuntianhe"));
        auto* name=host.Context().GetDocument(0)->QuerySelector("[data-name='StaticRoleName']");
        Check(name&&name->QuerySelector(".content")->GetInnerRML()=="韩菱纱"&&!name->QuerySelector("img"),"magic player caption reverted to baked image");
        Check(frame.Begin(),"magic text camera begin");host.Draw([&]{magic->Draw(0);});const auto pixels=frame.ReadPixels();
        std::ofstream raw(output/"magic-player-caption.rgba",std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"magic name capture");
        std::ofstream(output/"magic-player-caption.rgba.json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        magic->SetPresented(false);magic->SetPresented(true);
        name=host.Context().GetDocument(0)->QuerySelector("[data-name='StaticRoleName']");
        Check(name->QuerySelector(".content")->GetInnerRML()=="韩菱纱","magic reopen lost live name");
        magic.reset();host.Context().Update();
    }
    {
        auto roster=pal4::rmlui::CreateRoleStateView(host.Context(),assets.generic_string(),reader,{});
        const std::array<std::string,4> names{"云天河","韩菱纱","柳梦璃","慕容紫英"};
        for(unsigned i=0;i<4;++i)roster->SetText("RoleName"+std::to_string(i+1),names[i]);
        roster->SetPresented(true);
        auto* doc=host.Context().GetDocument(0);
        for(unsigned i=0;i<4;++i){
            const auto control="RoleName"+std::to_string(i+1);
            roster->SetImage(control,pal4::portable::ResolveTutorialImage(source,"kuang0","renwuanniu1"));
            auto* label=doc->QuerySelector("[data-name='"+control+"']");
            Check(label->QuerySelector(".content")->GetInnerRML()==names[i],"roster name text not presented");
            Rml::ElementList skins;label->QuerySelectorAll(skins,"img");
            for(auto* skin:skins)Check(skin->GetAttribute<Rml::String>("src","").starts_with("../skins/role-name-"),"roster source image replaced cleaned name bar");
        }
        unsigned step{};
        for(const auto appearance:{pal4::UiCaptionAppearance::normal,pal4::UiCaptionAppearance::selected,pal4::UiCaptionAppearance::hovered}){
            roster->SetCaptionAppearance("RoleName1",appearance);
            Check(frame.Begin(),"roster name camera begin");host.Draw([&]{roster->Draw(0);});
            auto* label=doc->QuerySelector("[data-name='RoleName1']");
            Check(label->QuerySelector(appearance==pal4::UiCaptionAppearance::normal?".name-normal":appearance==pal4::UiCaptionAppearance::selected?".name-selected":".name-hover")->IsVisible(),"roster semantic name appearance missing");
            const auto pixels=frame.ReadPixels();const auto file=output/("roster-name-"+std::to_string(step++)+".rgba");
            std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"roster name capture");
            std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        }
        roster->SetText("RoleName1","慕容紫英");
        roster->SetPresented(false);roster->SetPresented(true);
        auto* label=host.Context().GetDocument(0)->QuerySelector("[data-name='RoleName1']");
        Check(label->QuerySelector(".content")->GetInnerRML()=="慕容紫英"&&label->QuerySelector(".name-hover")->IsVisible(),"roster reopen lost text or appearance");
        roster.reset();host.Context().Update();
    }
    {
        auto system=pal4::rmlui::CreateSystemMenuView(host.Context(),assets.generic_string(),reader);
        system->SetPresented(true);
        system->SetOptions(true);
        system->BindOptions({},[&](unsigned index,float value,bool){system->SetSliderValue(index,value);});
        system->SetSliderValue(0,1.f); // zero volume, thumb at left
        system->SetSliderValue(1,0.f); // full volume, independently at right
        Capture(frame,host,[&]{system->Draw(0);},output,"system-audio-fill-endpoints",width,height);
        auto* systemDoc=host.Context().GetDocument(0);
        const auto fillWidth=[&](unsigned i){
            auto* fill=systemDoc->QuerySelector("[data-name='ScroolAudio"+std::to_string(i+1)+"'] .system-slider-fill");
            Check(fill!=nullptr,"system slider fill missing");
            return fill->GetBox().GetSize(Rml::BoxArea::Border).x;
        };
        Check(fillWidth(0)<.1f && fillWidth(1)>100.f,"system audio fill endpoints or independent channels incorrect");
        const auto thumb=system->ThumbRectangle(0),track=system->SliderRectangle(0);
        system->PointerMove(thumb[0]+thumb[2]*.5f,thumb[1]+thumb[3]*.5f);system->PointerDown();
        system->PointerMove(track[0]+track[2]*.5f,thumb[1]+thumb[3]*.5f);system->PointerUp();
        Capture(frame,host,[&]{system->Draw(0);},output,"system-audio-fill-drag",width,height);
        Check(fillWidth(0)>10.f && fillWidth(0)<fillWidth(1)-10.f && system->Snapshot().slider_values[1]==0.f,
              "dragging music did not update its fill independently of sound");
        system->SetOptions(false);system->BindOptions({},{});
        system->SetSourceImage("kuang",pal4::portable::ResolveTutorialImage(source,"duihuakuang0","xitonganniu"));
        Check(host.Context().GetDocument(0)->QuerySelector("[data-name='kuang'] img")->GetAttribute<Rml::String>("src","")=="../skins/system-sidebar-background.tga","underlying system sidebar restored baked duplicate labels");
        constexpr std::array system_names{"BtnSaveData","BtnLoadData","BtnSystemSetting","BtnExit"};
        constexpr std::array system_text{"储存","读取","系统","离开"};
        constexpr std::array system_images{"cucunyouxi1","duqujindu1","xitongsheding1","likaiyouxi1"};
        unsigned activations{};system->BindInput([&](unsigned){++activations;});
        for(unsigned i=0;i<4;++i){
            system->SetSourceImage(system_names[i],pal4::portable::ResolveTutorialImage(source,"duihuakuang0",system_images[i]));
            auto* button=host.Context().GetDocument(0)->QuerySelector("[data-name='"+std::string(system_names[i])+"']");
            Check(button&&button->QuerySelector(".content"),"system circle literal text node missing");
            Rml::ElementList lines;button->QuerySelectorAll(lines,".system-button-line");
            Check(lines.size()==2&&lines[0]->GetInnerRML()==system_text[i]&&lines[1]->GetInnerRML()==(i==2?"设定":"游戏"),"system circle must retain both authored lines");
            Rml::ElementList skins;button->QuerySelectorAll(skins,"img");
            Check(skins.size()==10,"system circle must retain shared face and source rim per state");
            for(auto* skin:skins)Check(skin->GetAttribute<Rml::String>("src","").starts_with("../skins/system-circle-"),"old source update replaced circle skin");
        }
        Capture(frame,host,[&]{system->Draw(0);},output,"system-circle-normal",width,height);
        for(const auto* name:system_names){
            auto* button=host.Context().GetDocument(0)->QuerySelector("[data-name='"+std::string(name)+"']");
            const auto y=(button->QuerySelector(".content")->GetAbsoluteOffset(Rml::BoxArea::Border).y-button->GetAbsoluteOffset(Rml::BoxArea::Border).y)/std::min(width/800.f,height/600.f);
            if(button->IsClassSet("hd-system-disc")){
                const float inset=button->IsClassSet("system-exit-button")?13.5f:10.f;
                Check(std::abs(y-inset)<=1.f,"incorrect HD circle text inset");
            }else Check(y>=6&&y<=12,"base widget stylesheet overrode authored circle text inset");
        }
        for(unsigned i=0;i<4;++i)system->SetHighlighted(i,true);
        Capture(frame,host,[&]{system->Draw(0);},output,"system-circle-highlight",width,height);
        for(unsigned i=0;i<4;++i){system->SetHighlighted(i,false);system->SetSelected(i,true);}
        Capture(frame,host,[&]{system->Draw(0);},output,"system-circle-selected",width,height);
        for(unsigned i=0;i<4;++i){
            const auto r=system->ButtonRectangle(i);system->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);
            system->PointerDown();
            if(i==0){Capture(frame,host,[&]{system->Draw(0);},output,"system-circle-selected-pressed",width,height);
                auto* button=host.Context().GetDocument(0)->QuerySelector("[data-name='BtnSaveData']");
                Check(button->QuerySelector(".pressed")->IsVisible()&&!button->QuerySelector(".selected")->IsVisible(),"selected circle obscured pressed state");}
            system->PointerUp();
        }
        Check(activations==4,"circle text layer blocked native system menu activation");
        system->PointerMove(-100,-100);
        for(unsigned i=0;i<4;++i)system->SetEnabled(i,false);
        Capture(frame,host,[&]{system->Draw(0);},output,"system-circle-disabled",width,height);
        for(unsigned i=0;i<4;++i){const auto r=system->ButtonRectangle(i);system->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);system->PointerDown();system->PointerUp();}
        Check(activations==4,"disabled system circle accepted activation");
        for(unsigned i=0;i<4;++i){system->SetEnabled(i,true);system->SetSelected(i,false);}
        system->PointerMove(-100,-100);
        for(unsigned mode:{0u,3u,1u,2u,0u}){
            if(mode==3)system->SetOptions(true);else if(mode)system->SetStorage(mode==2);else system->SetOptions(false);
            system->SetSourceImage("cucunyouxi",pal4::portable::ResolveTutorialImage(source,"zi0","chucunyouxi"));
            Check(frame.Begin(),"system variant camera begin");host.Draw([&]{system->Draw(0);});
            auto* title=host.Context().GetDocument(0)->QuerySelector("[data-name='cucunyouxi'] .variant-active");
            Check(title&&title->GetAttribute<Rml::String>("data-variant","")==std::to_string(mode),"system mode caption mismatch");
            CheckVariant(*host.Context().GetDocument(0),"cucunyouxi",mode);
            const auto pixels=frame.ReadPixels();const auto file=output/("system-mode-"+std::to_string(mode)+".rgba");
            std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"system mode capture");
            std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        }
        system.reset();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"system variant document retirement");
    }
    for(const auto* page:{"MissionWindow","SmithWindow"}){
        auto view=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,page);view->SetPresented(true);
        const bool mission=std::string_view(page)=="MissionWindow";
        if(!mission){
            for(unsigned category=0;category<8;++category){
                view->SetVariant("StaticEquipmentCaption",category);
                // Old image requests must not restore baked letters.
                view->SetImage("StaticEquipmentCaption",pal4::portable::ResolveTutorialImage(source,"zi0","duanyetupu"));
                Capture(frame,host,[&]{view->Draw(0);},output,"smith-equipment-category-"+std::to_string(category),width,height);
                CheckVariant(*host.Context().GetDocument(0),"StaticEquipmentCaption",category);
            }
            for(unsigned mode=0;mode<3;++mode){
                view->SetVariant("ListPrescription",mode);
                view->SetVariant("StaticPrescriptionCaption",mode);
                view->SetVariant("zuozi",mode);
                const auto layout=pal4::rmlui::ForgeColumns(mode==0);
                std::vector<pal4::portable::ControlListColumn> columns(layout.begin(),layout.end());
                columns.at(0).image=pal4::portable::ResolveTutorialImage(source,"zi0","mingcheng");
                columns.at(1).image=pal4::portable::ResolveTutorialImage(source,"zi0",mode==0?"leibie":mode==1?"xuyaoqianli":"xuyaolingxu");
                if(mode==0)columns.at(2).image=pal4::portable::ResolveTutorialImage(source,"zi0","dengji");
                view->SetListColumns("ListPrescription",columns,true);
                std::vector<pal4::portable::ControlListRow> rows(16);
                for(unsigned row=0;row<rows.size();++row){rows[row].key=row;rows[row].cells.resize(columns.size());for(auto& cell:rows[row].cells)cell.text="test";}
                view->SetListRows("ListPrescription",rows);
                Capture(frame,host,[&]{view->Draw(0);},output,"smith-prescription-columns-"+std::to_string(mode),width,height);
                auto& doc=*host.Context().GetDocument(0);
                CheckVariant(doc,"ListPrescription",mode);
                Check(doc.QuerySelector("[data-name='ListPrescription'] .control-list-content")!=nullptr,"list rebuild removed authored header container");
                Check(doc.QuerySelector("[data-name='ListPrescription'] .control-list-content")->QuerySelector(".control-list-header")==nullptr,"header was placed inside transient rows");
                Rml::ElementList labels;doc.QuerySelector("[data-name='ListPrescription'] .variant-active")->QuerySelectorAll(labels,".inventory-column-label");
                const auto snapshot=view->ListSnapshot("ListPrescription");
                Check(labels.size()==columns.size(),"authored header column count differs from actual mode");
                const auto origin=doc.QuerySelector("[data-name='ListPrescription']")->GetAbsoluteOffset(Rml::BoxArea::Border);
                const float scale=std::min(width/800.f,height/600.f);float left=2;
                for(unsigned column=0;column<labels.size();++column){
                    Check(std::abs((labels[column]->GetAbsoluteOffset(Rml::BoxArea::Border).x-origin.x)/scale-left)<1,"authored header does not follow actual column start");
                    Check(std::abs(labels[column]->GetBox().GetSize(Rml::BoxArea::Border).x/scale-snapshot.column_widths[column])<1,"authored header width differs from actual row column");
                    left+=snapshot.column_widths[column];
                }
                Rml::ElementList images;doc.QuerySelector("[data-name='ListPrescription'] .control-list-content")->QuerySelectorAll(images,"img");
                for(const auto& column:columns)for(auto* image:images)
                    Check(image->GetAttribute<Rml::String>("src","")!=pal4::rmlui::OriginalImageUri(*column.image),"list rebuilt baked column label over authored text");

                view->SetListRows("ListPrescription",{});
                Capture(frame,host,[&]{view->Draw(0);},output,"smith-prescription-empty-"+std::to_string(mode),width,height);
                CheckVariant(doc,"ListPrescription",mode);
            }
            view->SetPresented(false);view->SetPresented(true);
            Capture(frame,host,[&]{view->Draw(0);},output,"smith-captions-reopened",width,height);
            CheckVariant(*host.Context().GetDocument(0),"StaticEquipmentCaption",7);
            CheckVariant(*host.Context().GetDocument(0),"ListPrescription",2);
        }
        const auto* sidebar=mission?"zj":"zuozi";const auto* heading=mission?"ImageLabel":"StaticPrescriptionCaption";
        const unsigned side_count=mission?3u:4u,heading_count=mission?2u:3u;
        for(unsigned value=0;value<side_count;++value){
            view->SetVariant(sidebar,value);
            Capture(frame,host,[&]{view->Draw(0);},output,std::string(page)+"-sidebar-"+std::to_string(value),width,height);
            CheckVariant(*host.Context().GetDocument(0),sidebar,value);
        }
        for(unsigned value=0;value<heading_count;++value){
            view->SetVariant(heading,value);Check(frame.Begin(),"mode heading camera begin");host.Draw([&]{view->Draw(0);});
            auto* active=host.Context().GetDocument(0)->QuerySelector("[data-name='"+std::string(heading)+"'] .variant-active");
            Check(active&&active->IsVisible(),"mode heading variant was hidden by caption typography");
            CheckVariant(*host.Context().GetDocument(0),heading,value);
            const auto pixels=frame.ReadPixels();const auto file=output/(std::string(page)+"-caption-"+std::to_string(value)+".rgba");
            std::ofstream raw(file,std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(raw),"mode heading capture");
            std::ofstream(file.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        }
        view.reset();host.Context().Update();
    }
    // Exercise actual modern adapters, including old image requests made by
    // game controllers. Authored text/skins must survive them and reopening.
    struct IconCaptionCase {const char* page;const char* control;const char* word;const char* selector;const char* set;const char* image;};
    for(const auto item:{IconCaptionCase{"TradeWindow","StaticBuy","买",".trade-mode-caption","maimai0","mai"},
                        IconCaptionCase{"TradeWindow","StaticSell","卖",".trade-mode-caption","maimai0","mai2"},
                        IconCaptionCase{"xinshoujiaoxue","quxiao","确定",".content","maimai0","anniunew2"},
                        IconCaptionCase{"minimap","zuoxia1","北",".compass-north","zhujiemian0","dikuang"}}){
        auto icons=pal4::rmlui::CreateControlPageView(host.Context(),assets.generic_string(),reader,item.page);
        icons->SetPresented(true);icons->SetVisible(item.control,true);icons->SetEnabled(item.control,true);
        if(std::string_view(item.page)=="TradeWindow")icons->SetVisible(std::string_view(item.control)=="StaticBuy"?"StaticSell":"StaticBuy",false);
        icons->SetImage(item.control,pal4::portable::ResolveTutorialImage(source,item.set,item.image));
        auto* doc=host.Context().GetDocument(0);auto* control=doc->QuerySelector("[data-name='"+std::string(item.control)+"']");
        Check(control!=nullptr,"icon caption source control lost");
        auto* words=control->QuerySelector(item.selector);Check(words&&words->GetInnerRML()==item.word,"icon caption semantics changed");
        for(unsigned pass=0;pass<2;++pass){
            if(pass){icons->SetPresented(false);icons->SetPresented(true);doc=host.Context().GetDocument(0);control=doc->QuerySelector("[data-name='"+std::string(item.control)+"']");words=control->QuerySelector(item.selector);}
            Capture(frame,host,[&]{icons->Draw(0);},output,std::string(item.page)+"-"+item.control+"-live-"+std::to_string(pass),width,height);
            const auto with_words=frame.ReadPixels();
            Check(words->IsVisible(),"icon caption unexpectedly hidden");words->SetProperty("opacity","0");
            Capture(frame,host,[&]{icons->Draw(0);},output,std::string(item.page)+"-"+item.control+"-blank-"+std::to_string(pass),width,height);
            Check(with_words!=frame.ReadPixels(),"icon caption did not paint GPU glyphs");words->RemoveProperty("opacity");
        }
        icons.reset();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"icon caption page leaked");
    }
    std::ofstream(output/"icon-caption-receipt.json")<<R"({"status":"passed","new_badge_inventory_pages":2,"new_badge_states":5,"trade_labels":2,"tutorial_confirm":true,"north_marker":true,"source_image_updates":true,"reopen":true,"actual_gpu_glyphs":true,"original_visual_parity":false})";
    std::ofstream(output/"caption-variant-receipt.json")<<R"({"status":"passed","inventory_categories":14,"system_modes":4,"mission_sidebar_modes":3,"smith_sidebar_modes":4,"mission_headings":2,"smith_headings":3,"mode_return":true,"reopen":true,"source_image_updates_preserve_declared_text":true,"scope":"modern views; complete gameplay pending"})";
    std::ofstream(output/"player-name-receipt.json")<<R"({"status":"passed","player_data_names":4,"equipment_text_updates":true,"magic_text_updates":true,"roster_text_and_three_appearances":true,"reopen_retains_roster_state":true,"old_image_updates_do_not_overwrite_text":true,"scope":"native player display-name reader and modern presentation components; full game navigation pending"})";
    std::ofstream(output/"inventory-header-receipt.json")<<R"({"status":"passed","pages":2,"text_headers":4,"row_rebuild":true,"empty_list":true,"scroll":true,"row_hit_and_activation":true,"reopen":true,"scope":"modern inventory presentation component","original_visual_parity":false})";
    std::ofstream(output/"shared-button-receipt.json")<<R"({"status":"passed","pages":6,"text_buttons":19,"captures":["normal","highlight","selected","disabled"],"source_image_updates_preserve_authored_skin":true,"scope":"production RmlUi Session rendering; game controllers verified separately","original_dll_oracle":false})";
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","text_commands":6,"states":4,"source_image_updates_preserve_authored_skin":true,"alpha_hit_and_activation":true,"disabled_blocks_activation":true,"actual_game_controller":false,"original_dll_oracle":false})";
}
}
int main(int argc,char** argv)try{
    Check(argc==4||argc==6,"usage: authored-text ASSETS ORIGINAL_UI OUTPUT [WIDTH HEIGHT]");
    Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),argc==6?std::stoi(argv[4]):800,argc==6?std::stoi(argv[5]):600);
    std::cout<<"PASS authored text, GPU states, dynamic player names, source image ownership and input\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
