#pragma once

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/RenderInterface.h>
#include <functional>

namespace pal4::rmlui {
// Only enclose a single synchronous Rml render. A game UI frame can also
// contain arbitrary other drawing, target changes and scene snapshots.
struct ContextGeometry {
    virtual ~ContextGeometry()=default;
    virtual void DrawGeometryRun(const std::function<void()>& render)=0;
};

inline void RenderUiContext(Rml::Context& context){
#if defined(__SWITCH__) || defined(PAL4_TEST_UI_RUNS)
    if(auto* run=dynamic_cast<ContextGeometry*>(Rml::GetRenderInterface())){
        run->DrawGeometryRun([&]{context.Render();});
        return;
    }
#endif
    context.Render();
}
}
