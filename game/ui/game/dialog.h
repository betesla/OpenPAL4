#pragma once
#include "core/scripting/script_stack.h"
#include "ui/game/dialog_assets.h"
#include "ui/game/dialog_text.h"
#include "ui/game/dialog_typewriter.h"
#include <iosfwd>

namespace pal4::portable {
struct DialogVoiceBindings {
    std::function<bool()> enabled;
    std::function<std::uint32_t(std::string_view)> play;
    std::function<void(std::uint32_t)> stop;
};
struct DialogPageStatus {
    std::uint64_t generation{},id{};
    std::uint32_t page{},length{},voice{};
    bool finished{},last{};
};
struct DialogView {
    std::uint64_t generation{},id{},revision{};
    bool visible{},configured{},portrait_left{};
    std::string text,display_text;
    std::vector<DialogTextRun> text_runs;
    UiImage portrait;
    std::uint32_t characters{},shown{},page{},page_start{},page_end{};
    float font_extent{};
    std::array<float,4> text_rect{},portrait_rect{};
    std::vector<DialogTextNode> text_nodes;
    std::optional<DialogTypingCursor> typing;
    std::array<float,4> click_rect{};
};
// A single game-thread owner. UI callbacks must carry both generation and id.
class DialogServices final:public IScriptContextServices {
public:
    DialogServices(IScriptContextServices& next,DialogAssets& assets,std::uint64_t generation,DialogVoiceBindings voice={});
    DialogServices(DialogAssets& assets,std::uint64_t generation);
    ~DialogServices();
    void Prepare();
    void BindRandom(std::function<std::int32_t()> random);
    void PresentText(std::string_view utf8);
    void PresentPortrait(std::string_view name,bool left);
    void ClosePresentation();
    void OnCall(const ScriptRequest& request) override;
    ScriptResponse Invoke(const ScriptRequest& request) override;
    bool Configure(std::uint64_t generation,std::uint64_t id,std::span<const std::uint32_t> page_ends,float font_extent);
    // 由字体排版器提交节点/行/分页结果；共享服务负责逐字、确认与脚本等待。
    bool ConfigureRich(std::uint64_t generation,std::uint64_t id,std::span<const DialogPageLayout> pages,float font_extent);
    bool Confirm(std::uint64_t generation,std::uint64_t id);
    void SetTextRate(float rate);
    void Advance(float elapsed);
    // Cancels only the matching live wait; never publishes a completion token.
    bool Cancel(ScriptToken token);
    std::optional<ScriptToken> TakeCompletion();
    std::uint64_t Revision() const;
    bool Visible() const noexcept;
    // No text, portrait or layout copies when polling the active page.
    DialogPageStatus PageStatus() const;
    DialogView View() const;
    std::vector<std::string> ResourceMembers() const;
    void WriteReport(std::ostream& out) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
