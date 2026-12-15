#pragma once
#include <memory>
namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable { struct ChapterHost; class ChapterCombatSystemOwner; }
namespace pal4::sdl_game {
class ChapterCombatSoundEvents final {
public:
    ChapterCombatSoundEvents(portable::ChapterHost&,portable::ChapterCombatSystemOwner&,NativeScriptEventRouter&);
    ~ChapterCombatSoundEvents();
    ChapterCombatSoundEvents(const ChapterCombatSoundEvents&)=delete;
    ChapterCombatSoundEvents& operator=(const ChapterCombatSoundEvents&)=delete;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
