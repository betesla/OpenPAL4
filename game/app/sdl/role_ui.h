#pragma once
#include <array>
#include <memory>
#include <string>
#include <functional>
#include "ui/game/control_page_view.h"
class ChapterUiSession;
namespace CEGUI {class Window;}
namespace pal4::portable {struct ChapterHost;}
struct ChapterRoleCardSnapshot {
    unsigned player{},selection{};bool visible{},curtain{};
    std::string level,hp,mp,rage,experience,remaining;
    std::array<std::string,5> elements;
    std::array<float,3> bar_widths{};
};
struct ChapterRoleSnapshot {bool visible{};std::array<ChapterRoleCardSnapshot,4> cards;};
struct ChapterRoleServices {std::function<void(std::string_view)> warning;};
// Role-card presentation only. System state/camera/tutorial/page navigation
// belong to the system owner, not to the view backend.
class ChapterRoleUi final {
public:
    ChapterRoleUi(pal4::portable::ChapterHost&,ChapterUiSession& owner,ChapterRoleServices={});
    ChapterRoleUi(pal4::portable::ChapterHost&,std::shared_ptr<pal4::portable::ControlPageView>,ChapterRoleServices={});
    ~ChapterRoleUi();
    void Open();
    void Close();
    bool Key(unsigned original_key);
    bool TakeToolbarRequested();
    void Update(float elapsed);void Draw(float elapsed);
    void PointerMove(float x,float y);void PointerDown();void PointerUp();void PointerCancel();
    ChapterRoleSnapshot Snapshot()const;
    CEGUI::Window& Root();
    void AbandonGraphics()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
