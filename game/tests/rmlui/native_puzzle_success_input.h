#pragma once
#include <functional>
#include <windows.h>
namespace pal4 {class NativePuzzleWindow;class NativeCeguiUiSession;}
namespace pal4::rmlui::test {
// A fixed ordinary-input walkthrough of original layout0. No owner mutation,
// placement authorization, completion, timer, or result calculation lives here.
unsigned DriveNativePuzzleSuccessInput(NativePuzzleWindow&,NativeCeguiUiSession&,
    HWND,const std::function<void()>& render);
}
