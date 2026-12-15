#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/rich_text_viewport.h"
#include "ui/game/tutorial_assets.h"
#include "../support/native_cegui_frame_session.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void Run(const std::filesystem::path& assets,const std::filesystem::path& original,const std::filesystem::path& output,int width,int height){
    using namespace pal4;std::filesystem::create_directories(output);
    portable::UiReader reader=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        std::ifstream file(original/std::filesystem::path(member),std::ios::binary);if(!file)return {};
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file),{});
    };
    test::NativeFrameSession frame;Check(frame.Start(width,height),"inline rich image frame");
    rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.generic_string(),(output/"rmlui.log").string(),reader);
    host.Context().SetDimensions({width,height});portable::DialogAssets source(reader);
    unsigned glyph_checks{};
    for(const auto* layout:{"TutorialWindow","HelpWindow"}){
        rmlui::Session session(host.Context(),assets.generic_string());session.Resize(width,height);
        session.Open("inline",(assets/"layouts"/(std::string(layout)+".rml")).generic_string());
        session.SetPageVisible("inline",true);session.SetVisible("inline","Root",true);
        auto presentation=portable::PrepareTextPanelPresentation(source,"layouts/"+std::string(layout)+".xml","EditInfo");
        rmlui::RichTextViewport rich(session,source,"inline","EditInfo");
        auto& doc=session.Document("inline");Rml::ElementList definitions;
        doc.QuerySelectorAll(definitions,"#rich-image-definitions > [data-rich-image-set]");Check(definitions.size()==15,"missing inline word illustrations");
        auto capture=[&](const std::string& name){
            Check(frame.Begin(),"inline rich image begin");host.Draw([&]{host.Context().Update();host.Context().Render();});auto pixels=frame.ReadPixels();
            if(!name.empty()){
                const auto path=output/(std::string(layout)+"-"+name+".rgba");std::ofstream file(path,std::ios::binary);
                file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(file),"inline rich capture");
                std::ofstream(path.string()+".json")<<"{\"width\":"<<width<<",\"height\":"<<height<<"}";
            }return pixels;
        };
        for(auto* definition:definitions){
            const auto set=definition->GetAttribute<Rml::String>("data-rich-image-set","");
            const auto name=definition->GetAttribute<Rml::String>("data-rich-image-name","");
            const auto markup="<image set="+set+" name="+name+"/>";
            auto* registry=doc.GetElementById("rich-image-definitions");Check(registry!=nullptr,"inline registry missing");
            registry->SetId("rich-image-comparison-source");rich.Prepare(presentation,markup);
            capture(name+"-original");const auto source_layout=rich.Snapshot();registry->SetId("rich-image-definitions");
            rich.Prepare(presentation,markup);host.Context().Update();
            const auto live_layout=rich.Snapshot();
            Check(source_layout.lines==live_layout.lines&&source_layout.content_height==live_layout.content_height&&source_layout.maximum==live_layout.maximum,
                "inline replacement changed source text wrapping or scrolling");
            auto& edit=session.Element("inline","EditInfo");auto* instance=edit.QuerySelector(".rich-inline-instance");
            Check(instance!=nullptr,"authored rich image not consumed");auto* words=instance->QuerySelector("span");
            Check(words&&!words->GetInnerRML().empty(),"rich image text not literal RML");
            Rml::ElementList images;instance->QuerySelectorAll(images,"img");
            for(auto* image:images)Check(!image->GetAttribute<Rml::String>("src","").starts_with("pal4-ui:"),"original word image still drawn");
            const auto before=capture(name);words->SetProperty("opacity","0");const auto after=capture("");
            Check(before!=after,"inline live words painted no GPU pixels");++glyph_checks;
        }
        rich.Prepare(presentation,"<image set=maimai0 name=arrowleft/>");host.Context().Update();
        auto& edit=session.Element("inline","EditInfo");Check(!edit.QuerySelector(".rich-inline-instance"),"unmapped illustration replaced");
        auto* arrow=edit.QuerySelector("img");Check(arrow&&arrow->GetAttribute<Rml::String>("src","").starts_with("pal4-ui:"),"ordinary inline image fallback lost");
        capture("ordinary-arrow");
    }
    host.Context().Update();Check(host.Context().GetNumDocuments()==0,"inline rich documents leaked");
    std::ofstream(output/"receipt.json")<<"{\"status\":\"passed\",\"pages\":2,\"live_image_definitions\":15,\"gpu_glyph_checks\":"<<glyph_checks
        <<",\"ordinary_image_fallback\":true,\"literal_text_in_rml\":true,\"viewport\":["<<width<<','<<height<<"],\"appearance_approved\":false}";
}
}
int main(int argc,char** argv)try{
    Check(argc==4||argc==6,"usage: native-rich-inline ASSETS ORIGINAL_UI OUTPUT [WIDTH HEIGHT]");
    Run(std::filesystem::absolute(argv[1]),std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),argc==6?std::stoi(argv[4]):800,argc==6?std::stoi(argv[5]):600);
    std::cout<<"PASS authored inline words, GPU glyphs and ordinary image fallback\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
