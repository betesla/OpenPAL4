#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/game/native_ui_text_image_overlay.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/StringUtilities.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include "native_minimap_caption_validation.h"
#include "native_caption_observation.h"
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint64_t Energy(const std::vector<std::uint8_t>& p){std::uint64_t n{};for(std::size_t i=0;i<p.size();i+=4)n+=p[i]+p[i+1]+p[i+2];return n;}
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,const std::filesystem::path& output,int width,int height){
    using namespace pal4;using K=UiOverlayCaption::Kind;using Rect=portable::OverlayRectangle;
    std::filesystem::create_directories(output);
    portable::UiReader reader=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        std::ifstream f(original/std::filesystem::path(member),std::ios::binary);if(!f)return {};
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});
    };
    test::NativeFrameSession frame;Check(frame.Start(width,height),"overlay caption frame");
    auto* device=static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
    rmlui::D3D9Host host(device,assets.generic_string(),(output/"rmlui.log").string(),reader);
    host.Context().SetDimensions({width,height});
    const auto contexts=Rml::GetNumContexts();
    auto view=rmlui::CreateDrawOverlayView(host.Context(),assets.generic_string(),reader,[&](const auto& f){host.Draw(f);});
    Check(view->SupportsCaptions(),"actual overlay must support authored captions");
    auto capture=[&](const std::string& name,const std::function<void()>& before={},int viewport_width=0,int viewport_height=0){
        Check(frame.Begin(),"overlay caption begin");
        if(viewport_width){D3DVIEWPORT9 v{};Check(SUCCEEDED(device->GetViewport(&v)),"get test viewport");v.Width=viewport_width;v.Height=viewport_height;Check(SUCCEEDED(device->SetViewport(&v)),"resize test viewport");}
        if(before)before();view->Render();auto pixels=frame.ReadPixels();Check(pixels.size()==std::size_t(width)*height*4,"overlay caption readback");
        std::ofstream f(output/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"overlay caption capture");
        std::ofstream(output/(name+".rgba.json"))<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
        return pixels;
    };
    // The original RenderWare test device adds its SDK mark on ShowRaster.
    // Compare to an empty frame rather than treating that mark as UI output.
    const auto empty=capture("empty");const auto empty_energy=Energy(empty);
    const Rect full{0,0,float(width),float(height)};
    using Space=UiOverlayCaption::Space;
    constexpr std::array<UiOverlayCaption,6> captions{{{K::combat_rank,0,Space::physical},{K::combat_rank,1,Space::physical},{K::combat_rank,2,Space::physical},{K::combat_rank,3,Space::physical},{K::combat_victory,0,Space::physical},{K::combat_defeat,0,Space::physical}}};
    const std::array<std::string,6> words{"特等","一等","二等","三等","战斗胜利","战斗失败"};
    for(unsigned i=0;i<captions.size();++i){
        view->Clear();const Rect r=i<4?Rect{100,100,238,232}:Rect{320,60,471,525};view->Caption(captions[i],r,full,1);
        const auto pixels=capture("caption-"+std::to_string(i));Check(Energy(pixels)>empty_energy,"authored caption rendered nothing");
        Check(host.Context().GetNumDocuments()==0&&Rml::GetNumContexts()==contexts+1,"caption must own one private context, not game page documents");
        Rml::Context* own{};for(int c=0;c<Rml::GetNumContexts();++c)if(Rml::GetContext(c)!=&host.Context())own=Rml::GetContext(c);
        Check(own&&own->GetNumDocuments()==1,"caption context document ownership");
        auto* active=own->GetDocument(0)->QuerySelector(".is-active");Check(active!=nullptr,"caption selection missing");
        Rml::ElementList images;active->QuerySelectorAll(images,"img");Check(images.size()==1&&images[0]->GetAttribute<Rml::String>("src","").starts_with("../skins/overlay-"),"authored caption restored original word texture");
        Rml::ElementList labels;active->QuerySelectorAll(labels,"span");std::string rendered;
        for(auto* label:labels){auto* node=dynamic_cast<Rml::ElementText*>(label->GetFirstChild());Check(node!=nullptr,"caption text node missing");for(const auto& line:node->GetLines())rendered+=Rml::StringUtilities::StripWhitespace(line.text);}
        Check(rendered==words[i],"actual caption glyphs differ from declared event");
        for(auto* label:labels)label->SetProperty("opacity","0");
        const auto ornament=capture("caption-ornament-"+std::to_string(i));
        for(auto* label:labels)label->RemoveProperty("opacity");
        unsigned lettering_pixels{};
        for(int y=int(r[1]);y<int(r[3]);++y)for(int x=int(r[0]);x<int(r[2]);++x){const auto n=(std::size_t(y)*width+x)*4;if(std::abs(int(pixels[n])-int(ornament[n]))>6||std::abs(int(pixels[n+1])-int(ornament[n+1]))>6||std::abs(int(pixels[n+2])-int(ornament[n+2]))>6)++lettering_pixels;}
        Check(lettering_pixels>10,"caption words must actually paint pixels independently of the ornament");
        // Text must fit the animated image rectangle, including its outline.
        // Subtract the shared ornament so its edge is not mistaken for a glyph.
        for(int y=int(r[1]);y<int(r[3]);++y)for(int x=int(r[0]);x<int(r[2]);++x)
            if(x==int(r[0])||x==int(r[2])-1||y==int(r[1])||y==int(r[3])-1){const auto n=(std::size_t(y)*width+x)*4;for(unsigned c=0;c<3;++c)Check(std::abs(int(pixels[n+c])-int(ornament[n+c]))<=6,"caption lettering touches clipped outer edge");}
    }
    const Rect stamp{100,100,238,232};
    view->Clear();view->Caption(captions[0],stamp,full,1);const auto opaque_pixels=capture("opaque");const auto opaque=Energy(opaque_pixels)-empty_energy;
    Rml::Context* caption_context{};for(int c=0;c<Rml::GetNumContexts();++c)if(Rml::GetContext(c)!=&host.Context())caption_context=Rml::GetContext(c);
    Rml::ElementList rank_labels;caption_context->GetDocument(0)->QuerySelector(".is-active")->QuerySelectorAll(rank_labels,"span");
    for(auto* label:rank_labels)label->SetProperty("opacity","0");(void)capture("opaque-ornament");for(auto* label:rank_labels)label->RemoveProperty("opacity");
    view->Clear();view->Caption(captions[0],stamp,full,.25f);const auto faded_pixels=capture("quarter-alpha");const auto faded=Energy(faded_pixels)-empty_energy;
    Check(faded>opaque/8&&faded<opaque/2,"caption opacity not applied to both ornament and glyphs");
    // Isolate one solid glyph: outlined/effect layers overlap, so their final
    // composite is not a flat bitmap whose RGB can simply be divided by four.
    auto* rank_image=caption_context->GetDocument(0)->QuerySelector(".is-active img");rank_image->SetProperty("opacity","0");
    for(unsigned i=0;i<rank_labels.size();++i){if(i)rank_labels[i]->SetProperty("opacity","0");else rank_labels[i]->RemoveProperty("opacity");rank_labels[i]->SetProperty("font-effect","none");rank_labels[i]->SetProperty("color","#ffffff");}
    view->Clear();view->Caption(captions[0],stamp,full,1);const auto solid=capture("isolated-glyph-opaque");
    view->Clear();view->Caption(captions[0],stamp,full,.25f);const auto solid_faded=capture("isolated-glyph-quarter");
    unsigned glyph_alpha_samples{};
    for(int y=100;y<232;++y)for(int x=100;x<238;++x){const auto n=(std::size_t(y)*width+x)*4;
        if(solid[n]>100){++glyph_alpha_samples;Check(std::abs(int(solid_faded[n])*4-int(solid[n]))<=16,"solid glyph did not inherit parent animation alpha");}
    }
    Check(glyph_alpha_samples>10,"isolated glyph must actually render for alpha comparison");
    for(auto* label:rank_labels){label->RemoveProperty("opacity");label->RemoveProperty("font-effect");label->RemoveProperty("color");}rank_image->RemoveProperty("opacity");
    view->Clear();view->Caption(captions[0],stamp,full,0);Check(capture("zero-alpha")==empty,"zero-alpha caption visible");
    view->Clear();view->Caption(captions[0],{50,50,326,314},{140,120,200,200},1);const auto clipped=capture("clipped");
    for(int y=0;y<height;++y)for(int x=0;x<width;++x)if(x<140||x>=200||y<120||y>=200){const auto n=(std::size_t(y)*width+x)*4;Check(clipped[n]==empty[n]&&clipped[n+1]==empty[n+1]&&clipped[n+2]==empty[n+2],"caption escaped source clip");}
    Check(Energy(clipped)>empty_energy,"clip fixture did not intersect caption");
    view->Clear();Check(capture("cleared")==empty,"caption ghost after batch Clear");
    // Independently verify the declared source canvas, including the historical
    // 1280x800 case. Animation coordinates stay in the original 800x600 space.
    view->Caption({K::combat_rank,0},stamp,full,1);
    Check(Energy(capture("source-canvas"))>empty_energy,"source canvas caption invisible");
    const float density=std::min(width/800.f,height/600.f);
    auto* source_root=caption_context->GetDocument(0)->QuerySelector(".is-active");
    const auto source_offset=source_root->GetAbsoluteOffset(Rml::BoxArea::Border);
    Check(std::abs(caption_context->GetDensityIndependentPixelRatio()-density)<.001f,"source caption DPR");
    Check(std::abs(source_offset.x-((width-800*density)/2+100*density))<1.1f&&
          std::abs(source_offset.y-((height-600*density)/2+100*density))<1.1f,"source caption centered canvas anchor");
    const auto source_size=source_root->GetBox().GetSize(Rml::BoxArea::Border);
    Check(std::abs(source_size.x-138*density)<1.1f&&std::abs(source_size.y-132*density)<1.1f,"source caption natural dimensions scale with DPR");
    view->Clear();
    {
        NativeUiTextImageOverlay runtime(nullptr,width,height,view);std::array<std::uint32_t,18> object{};
        const auto a=reinterpret_cast<std::uint32_t>(object.data());(void)UiTextImageOverlay::Construct(a,0,runtime);
        UiTextImageOverlay::SetImage(a,"zi0","tedeng2",std::bit_cast<std::uint32_t>(1.f),runtime);
        const auto original_image=object[6];
        for(const auto scale:{.25f,1.f,3.f,20.f})for(const auto alpha:{.25f,1.f}){
            object[6]=original_image;object[7]=std::bit_cast<std::uint32_t>(450.f);object[8]=std::bit_cast<std::uint32_t>(430.f);object[10]=std::bit_cast<std::uint32_t>(scale);object[11]=std::bit_cast<std::uint32_t>(alpha);
            view->Clear();UiTextImageOverlay::Render(a,runtime);const auto before=view->Snapshot().pending;Check(before.size()==1,"source image fixture");
            view->Clear();runtime.SetCaption(a,{K::combat_rank,2});UiTextImageOverlay::Render(a,runtime);const auto after=view->Snapshot().pending;
            Check(after.size()==1&&after[0].kind==portable::OverlayDraw::Kind::caption&&after[0].caption==UiOverlayCaption{K::combat_rank,2},"explicit semantic rank must win over original tedeng2 resource name");
            Check(before[0].rectangle==after[0].rectangle&&before[0].clip==after[0].clip&&before[0].alpha==after[0].alpha,"semantic binding changed original numeric animation output");
            capture("source-scale-"+std::to_string(scale)+"-alpha-"+std::to_string(alpha));
        }
        host.Context().SetDimensions({width-120,height-80});Check(runtime.RenderWidth()==unsigned(width-120)&&runtime.RenderHeight()==unsigned(height-80),"overlay clip uses stale initial viewport");
        view->Clear();view->Caption(captions[4],{200,20,351,485},{0,0,float(width-120),float(height-80)},1);
        Check(Energy(capture("resized-context",{},width-120,height-80))>empty_energy,"caption lost after viewport resize");
        host.Context().SetDimensions({width,height});
        (void)UiTextImageOverlay::Destroy(a,runtime);Check(!runtime.OwnedTexts()&&!runtime.TemporaryStrings(),"overlay text/name resources leaked");
    }
    auto* page=host.Context().LoadDocumentFromMemory("<rml><head><style>#sentinel {position:absolute;left:5px;top:5px;width:20px;height:20px;background-color:#ff000080;}</style></head><body><div id='sentinel'/></body></rml>");Check(page!=nullptr,"unrelated page fixture");page->Show(Rml::ModalFlag::None,Rml::FocusFlag::None);
    auto draw_page=[&]{host.Draw([&]{host.Context().Update();host.Context().Render();});};
    view->Clear();const auto baseline=capture("page-once",draw_page);
    view->Caption(captions[0],stamp,full,1);const auto combined=capture("page-plus-caption",draw_page);
    const auto pixel=(std::size_t(10)*width+10)*4;Check(baseline[pixel]>60&&baseline[pixel]<200&&!baseline[pixel+1]&&!baseline[pixel+2],"unrelated translucent page fixture must actually render once");Check(std::equal(baseline.begin()+pixel,baseline.begin()+pixel+4,combined.begin()+pixel),"caption renderer redrew unrelated game page");
    page->Close();host.Context().Update();
    Check(view->Snapshot().rendered_images.empty(),"caption paths rendered an original word texture");
    view->Clear();view->Image("gy0","sanjiaoyou1",{10,10,42,42},full,1);view->Caption(captions[0],stamp,full,1);view->Image("gy0","sanjiaoyou1",{float(width-42),10,float(width-10),42},full,1);const auto mixed=capture("mixed-sprite-caption-sprite");
    std::uint64_t sprite_energy{};
    for(int y=10;y<42;++y)for(int x=10;x<42;++x){const auto n=(std::size_t(y)*width+x)*4;sprite_energy+=mixed[n]+mixed[n+1]+mixed[n+2];}
    Check(sprite_energy>0,"mixed-render sprites must be visible for device-state comparison");
    for(int y=10;y<42;++y)for(int x=10;x<42;++x){const auto l=(std::size_t(y)*width+x)*4,r=(std::size_t(y)*width+width-52+x)*4;Check(std::equal(mixed.begin()+l,mixed.begin()+l+4,mixed.begin()+r),"caption render broke subsequent sprite device state");}
    Check(view->Snapshot().rendered_captions.size()==6,"caption family/variant coverage");
    for(const auto caption:captions)
        Check(rmlui::test::CaptionRenderCount(view->Snapshot(),caption.kind,caption.variant)>0,
              "game-flow observer missed an actually rendered caption");
    Check(rmlui::test::CaptionRenderCount(view->Snapshot(),K::game_over)==0,
          "game-flow observer reported an unrendered caption family");
    const std::array<unsigned,5> services{2,5,6,7,9};
    const std::array<std::string,5> service_words{"杂","药","铁","栈","食"};
    for(unsigned i=0;i<services.size();++i){
        const Rect r{100.f+40*i,300,116.f+40*i,316};
        view->Clear();view->Caption({K::minimap_service,services[i],Space::physical},r,full,1);
        const auto pixels=capture("minimap-service-"+std::to_string(services[i]));
        auto* active=caption_context->GetDocument(0)->QuerySelector(".is-active");
        Check(active&&active->GetAttribute<Rml::String>("data-caption","")=="3:"+std::to_string(services[i]),"minimap service semantic variant");
        Rml::ElementList images;active->QuerySelectorAll(images,"img");Check(images.empty(),"minimap service still paints a word texture");
        auto* label=active->QuerySelector("span");Check(label!=nullptr,"minimap service live label missing");
        auto* text=dynamic_cast<Rml::ElementText*>(label->GetFirstChild());Check(text!=nullptr,"minimap service text node");
        std::string words;for(const auto& line:text->GetLines())words+=Rml::StringUtilities::StripWhitespace(line.text);
        Check(words==service_words[i],"minimap service glyph content");
        label->SetProperty("opacity","0");const auto plate=capture("minimap-service-plate-"+std::to_string(services[i]));label->RemoveProperty("opacity");
        unsigned changed{};
        for(int y=300;y<316;++y)for(int x=int(r[0]);x<int(r[2]);++x){const auto n=(std::size_t(y)*width+x)*4;if(pixels[n+1]>plate[n+1]+8)++changed;}
        Check(changed>=12,"minimap service text has no visible glyph pixels at original 16px size");
        view->Clear();view->Caption({K::minimap_service,services[i],Space::physical},r,full,.25f);
        const auto faded=capture("minimap-service-faded-"+std::to_string(services[i]));
        Check(Energy(faded)<Energy(pixels)&&Energy(faded)>empty_energy,"minimap service edge alpha ignored");
    }
    Check(view->Snapshot().rendered_captions.size()==11,"combat and minimap caption family coverage");
    view->Clear();Check(capture("minimap-services-retired")==empty,"minimap caption ghost after retirement");
    rmlui::test::ValidateNativeMinimapCaptions(*view,frame.camera,capture);
    view->Clear();
    view->Caption({K::game_over,0,Space::physical},full,full,1);
    const auto gameover=capture("gameover-opaque");
    auto* gameover_node=caption_context->GetDocument(0)->QuerySelector(".game-over-screen.is-active");
    Check(gameover_node!=nullptr,"responsive GameOver caption missing");
    Rml::ElementList gameover_labels;gameover_node->QuerySelectorAll(gameover_labels,"span");Check(gameover_labels.size()==3,"GameOver live text columns and punctuation");
    std::string gameover_words;
    for(auto* label:gameover_labels){auto* text=dynamic_cast<Rml::ElementText*>(label->GetFirstChild());Check(text!=nullptr,"GameOver live glyph node");for(const auto& line:text->GetLines())gameover_words+=Rml::StringUtilities::StripWhitespace(line.text);}
    Check(gameover_words=="胜败乃兵家常事大侠请重新来过···","GameOver words differ from original");
    const auto gameover_scale=std::min(width/800.f,height/600.f);
    auto* gameover_first=gameover_node->QuerySelector(".game-over-first");
    const auto gameover_size=gameover_first->GetBox().GetSize(Rml::BoxArea::Border),gameover_offset=gameover_first->GetAbsoluteOffset(Rml::BoxArea::Border);
    Check(std::abs(gameover_size.x-48*gameover_scale)<1.1f&&std::abs(gameover_size.y-308*gameover_scale)<1.1f,"GameOver text stretched with background");
    Check(std::abs(gameover_offset.x-(width/2.f+18*gameover_scale))<1.1f&&std::abs(gameover_offset.y-(height/2.f-273*gameover_scale))<1.1f,"GameOver responsive center anchor");
    for(auto* label:gameover_labels)label->SetProperty("opacity","0");const auto gameover_background=capture("gameover-background-only");for(auto* label:gameover_labels)label->RemoveProperty("opacity");
    unsigned gameover_glyphs{};for(std::size_t i=0;i<gameover.size();i+=4)if(std::abs(int(gameover[i])-int(gameover_background[i]))>8)++gameover_glyphs;
    Check(gameover_glyphs>300,"GameOver caption has no actual lettering pixels");
    view->Clear();view->Caption({K::game_over,0,Space::physical},full,full,.5f);const auto gameover_faded=capture("gameover-half-alpha");
    const auto gameover_energy=Energy(gameover)-empty_energy,gameover_half=Energy(gameover_faded)-empty_energy;
    Check(gameover_half>gameover_energy*45/100&&gameover_half<gameover_energy*55/100,"GameOver background/text do not fade together");
    view->Clear();Check(capture("gameover-retired")==empty,"GameOver retained stale batch");
    view.reset();Check(Rml::GetNumContexts()==contexts,"caption context leaked after view retirement");
    std::ofstream(output/"receipt.json")<<R"({"status":"passed","caption_variants":12,"gameover_live_text_responsive_fade":true,"natural_defeat_gameover_flow":false,"minimap_service_variants":5,"minimap_live_glyph_pixels":true,"native_minimap_chain_rect_alpha_visibility":true,"actual_native_overlay_binding":true,"source_animation_rect_alpha_clip_equal":true,"scale_samples":4,"alpha_samples":2,"pixel_alpha_and_clip":true,"viewport_resize":true,"unrelated_page_not_redrawn":true,"mixed_sprite_order":true,"context_retirement":true,"original_game_animation_oracle":false})";
}
}
int main(int argc,char** argv)try{Check(argc==4||argc==6,"usage: overlay-captions ASSETS ORIGINAL OUTPUT [WIDTH HEIGHT]");Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),argc==6?std::stoi(argv[4]):800,argc==6?std::stoi(argv[5]):600);std::cout<<"PASS authored overlay captions and native animation resource binding\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
