#pragma once
#include "ui/game/control_page_view.h"
#include "core/resources/original_database.h"
#include <functional>
namespace pal4::sdl_game {
struct QuizServices {
    std::function<void(unsigned,unsigned)> completion_flag;
    std::function<void()> save_settings;
    std::function<void(std::string_view,bool)> sound;
    std::function<unsigned(std::string_view,float,float,unsigned,unsigned)> result;
    std::function<void(unsigned)> tutorial;
};
struct QuizSnapshot {
    bool presented{},panel_visible{};
    unsigned category{},question_index{},question_count{};
    int selected_answer{-1};
};
class RmlTitleQuiz final {
    class State;std::shared_ptr<State> state_;
public:
    RmlTitleQuiz(std::shared_ptr<portable::ControlPageView>,std::span<const portable::OriginalQuizQuestion>,
                 const portable::TextCatalog&,QuizServices);
    ~RmlTitleQuiz();
    void Open();void Draw(float);void Key(unsigned);void PointerMove(float,float);void PointerDown();void PointerUp();void PointerCancel();
    bool TakeClose();
    QuizSnapshot Snapshot() const;
};
}
