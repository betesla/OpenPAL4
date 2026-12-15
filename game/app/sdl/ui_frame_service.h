#pragma once
#include <functional>
#include <memory>
#include <utility>
namespace pal4::sdl_game {
// Selects how existing player UI draws are bracketed. The game owns all input,
// view state and services; the platform owns the rendering context/session.
class UiFrameService {
public:
    virtual ~UiFrameService()=default;
    virtual void Draw(const std::function<void()>&)=0;
    // Explicit render-pass APIs must compose scene UI before the scene frame
    // is ended; immediate-context implementations can draw afterwards.
    virtual bool DrawInsideScene()const noexcept{return false;}
};
class DirectUiFrameService final : public UiFrameService {
public:
    void Draw(const std::function<void()>& draw) override {draw();}
};
class CallbackUiFrameService final : public UiFrameService {
public:
    explicit CallbackUiFrameService(std::function<void(const std::function<void()>&)> callback):callback_(std::move(callback)){}
    void Draw(const std::function<void()>& draw) override {callback_(draw);}
private:
    std::function<void(const std::function<void()>&)> callback_;
};
}
