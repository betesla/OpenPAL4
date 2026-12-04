#pragma once
#include "ui/game/text_window_view.h"
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
enum class IntroductionPageAction { close, history, story, worldview, sword,
                                    sub1, sub2, sub3, sub4, sub5 };

struct IntroductionRecord {
    std::uint32_t id{};
    std::string name;
    std::string body;
};

namespace pal4::portable {
class IntroductionView {
public:
    using Click=std::function<void(std::string_view)>;
    virtual ~IntroductionView()=default;
    virtual void Open(Click)=0;virtual void Close()=0;
    virtual void Draw(float elapsed)=0;virtual void AbandonGraphics() noexcept=0;
    virtual void SetText(std::string_view)=0;
    virtual void SetButtonText(std::string_view name,std::string_view text)=0;
    virtual void SetVisible(std::string_view name,bool)=0;
    virtual void SetEnabled(std::string_view name,bool)=0;
    virtual void SetSelected(std::string_view name,bool)=0;
    virtual void PointerMove(float x,float y)=0;virtual void PointerDown()=0;virtual void PointerUp()=0;virtual void PointerCancel()=0;
    virtual void Scroll(float pixels)=0;
    virtual TextWindowSnapshot TextSnapshot() const=0;
};
}
