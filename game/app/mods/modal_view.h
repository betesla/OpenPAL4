#pragma once
#include <memory>

struct SDL_Window;
union SDL_Event;
namespace pal4::portable {struct ChapterHost;class DrawOverlayView;}
namespace pal4::mods {
class ModalView {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    ModalView();
    ~ModalView();
    void attach(std::shared_ptr<portable::DrawOverlayView>);
    void overlay();
    bool input(const SDL_Event&,portable::ChapterHost&);
    bool controlInput(const SDL_Event&,portable::ChapterHost&);
    void control(portable::ChapterHost&,float elapsed,bool available);
    void tick(portable::ChapterHost&,SDL_Window*,bool,bool);
    bool draw(portable::ChapterHost&);
    bool allowsNativeCamera(portable::ChapterHost&) const;
    bool cameraInputActive(portable::ChapterHost&) const;
    bool cameraTouchDistance(portable::ChapterHost&,int steps);
};
}
