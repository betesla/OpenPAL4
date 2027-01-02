#include "core/session/game_services.h"
#include "core/session/jigsaw_puzzle.h"
#include "../support/jigsaw_walks.h"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool valid,const char* error){if(!valid)throw std::runtime_error(error);}
}

int main() try {
    VulkanSlidingPuzzle huarong;
    JigsawPuzzle puzzle;
    puzzle.BindAssets([](std::string_view set,std::string_view image){
        Check(set=="youshang0" && !image.empty(),"unexpected original Jigsaw atlas entry");
        return std::array<float,2>{64,64}; // Only decorative extents, not board geometry.
    });
    std::vector<std::string> sounds;
    puzzle.BindAudio([&](std::string_view sound){sounds.emplace_back(sound);});
    std::ostringstream trace;
    GameServices services(trace);
    services.sliding_puzzle=&huarong;
    services.jigsaw=[&](const ScriptRequest& request){return puzzle.Invoke(request);};
    const auto start=[&](int layout){
        Check(services.Invoke({{1,1},{301,0,{layout}}}).suspend,"Jigsaw did not suspend the original caller");
    };
    const auto result=[&]{return std::get<std::int32_t>(services.Invoke({{1,2},{131,0,{}}}).value);};
    for(int layout=0;layout<12;++layout){
        start(layout);
        const auto budget=puzzle.remaining();
        Check(budget>=3 && budget<=5 && puzzle.CellSize()==std::array<float,2>{100,100},"wrong original layout budget or grid size");
        unsigned draws{};
        puzzle.Draw({0,0},[&](auto set,auto,const pal4::UiFloatRect& bounds){
            Check(set=="youshang0" && bounds.right>bounds.left && bounds.bottom>bounds.top,"invalid original board draw");
            ++draws;
        });
        Check(draws>=7,"image layout did not draw its tiles and decorations");
        puzzle.Advance(5.f);
        Check(puzzle.remaining()==budget && !puzzle.TakeCompletion(),"wall time consumed move budget");
        if(layout%2)puzzle.KeyUp(1);else puzzle.Close();
        Check(puzzle.TakeCompletion()==ScriptToken{1,1} && !puzzle.TakeCompletion() && result()==0,"cancel lost or duplicated original script return");
    }

    for(int layout=0;layout<12;++layout){
        start(layout);
        const auto walk=pal4::test::kJigsawWalks[layout];
        int remaining=puzzle.remaining();
        Check(remaining==walk.moves,"unexpected pad-walk budget");
        for(char button:walk.buttons){
            if(button=='N')puzzle.CycleFocus(true);
            else if(button=='A'){
                const bool held=puzzle.Holding();
                puzzle.Confirm();
                Check(puzzle.Holding()!=held,"pad confirm did not toggle pickup");
            }else{
                Check(puzzle.Holding(),"direction sent without a held piece");
                puzzle.KeyUp(button=='U'?200:button=='D'?208:button=='L'?203:205);
                --remaining;
            }
            Check(puzzle.remaining()==remaining,"unexpected pad move cost");
        }
        Check(remaining==0 && puzzle.phase()==JigsawPuzzle::Phase::won && result()==1,
              "pad-only Jigsaw walk did not win on the final step");
        puzzle.Advance(3.95f);
        Check(!puzzle.TakeCompletion(),"pad-only success skipped result delay");
        puzzle.Advance(.1f);
        Check(puzzle.TakeCompletion()==ScriptToken{1,1} && !puzzle.TakeCompletion() && result()==1,
              "pad-only success lost or duplicated script return");
    }

    start(0);
    const auto move=[&](float x,float y,std::uint32_t scan){puzzle.Pointer({0,0},{x,y});puzzle.KeyUp(scan);};
    move(50,50,205);move(150,350,205);move(350,250,203);
    Check(puzzle.remaining()==0 && puzzle.phase()==JigsawPuzzle::Phase::won && result()==1,"final-budget solve did not win");
    puzzle.Close();puzzle.KeyUp(1);puzzle.Advance(3.95f);
    Check(!puzzle.TakeCompletion(),"result skipped original four-second delay");
    puzzle.Advance(.1f);
    Check(puzzle.TakeCompletion()==ScriptToken{1,1} && result()==1 && sounds.back()=="WA23.wav","original Jigsaw success did not return");

    start(1);
    move(250,150,200);move(350,150,203);move(350,350,203);
    Check(puzzle.remaining()==0 && puzzle.phase()==JigsawPuzzle::Phase::won && result()==1,"M15 layout 1 did not solve");
    puzzle.Advance(4.f);
    Check(puzzle.TakeCompletion()==ScriptToken{1,1},"M15 layout 1 did not return");

    start(3);
    move(150,150,200);move(250,250,203);move(350,250,208);
    Check(puzzle.remaining()==0 && puzzle.phase()==JigsawPuzzle::Phase::won && result()==1,"M15 layout 3 did not solve");
    puzzle.Advance(4.f);
    Check(puzzle.TakeCompletion()==ScriptToken{1,1},"M15 layout 3 did not return");

    start(0);
    puzzle.Pointer({0,0},{50,50});puzzle.KeyUp(205);puzzle.KeyUp(203);puzzle.KeyUp(205);
    Check(puzzle.phase()==JigsawPuzzle::Phase::exhausted && result()==0,"unsolved Jigsaw exhausted state failed");
    puzzle.Advance(4.f);
    Check(puzzle.TakeCompletion()==ScriptToken{1,1} && std::ranges::find(sounds,"WA24.wav")!=sounds.end(),"original Jigsaw failure did not return");

    start(1);
    Check(!puzzle.CancelWait({2,1}) && puzzle.CancelWait({1,1}) && !puzzle.TakeCompletion(),"Jigsaw wait owner cancellation failed");
    Check(services.Invoke({{3,1},{300,0,{0}}}).suspend && huarong.visible() && !puzzle.visible(),"Huarong route changed");
    huarong.Close();
    Check(huarong.TakeCompletion()==ScriptToken{3,1} && result()==0,"shared puzzle result failed after switching modes");
    std::cout<<"All 12 Jigsaw gamepad walks, real grid input, results and Huarong isolation passed\n";
    return 0;
}catch(const std::exception& failure){std::cerr<<failure.what()<<'\n';return 1;}
