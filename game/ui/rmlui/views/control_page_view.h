#pragma once
#include "ui/game/control_page_view.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
enum class RootSizing { converted,source_maximum };
std::shared_ptr<portable::ControlPageView> CreateControlPageView(Rml::Context&,std::string root,portable::UiReader,std::string layout,std::function<void()> activated={},RootSizing sizing=RootSizing::converted);
bool ControlPageRootHasClass(const portable::ControlPageView&,const char* name);
// On a temporary control lock, an eligible movement HUD can hide its
// document until SetPresented(true). Passing false always releases it.
void HideMovementHudControl(portable::ControlPageView&,bool temporary);
// Override a screen-docked document's authored vertical anchor without
// changing the source-coordinate SetPosition contract.
void SetControlPageRootTopDocked(portable::ControlPageView&,bool top);
// Place a viewport child at a fractional anchor plus a fixed dp offset.
// Source-canvas views still use their existing absolute positions.
bool TrySetViewportAnchor(portable::ControlPageView&,std::string_view control,
                          std::array<float,2> anchor,std::array<float,2> offset);
// Flip only the authored background, never its child buttons or hit regions.
void SetControlPageSpriteFlippedY(portable::ControlPageView&,std::string_view control,bool flipped);
#ifdef PAL4_OHOS
// Optional diagnostic trace for dynamic bar sizing on HarmonyOS.
void SetControlPageTracePath(std::string path);
#endif
}
