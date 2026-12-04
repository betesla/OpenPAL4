#pragma once

#include "core/scripting/script_stack.h"
#include <stdexcept>

namespace pal4::portable {

// giShowQuestDialog suspends its context. The application returns from the
// modal state before releasing the wait so giGetQuestDialogResult sees the choice.
class QuestDialog final {
public:
    ScriptResponse Invoke(const ScriptRequest& request) {
        if (request.call.system_id == 208 && request.call.arguments.empty())
            return {result_, false};
        if (request.call.system_id != 207 || request.call.arguments.size() != 1)
            throw std::invalid_argument("invalid QuestDialog script arguments");
        if (waiting_)
            throw std::logic_error("QuestDialog already owns a script wait");
        text_ = std::get<std::string>(request.call.arguments.front());
        result_ = 0;
        waiting_ = request.token;
        visible_ = true;
        return {{}, true};
    }

    [[nodiscard]] bool Visible() const noexcept { return visible_; }
    [[nodiscard]] std::string_view Text() const noexcept { return text_; }

    bool Choose(bool yes) noexcept {
        if (!visible_)
            return false;
        result_ = yes ? 1 : 0;
        visible_ = false;
        return true;
    }

    std::optional<ScriptToken> TakeCompletion() noexcept {
        if (visible_)
            return {};
        const auto token = waiting_;
        waiting_.reset();
        return token;
    }

    bool CancelWait(ScriptToken token) noexcept {
        if (waiting_ != token)
            return false;
        Reset();
        return true;
    }

    void Reset() noexcept {
        waiting_.reset();
        text_.clear();
        result_ = 0;
        visible_ = false;
    }

private:
    std::optional<ScriptToken> waiting_;
    std::string text_;
    std::int32_t result_{};
    bool visible_{};
};

} // namespace pal4::portable
