#include "ui/game/pal_test_window_answer_input.h"
namespace pal4 {
bool PalTestWindowAnswerInput::Handle(std::uint32_t code, IPalTestWindowAnswerInput& input) {
    if(code==1){input.ResetQuestions();input.RemoveAnswerActivity();return true;}
    auto selected=input.SelectedAnswer();
    if(code==200){if(selected>0)--selected;input.SelectAnswer(selected);return true;}
    if(code==208){if(selected<2)++selected;input.SelectAnswer(selected);return true;}
    if(code==28){input.ConfirmAnswer();return true;}
    return false;
}
}
