#include "core/session/game_services.h"
#include "core/scripting/story_choice.h"

#include <sstream>
#include <stdexcept>

using namespace pal4::portable;

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
}

int main() {
    std::ostringstream trace;
    GameServices services(trace);
    StoryChoice choice;
    services.story_choice = &choice;
    ScriptGlobals globals{};
    ScriptStack stack(globals);
    stack.Compile("Select", R"(
        void Entry() {
            global_mvar = -100;
            giSelectDialogAddItem("First");
            giSelectDialogAddItem("Second");
            giSelectDialogSetDefaultSelect(1);
            giShowSelectDialog("Question");
            global_mvar = giSelectDialogGetLastSelect();
        }
        void Child() { global_mvar = 5; }
    )");
    const auto start = [&] {
        Check(stack.Push("Select", "void Entry()", services).has_value(), "choice context");
        Check(stack.Tick(0) == ScriptState::suspended && stack.WaitKind() == ScriptWaitKind::external &&
              choice.View().visible && choice.View().question == "Question" &&
              choice.View().options == std::vector<std::string>{"First", "Second"} &&
              choice.View().default_selection == 1 && choice.View().last_selection == -1,
              "script opened a real choice and waited");
        Check(stack.Tick(100) == ScriptState::suspended && globals[0] == -100 &&
              !choice.TakeCompletion(), "time cannot finish a visible modal");
        return choice.View().id;
    };
    const auto complete = [&](int selection) {
        const auto token = choice.TakeCompletion();
        Check(token && token == stack.Pending() && stack.Complete(*token), "resume exact waiting context");
        Check(stack.Tick(0) == ScriptState::finished && globals[0] == selection &&
              choice.View().options.empty() && choice.View().default_selection == 0 &&
              !choice.TakeCompletion(), "script saw selection and queued rows were cleared");
        Check(stack.PopFinished(), "retire finished choice context");
    };
    auto id = start();
    Check(!choice.Choose(id, 2) && choice.CancelSelection(id), "Escape took authored default");
    complete(1);

    const auto prior = id;
    id = start();
    Check(!choice.CancelSelection(prior) && choice.Choose(id, 0), "only matching UI can choose first row");
    complete(0);

    id = start();
    const auto token = *stack.Pending();
    Check(!choice.CancelWait({token.context + 1, token.sequence}) &&
          stack.PushPreempting("Select", "void Child()", services,
              [&](ScriptToken wait) { return choice.CancelWait(wait); }) &&
          !choice.View().visible && !choice.TakeCompletion(),
          "preemption retired only the matching modal without resuming the old script");
    Check(stack.Tick(0) == ScriptState::finished && globals[0] == 5, "preempting context ran");
}
