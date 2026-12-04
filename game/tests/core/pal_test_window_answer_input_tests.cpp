#include "ui/game/pal_test_window_answer_input.h"
#include <vector>
#include <stdexcept>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct Input final:pal4::IPalTestWindowAnswerInput {
    int selected{};std::vector<int> calls;
    void ResetQuestions()override{calls.push_back(1);}
    void RemoveAnswerActivity()override{calls.push_back(2);}
    int SelectedAnswer()override{calls.push_back(3);return selected;}
    void SelectAnswer(int value)override{calls.push_back(4);selected=value;}
    void ConfirmAnswer()override{calls.push_back(5);}
};
}
int main(){Input input;
    Check(pal4::PalTestWindowAnswerInput::Handle(1,input)&&input.calls==std::vector<int>({1,2}),"Escape resets before explicit tail removal");
    input.calls.clear();Check(pal4::PalTestWindowAnswerInput::Handle(200,input)&&input.selected==0&&input.calls==std::vector<int>({3,4}),"Up retains first answer");
    for(int target:{1,2,2}){input.calls.clear();Check(pal4::PalTestWindowAnswerInput::Handle(208,input)&&input.selected==target&&input.calls==std::vector<int>({3,4}),"Down advances without wrapping");}
    input.calls.clear();Check(pal4::PalTestWindowAnswerInput::Handle(28,input)&&input.calls==std::vector<int>({3,5}),"Enter reads selection then synchronously confirms");
    input.calls.clear();Check(!pal4::PalTestWindowAnswerInput::Handle(203,input)&&input.calls==std::vector<int>{3},"unhandled key preserves source read order");
    input.selected=-1;input.calls.clear();Check(pal4::PalTestWindowAnswerInput::Handle(200,input)&&input.selected==-1,"missing selection is not silently rewritten by controller");
    std::cout<<"PASS original quiz answer activity keys and ordering\n";
}
