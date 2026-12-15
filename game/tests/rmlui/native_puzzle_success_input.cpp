#include "native_puzzle_success_input.h"
#include "ui/game/native_puzzle_window.h"
#include "ui/game/native_puzzle_board.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
namespace pal4::rmlui::test {
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Step {unsigned property;int x,y;unsigned key;};
// Input plan generated from kPuzzleEa in ui_property_grid.cpp. This is a
// walkthrough, not an expected-results simulator. Every movement below must
// be accepted by the actual production window and original game rules.
constexpr std::array<Step,17> kSteps{{
    {5,2,3,VK_DOWN},{5,2,4,VK_DOWN},{5,1,4,VK_LEFT},{5,0,4,VK_LEFT},
    {6,2,2,VK_LEFT},{7,2,0,VK_RIGHT},{1,1,0,VK_RIGHT},{2,0,0,VK_UP},
    {4,0,1,VK_UP},{6,1,2,VK_LEFT},{7,2,1,VK_DOWN},{7,2,2,VK_DOWN},
    {7,2,3,VK_DOWN},{6,2,2,VK_RIGHT},{3,0,2,VK_UP},
    {7,1,3,VK_LEFT},{7,1,4,VK_DOWN}
}};
}
unsigned DriveNativePuzzleSuccessInput(NativePuzzleWindow& window,NativeCeguiUiSession& ui,
    HWND hwnd,const std::function<void()>& render){
    auto* presentation=ui.UiPresentation();
    Check(presentation&&presentation->Puzzle(),"success input requires modern production Puzzle page");
    const auto page=presentation->Puzzle();
    RECT client{};Check(GetClientRect(hwnd,&client)&&client.right==800&&client.bottom==600,
        "puzzle walkthrough currently verifies only the source 800x600 profile");
    const auto click=[&](float x,float y,bool right=false){
        const auto point=MAKELPARAM(short(std::lround(x)),short(std::lround(y)));
        (void)ui.ProcessMouseMessage(hwnd,WM_MOUSEMOVE,0,point);
        (void)ui.ProcessMouseMessage(hwnd,right?WM_RBUTTONDOWN:WM_LBUTTONDOWN,0,point);
        (void)ui.ProcessMouseMessage(hwnd,right?WM_RBUTTONUP:WM_LBUTTONUP,0,point);
        window.RethrowEventError();
    };
    unsigned moves{};
    for(const auto& step:kSteps){
        const auto before=window.Elements();
        const auto found=std::find_if(before.begin(),before.end(),[&](const auto& e){return e.property==step.property;});
        Check(found!=before.end(),"puzzle walkthrough source property missing");
        const auto board=page->Rectangle("StaticBoard");const auto cell=window.CellSize();
        const auto x=board[0]+(found->origin[0]+.5f)*cell[0];
        const auto y=board[1]+(found->origin[1]+.5f)*cell[1];
        if(!moves){
            Check(!window.HasActiveSelection(),"puzzle opens without an active selection");
            click(x,y,true);Check(!window.HasActiveSelection(),"right release must not select puzzle tile");
        }
        Check(page->HitControl(x,y)=="StaticBoard","puzzle tile point must target source board control");
        click(x,y);Check(window.HasActiveSelection(),"ordinary mouse release selects actual tile");
        (void)ui.ProcessKeyboardMessage(hwnd,WM_KEYDOWN,step.key,0);
        (void)ui.ProcessKeyboardMessage(hwnd,WM_KEYUP,step.key,0);
        window.RethrowEventError();
        const auto after=window.Elements();Check(after.size()==before.size(),"puzzle move changes element ownership");
        for(std::size_t i=0;i<before.size();++i){
            Check(after[i].property==before[i].property&&after[i].extent==before[i].extent&&after[i].images==before[i].images,
                "puzzle move must preserve source identities, sizes and image resources");
            Check(after[i].origin==(after[i].property==step.property?std::array{step.x,step.y}:before[i].origin),
                "production puzzle rejected walkthrough move or changed another tile");
        }
        render();++moves;
    }
    // The original result gate blocks close and movement until closeGame fires.
    const auto close=page->Rectangle("BtnClose");const auto before=window.Elements();
    click(close[0]+close[2]/2,close[1]+close[3]/2);
    Check(window.Visible(),"success close button must respect original result gate");
    (void)ui.ProcessKeyboardMessage(hwnd,WM_KEYDOWN,VK_LEFT,0);
    (void)ui.ProcessKeyboardMessage(hwnd,WM_KEYUP,VK_LEFT,0);
    const auto after=window.Elements();
    for(std::size_t i=0;i<before.size();++i)Check(after[i].origin==before[i].origin,"success result must block further movement");
    return moves;
}
}
