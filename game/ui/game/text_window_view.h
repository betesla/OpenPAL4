#pragma once
#include "ui/game/text_window_snapshot.h"
#include "core/scripting/tutorial.h"
#include "ui/game/tutorial_assets.h"
namespace pal4::portable {
class TextWindowView {
public:
    virtual ~TextWindowView()=default;
    virtual void Prepare(const TutorialView&,const TutorialPresentation&)=0;
    // Update a retained document before another view renders the shared context.
    virtual void Update(float elapsed)=0;
    virtual void Draw(float elapsed)=0;
    virtual void Close()=0;
    virtual void Scroll(float pixels)=0;
    virtual TextWindowSnapshot Snapshot() const=0;
    // Original 800x600 pointer coordinates; callbacks happen after dispatch.
    virtual void PointerMove(float x,float y)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
};
}
