#pragma once

#include "core/scripting/script_stack.h"

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {

enum class StoryChoiceMode { dialogue, inn, common_select, common_message };
struct StoryChoiceView {
    std::uint64_t id{};
    bool visible{};
    std::string question;
    std::vector<std::string> options;
    std::int32_t default_selection{};
    std::int32_t last_selection{-1};
    StoryChoiceMode mode{StoryChoiceMode::dialogue};
    bool inn_delegate_enabled{};
    std::int32_t inn_result{-1};
    float common_x{},common_y{};
    std::int32_t common_result{};
};

// Cached Scene SelectDialog, with one live wait and zero-based button indices.
class StoryChoice final {
public:
    static bool Handles(int service) noexcept {
        return service == 162 || service == 163 || service == 197 || service == 198 || service == 206 || service == 229 || service == 307 || service == 306 || service == 317;
    }

    ScriptResponse Invoke(const ScriptRequest& request) {
        const auto& call = request.call;
        const auto argument_count = call.system_id == 163 || call.system_id == 198 || call.system_id == 229 ? 0u : (call.system_id==306 || call.system_id==317) ? 3u : 1u;
        if (!Handles(call.system_id) || call.arguments.size() != argument_count)
            throw std::invalid_argument("invalid SelectDialog script arguments");
        if (call.system_id == 163) return {view_.last_selection, false};
        if (call.system_id == 198) return {view_.inn_result, false};
        if (call.system_id == 229) return {std::int32_t(view_.common_result==1), false};
        if (view_.visible || waiting_) throw std::logic_error("SelectDialog already owns a script wait");
        if(call.system_id==306 || call.system_id==317){
            if(view_.id==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("CommonDialog identity exhausted");
            view_.mode=call.system_id==306?StoryChoiceMode::common_message:StoryChoiceMode::common_select;view_.question=std::get<std::string>(call.arguments[0]);
            view_.common_x=std::get<float>(call.arguments[1]);view_.common_y=std::get<float>(call.arguments[2]);
            view_.common_result=0;++view_.id;view_.visible=true;waiting_=request.token;return {{},true};
        }
        if (call.system_id == 197) {
            if (view_.id == std::numeric_limits<std::uint64_t>::max())
                throw std::overflow_error("InnSelector identity exhausted");
            view_.mode = StoryChoiceMode::inn;
            view_.inn_delegate_enabled = std::get<bool>(call.arguments[0]);
            view_.inn_result = -1;
            ++view_.id;
            view_.visible = true;
            waiting_ = request.token;
            return {{}, true};
        }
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
        view_.mode = StoryChoiceMode::dialogue;
        ++view_.id;
        view_.last_selection = -1;
        view_.visible = true;
        waiting_ = request.token;
        return {{}, true};
    }

    const StoryChoiceView& View() const noexcept { return view_; }

    // Nested presentation may stage its own options without consuming a prior
    // result. Preserve the monotonic id so stale UI callbacks remain invalid.
    void ExchangeInactive(StoryChoiceView& state){
        if(view_.visible || waiting_ || state.visible)throw std::logic_error("active choice cannot be exchanged");
        const auto id=view_.id;
        using std::swap;swap(view_,state);view_.id=id;
    }

    bool Choose(std::uint64_t id, std::int32_t index) {
        if(view_.mode==StoryChoiceMode::common_message){if(!view_.visible || id!=view_.id || index!=1)return false;Close(index);return true;}
        if(view_.mode==StoryChoiceMode::common_select){if(!view_.visible || id!=view_.id || (index!=1 && index!=2))return false;view_.common_result=index;Close(index);return true;}
        if (view_.mode == StoryChoiceMode::inn) {
            if (!view_.visible || id != view_.id || index < 0 || index > 2 ||
                (index == 2 && !view_.inn_delegate_enabled)) return false;
            view_.inn_result = index;
            Close(index);
            return true;
        }
        if (!view_.visible || id != view_.id || index < 0 ||
            static_cast<std::size_t>(index) >= view_.options.size()) return false;
        Close(index);
        return true;
    }

    bool CancelSelection(std::uint64_t id) {
        if (!view_.visible || id != view_.id) return false;
        if(view_.mode==StoryChoiceMode::common_message){Close(1);return true;}
        if(view_.mode==StoryChoiceMode::common_select){view_.common_result=2;Close(2);return true;}
        if (view_.mode == StoryChoiceMode::inn) { view_.inn_result = 0; Close(0); return true; }
        Close(view_.default_selection);
        return true;
    }

    bool CancelWait(ScriptToken token) {
        if (!waiting_ || *waiting_ != token) return false;
        if (view_.mode == StoryChoiceMode::inn) view_.inn_result = -1;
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
        view_.inn_result = -1;
        view_.mode = StoryChoiceMode::dialogue;
        view_.inn_delegate_enabled = false;
        waiting_.reset();
    }

private:
    void Close(std::int32_t selection) {
        if (view_.mode == StoryChoiceMode::dialogue) view_.last_selection = selection;
        view_.visible = false;
        view_.default_selection = 0;
        view_.question.clear();
        view_.options.clear();
    }

    StoryChoiceView view_;
    std::optional<ScriptToken> waiting_;
};

} // namespace pal4::portable
