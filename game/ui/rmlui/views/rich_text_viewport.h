#pragma once
#include "ui/game/text_window_view.h"
#include <memory>
namespace pal4::rmlui {
class Session;
// Owns generated children of one FormatEditbox; the page/Session outlive it.
// Uses original canvas coordinates. The page owns RmlUi event dispatch.
class RichTextViewport final {
public:
    RichTextViewport(Session&,portable::DialogAssets&,std::string page,std::string control);
    ~RichTextViewport();
    void Prepare(const portable::TutorialPresentation&,std::string_view source,bool wrapping=true);
    std::array<float,2> TextExtent() const;
    void Scroll(float pixels);
    void PointerMove(float x,float y);void PointerDown();void PointerUp();void PointerCancel();
    portable::TextWindowSnapshot Snapshot() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
