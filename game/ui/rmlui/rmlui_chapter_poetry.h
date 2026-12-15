#pragma once

#include "ui/game/poetry_view.h"
#include "core/scripting/script_stack.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace Rml { class Context; }
namespace pal4::portable { struct ChapterHost; }
namespace pal4::sdl_game {

// Borrows the active chapter's script services and shared Rml context.
// Close before stopping or replacing the chapter.
class RmlChapterPoetry final {
public:
    struct Snapshot {
        std::uint64_t sequence{};
        std::int32_t index{};
        std::optional<portable::ScriptToken> token;
        bool visible{}, completed{};
        portable::PoetrySnapshot view;
    };

    RmlChapterPoetry(portable::ChapterHost&, Rml::Context&, std::string assets);
    ~RmlChapterPoetry();
    RmlChapterPoetry(const RmlChapterPoetry&) = delete;
    RmlChapterPoetry& operator=(const RmlChapterPoetry&) = delete;

    void Advance(float elapsed);
    bool Draw(float elapsed);
    bool Visible() const;
    Snapshot Observe() const;
    void Close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
