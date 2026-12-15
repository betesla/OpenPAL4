#include "ui/rmlui/views/numbered_row.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/original_image.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_numbered_list_data.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_game_save_summary.h"
#include "core/base/game_text_conversion.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <RmlUi/Core.h>
#include <lodepng.h>
#include <rtfsyst.h>
#include <bit>
#include <fstream>
#include <iostream>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output){
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden save-card frame");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} filesystem;
    Check(filesystem.ready,"save-card filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&
        ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&
        ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&
        ui.LoadOriginalMainLayout(),"original UI reader");
    pal4::NativeGameDatabase database;Check(database.Load(root),"save-card original GameDB");
    pal4::NativeGameSaveSummaryReader summaries;const auto summary=summaries.ReadSlot(root,0);Check(summary.has_value(),"original slot0 summary");
    const auto png=root/"save/0.png";std::ifstream input(png,std::ios::binary);
    const std::vector<unsigned char> thumbnail((std::istreambuf_iterator<char>(input)),{});
    lodepng::State state;unsigned width{},height{};
    Check(!lodepng_inspect(&width,&height,&state,thumbnail.data(),thumbnail.size()),"original thumbnail PNG");
    const auto reader=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        if(member=="save/0.png")return thumbnail;return ui.ReadUiResource(member);
    };
    {
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,(output/"rmlui.log").string(),reader);
        pal4::portable::DialogAssets images(reader);std::vector<pal4::portable::UiImage> catalog(1);
        const auto image=[&](std::string_view set,std::string_view name){
            const auto file=set=="gy0"?"gy_0":set=="kuang0"?"kuang_0":set=="kuang20"?"kuang2_0":"";
            Check(*file,"unbound original save imageset");catalog.push_back(images.Image(std::string("imagesets/")+file+".imageset",std::string(name)));
            return static_cast<unsigned>(catalog.size()-1);
        };
        pal4::NativeNumberedListData data(database,image);
        pal4::NumberedRowData row;row.number="1";row.name=summary->marker;row.detailed=summary->header.version!=0;
        row.alternate=summary->header.player_102_active!=0;row.players=summary->header.player_models;row.levels=summary->header.player_properties;
        row.story=std::bit_cast<std::int32_t>(summary->header.game_global);row.seconds=std::bit_cast<std::int32_t>(summary->header.game_key);row.scene=summary->header.arena_record_id;
        row.detail_image=image("kuang20","kuang21");row.empty_image=image("kuang0","kuang21");row.selected_image=image("gy0","xuanzhekuang2");
        row.detail_width=catalog[row.detail_image].logical_width;row.detail_height=catalog[row.detail_image].logical_height;
        catalog.push_back({"save/0.png",0,0,int(width),int(height),float(width),float(height)});row.thumbnail=static_cast<unsigned>(catalog.size()-1);
        const auto uri=[&](unsigned key){return pal4::rmlui::OriginalImageUri(catalog.at(key));};
        const auto codec=[](std::string_view text){auto value=pal4::ConvertGameTextToUtf8(text);if(!value)throw std::runtime_error("save text encoding");return *value;};
        auto& context=host.Context();auto* document=context.LoadDocumentFromMemory(
            "<rml><head><style>body{margin:0;background-color:transparent;font-family:pal4-system;font-size:13dp;}#row{position:absolute;left:0;top:0;overflow:hidden;clip:always;pointer-events:none;}</style></head><body><div id='row'/></body></rml>");
        Check(document,"save-card document");document->Show();auto* element=document->GetElementById("row");
        // This is an isolated card, not a guessed LoadWindow layout. Extents
        // come from original images; the production list owns its row spacing.
        element->SetProperty("width",std::to_string(row.detail_width)+"dp");element->SetProperty("height",std::to_string(row.detail_height)+"dp");
        const auto draw=[&](const char* name){Check(frame.Begin(),"save-card camera");host.Draw([&]{context.Update();context.Render();});auto pixels=frame.ReadPixels();
            std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));Check(bool(file),"save-card capture");return pixels;};
        const auto blank=draw("baseline.rgba");
        const auto prepare=[&]{element->SetInnerRML(pal4::rmlui::NumberedRowMarkup(row,row.detail_width,row.detail_height,data,uri,codec));};
        prepare();const auto normal=draw("slot0.rgba");Check(normal!=blank,"real saved card has no pixels");
        row.hovered=true;prepare();Check(draw("selected.rgba")!=normal,"save-card hover overlay missing");
        row.hovered=false;prepare();Check(draw("restored.rgba")==normal,"save-card highlight did not restore pixels");
        row.detailed=false;prepare();Check(draw("empty.rgba")!=normal,"empty card retained saved details");
        for(unsigned y=0;y<600;++y)for(unsigned x=0;x<800;++x)if(x>=row.detail_width||y>=row.detail_height){
            const auto offset=(y*800+x)*4;Check(std::equal(normal.begin()+offset,normal.begin()+offset+4,blank.begin()+offset),"save card escaped its viewport");}
        document->Close();context.Update();Check(context.GetNumDocuments()==0,"save-card document leaked");
    }
    ui.Stop();std::ofstream receipt(output/"receipt.json");receipt<<"{\"status\":\"passed\",\"actual_save_slot\":0,\"original_thumbnail\":true,\"shared_row_recipe\":true,\"clipping\":true,\"highlight_restore\":true,\"component_only\":true}";
}
}
int main(int argc,char** argv)try{Check(argc==4,"usage: native-save-row GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native save-card renderer");std::cout<<"PASS RmlUi original save card and resource teardown\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
