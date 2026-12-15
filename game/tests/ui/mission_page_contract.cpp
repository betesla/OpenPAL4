#include "ui/game/mission_page.h"
#include "ui/game/mission_catalog.h"
#include "ui/game/ui_resources.h"
#include "render/vulkan/sdl_player_platform.h"
#include "app/sdl/graphics_context.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/text_window_view.h"
#include <RmlUi/Core.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv){try{
    Check(argc==6,"expected game data, output, converted UI, vertex SPIR-V and fragment SPIR-V");
    const std::filesystem::path output=argv[2];std::filesystem::create_directories(output);
    const auto db=ReadOriginalDatabasePackage(argv[1]);Check(!db.missions.empty()&&!db.story_descriptions.empty(),"original Mission/Story missing");
    Check(db.story_descriptions.front().id==10300 && db.story_descriptions.front().description.size()>100,
          "Story chapter uses the narrative, not a StoryDesc save stamp");
    {std::ofstream catalog(output/"chapter-thresholds.tsv");for(const auto& r:db.story_descriptions)catalog<<r.id<<'\t'<<r.title<<'\n';}
    ScriptGlobals globals{};
    std::ofstream assignment(output/"assignment.tsv");
    // Independent threshold oracle over every original record, including named
    // Story variables. It verifies the adapter's field and global-slot mapping.
    for(const auto& threshold:db.missions){
        if(threshold.category<0||threshold.category>=38)continue;
        for(int delta:{-1,0,1}){
            globals.fill(-1);const auto category=unsigned(threshold.category);globals[category?category+10:0]=threshold.required+delta;
            const auto selected=AssignedMissions(db.missions,globals);Check(selected.size()==38,"original Story slot count");
            for(unsigned slot=0;slot<38;++slot){const auto level=globals[slot?slot+10:0];const OriginalMission* best=nullptr;
                for(const auto& r:db.missions)if(r.category==int(slot)&&r.required<=level&&(!best||r.required>best->required))best=&r;
                Check(bool(selected[slot])==bool(best),"assignment threshold presence");
                if(best){const auto& actual=*selected[slot];bool matches=false;
                    for(const auto& r:db.missions)if(r.id==actual.id&&r.category==int(slot)&&r.required==best->required&&r.availability==actual.availability&&r.title==actual.title)matches=true;
                    Check(matches,"assignment record/availability/global mapping");}
            }
            assignment<<threshold.id<<'\t'<<category<<'\t'<<globals[category?category+10:0]<<'\n';
        }
    }
    globals.fill(0);globals[0]=db.story_descriptions.front().id;
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    auto graphics=pal4::sdl_game::CreateVulkanGraphicsContext("Mission contract",800,600,SDL_WINDOW_HIDDEN);
    {
        UiResources resources(std::filesystem::path(argv[1]).parent_path());auto reader=[&](auto name){return resources.Read(name);};
        pal4::vulkan::SdlPlayerPlatform host(graphics->Window(),argv[4],argv[5],argv[3],(output/"rmlui.log").string(),reader);
        auto view=pal4::rmlui::CreateControlPageView(host.UiContext(),argv[3],reader,"MissionWindow",{},pal4::rmlui::RootSizing::source_maximum);
        auto decoration=pal4::rmlui::CreateControlPageView(host.UiContext(),argv[3],reader,"decorator",{},pal4::rmlui::RootSizing::source_maximum);
        std::vector<std::array<unsigned,3>> events;unsigned tutorial{},tutorial_count{};
        MissionPageServices services{
            [&]{return AssignedMissions(db.missions,globals);},[&]{return std::span<const OriginalMission>(db.missions);},
            [&]{return std::span<const OriginalStoryDescription>(db.story_descriptions);},[&]{return globals[0];},
            [&](unsigned id){return db.game_strings.at(id);},[&](unsigned k,unsigned a,unsigned b){events.push_back({k,a,b});if(k==0x8b13a0)decoration->SetPresented(a!=0);},
            [&](unsigned id){tutorial=id;++tutorial_count;}};
        auto page=std::make_unique<MissionPage>(view,reader,services);
        Check(!page->Snapshot().visible&&host.UiContext().GetNumDocuments()==0,"constructor must not open documents");
        auto capture=[&](const char* name){
            auto& frames=host.Frames();
            frames.Bind();
            frames.BeginFrame();
            host.UiFrames().Draw([&]{view->Draw(0);});
            const auto pixels=frames.CaptureRgba();
            frames.Present();
            Check(pixels.size()==800*600*4,"Mission frame readback size");
            std::ofstream f(output/name,std::ios::binary);
            f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            Check(f.good(),"Mission frame write");
        };
        auto click=[&](const char* name,bool cancel){const auto r=view->Rectangle(name);view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();if(cancel)view->PointerCancel();else view->PointerUp();};
        std::ofstream states(output/"states.tsv");
        auto record=[&](const char* name){const auto s=page->Snapshot();states<<name<<'\t'<<s.visible<<'\t'<<s.mission_mode<<'\t'<<s.list.rows.size()<<'\t'<<s.story.rows.size()<<'\t'<<s.list.hover<<'\t'<<s.story.scroll;for(auto a:s.activity)states<<'\t'<<a;states<<'\n';};
        page->SetVisible(true);auto s=page->Snapshot();Check(s.visible&&s.mission_mode&&tutorial==6&&tutorial_count==1,"original Mission visibility/tutorial");
        Check(events.size()==3&&events[2]==std::array<unsigned,3>{0x8b13a4,12,0},"original decoration/help events");
        const auto assigned=AssignedMissions(db.missions,globals);unsigned row{};for(const auto& slot:assigned)if(slot){Check(s.list.rows.at(row).key==slot->id&&s.list.rows.at(row).text==slot->title&&s.list.rows.at(row).dimmed==(slot->availability>0),"source assigned list row");++row;}
        Check(row==s.list.rows.size()&&row>0&&!s.description.empty(),"initial hover publishes original details");record("mission");capture("mission.rgba");
        // Reproduce System's later decoration documents and its real tutorial
        // view. Page ordering must preserve both source tabs and modal input.
        DialogAssets assets(reader);const auto tutorial_presentation=PrepareTutorialPresentation(assets,db.tutorials.at(6));bool acknowledged{};
        auto modal=pal4::rmlui::CreateTextWindowView(host.UiContext(),argv[3],reader,[&](auto,auto){acknowledged=true;return true;});
        modal->Prepare(TutorialView{1,1,1,6,true,false,db.tutorials.at(6)},tutorial_presentation);
        capture("mission-tutorial.rgba");const auto button=tutorial_presentation.button_rect;
        modal->PointerMove((button[0]+button[2])/2,(button[1]+button[3])/2);modal->PointerDown();modal->PointerUp();
        Check(acknowledged,"Mission document must not obscure original tutorial input");modal.reset();
        click("BtnScenario",true);Check(page->Snapshot().mission_mode,"cancel cannot change tab");
        click("BtnScenario",false);s=page->Snapshot();Check(!s.mission_mode,"source pointer opens chapters");
        Check(s.list.rows.empty()&&s.story.rows.empty(),"exact first chapter threshold stays hidden");record("chapter-empty");capture("chapter-empty.rgba");
        // Explicit later-story component fixture, not production progression.
        globals[0]=20300;click("BtnScenario",false);s=page->Snapshot();
        unsigned visible{};for(const auto& r:db.story_descriptions)if(r.id<globals[0]){Check(s.story.rows.at(visible).key==unsigned(r.id)&&s.story.rows.at(visible).text==r.description,"source chapter description/order");++visible;}
        std::cout<<"chapter threshold="<<globals[0]<<" expected="<<visible<<" list="<<s.list.rows.size()<<" story="<<s.story.rows.size()<<std::endl;
        Check(visible==s.list.rows.size()&&visible==s.story.rows.size()&&visible>0,"original strict chapter threshold");
        Check(s.list.hover==int(visible)-1,"chapter selects last visible row");record("chapter");capture("chapter.rgba");
        Check(page->Key(28),"chapter Enter handled");Check(page->Snapshot().activity.back()==0x48,"chapter Enter captures scroll member");
        const auto old_scroll=page->Snapshot().story.scroll;Check(old_scroll>=15,"later-story fixture has scrollable content");
        Check(page->Key(200)&&page->Snapshot().story.scroll==old_scroll-15,"original chapter Up scrolls exactly fifteen pixels");
        Check(page->Key(208)&&page->Snapshot().story.scroll==old_scroll,"original chapter Down restores scroll");
        Check(page->Key(200),"chapter Up handled");record("chapter-scroll");capture("chapter-scroll.rgba");
        Check(page->Key(1)&&page->Snapshot().activity.back()==0x40,"chapter Back returns list");
        Check(page->Key(1)&&page->Snapshot().activity.back()==0x28,"list Back returns tabs");
        Check(page->Key(1)&&!page->Snapshot().visible,"tab Back hides page");Check(events.back()==std::array<unsigned,3>{0x8a80ac,1,0},"tab Back requests original toolbar");
        record("closed");Check(host.UiContext().GetNumDocuments()==0,"closed page releases document");
        globals[0]=170000;page->SetVisible(true);Check(page->Key(3),"original chapter shortcut");s=page->Snapshot();Check(s.story.rows.size()>visible,"reopen reads current story, no cached unlock state");record("later-story");capture("later-story.rgba");
        Check(page->Key(2)&&page->Snapshot().mission_mode,"original Mission shortcut");record("mission-shortcut");
        page->SetVisible(false);page.reset();Check(host.UiContext().GetNumDocuments()==0,"controller close releases page");
        page=std::make_unique<MissionPage>(view,reader,services);page->SetVisible(true);record("recreated");capture("recreated.rgba");page.reset();view.reset();Check(host.UiContext().GetNumDocuments()==0,"recreated owner releases page");
        std::cout<<"Mission records="<<db.missions.size()<<" chapters="<<db.story_descriptions.size()<<" all threshold boundaries and actual source input passed\n";
    }
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
