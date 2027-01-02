#pragma once

#include "core/scripting/script_stack.h"
#include "ui/game/ui_property_element.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace pal4::portable {

class JigsawPuzzle final {
public:
    enum class Phase { inactive, playing, won, exhausted };
    using ImageSize=std::function<std::array<float,2>(std::string_view,std::string_view)>;
    using ImageDraw=std::function<void(std::string_view,std::string_view,const UiFloatRect&)>;
    using Audio=std::function<void(std::string_view)>;

    JigsawPuzzle();
    ~JigsawPuzzle();
    void BindAssets(ImageSize image_size);
    void BindAudio(Audio audio);
    ScriptResponse Invoke(const ScriptRequest& request);
    bool visible() const noexcept;
    Phase phase() const noexcept;
    int remaining() const;
    const std::string& TitleUtf8() const;
    std::array<float,2> CellSize() const;
    void Pointer(std::array<float,2> origin,std::array<float,2> point);
    void KeyUp(std::uint32_t native_scan);
    bool Holding() const;
    void Confirm();
    void CycleFocus(bool next);
    void Close();
    void Draw(std::array<float,2> origin,const ImageDraw& draw);
    void Advance(float elapsed);
    std::optional<ScriptToken> TakeCompletion() noexcept;
    bool CancelWait(ScriptToken token) noexcept;
    void Reset() noexcept;

private:
    struct Board;
    std::unique_ptr<Board> board_;
    ImageSize image_size_;
    Audio audio_;
    std::optional<ScriptToken> wait_;
    std::int32_t result_{};
};

} // namespace pal4::portable
