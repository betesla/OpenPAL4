#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <iosfwd>
namespace pal4::portable {
struct ChapterHost;
// Active-arena composition. Borrows the real Combat host, scripts, collision,
// graphics and arena; close before any of those owners or the Engine retire.
class ChapterMonsterGameplay final {
public:
    explicit ChapterMonsterGameplay(ChapterHost&);
    ~ChapterMonsterGameplay();
    ChapterMonsterGameplay(const ChapterMonsterGameplay&)=delete;
    ChapterMonsterGameplay& operator=(const ChapterMonsterGameplay&)=delete;
    void CollisionEvent(std::uint32_t,bool,std::uint32_t);
    void Close();
    std::size_t ActorCount() const;
    std::uint32_t WorldToken() const;
    bool SetHide(std::string_view,bool);
    void LeaveCombatStateMonsters();
    void ClearCombatStateMonsters();
    void WriteReport(std::ostream&)const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
