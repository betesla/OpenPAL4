#pragma once

#include "core/scripting/script_stack.h"

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {

struct StoryChoiceView {
    std::uint64_t id{};
    bool visible{};
    std::string question;
    std::vector<std::string> options;
    std::int32_t default_selection{};
    std::int32_t last_selection{-1};
};

// Cached Scene SelectDialog, with one live wait and zero-based button indices.
class StoryChoice final {
public:
    static bool Handles(int service) noexcept {
        return service == 162 || service == 163 || service == 206 || service == 307;
    }

    ScriptResponse Invoke(const ScriptRequest& request) {
        const auto& call = request.call;
        const auto argument_count = call.system_id == 163 ? 0u : 1u;
        if (!Handles(call.system_id) || call.arguments.size() != argument_count)
            throw std::invalid_argument("invalid SelectDialog script arguments");
        if (call.system_id == 163) return {view_.last_selection, false};
        if (view_.visible || waiting_) throw std::logic_error("SelectDialog already owns a script wait");
        if (call.system_id == 162) {
            view_.options.push_back(std::get<std::string>(call.arguments[0]));
            return {};
        }
        if (call.system_id == 206) {
            view_.default_selection = std::get<std::int32_t>(call.arguments[0]);
            return {};
        }
        if (view_.id == std::numeric_limits<std::uint64_t>::max())
            throw std::overflow_error("SelectDialog identity exhausted");
        view_.question = std::get<std::string>(call.arguments[0]);
        ++view_.id;
        view_.last_selection = -1;
        view_.visible = true;
        waiting_ = request.token;
        return {{}, true};
    }

    const StoryChoiceView& View() const noexcept { return view_; }

    bool Choose(std::uint64_t id, std::int32_t index) {
        if (!view_.visible || id != view_.id || index < 0 ||
            static_cast<std::size_t>(index) >= view_.options.size()) return false;
        Close(index);
        return true;
    }

    bool CancelSelection(std::uint64_t id) {
        if (!view_.visible || id != view_.id) return false;
        Close(view_.default_selection);
        return true;
    }

    bool CancelWait(ScriptToken token) {
        if (!waiting_ || *waiting_ != token) return false;
        if (view_.visible) Close(-1);
        waiting_.reset();
        return true;
    }

    std::optional<ScriptToken> TakeCompletion() {
        if (view_.visible) return {};
        const auto completed = waiting_;
        waiting_.reset();
        return completed;
    }

    void Reset() {
        Close(-1);
        waiting_.reset();
    }

private:
    void Close(std::int32_t selection) {
        view_.last_selection = selection;
        view_.visible = false;
        view_.default_selection = 0;
        view_.question.clear();
        view_.options.clear();
    }

    StoryChoiceView view_;
    std::optional<ScriptToken> waiting_;
};

} // namespace pal4::portable
