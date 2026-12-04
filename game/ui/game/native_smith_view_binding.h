#pragma once
#include "ui/game/native_control_list_binding.h"
namespace pal4 {
// Smith keeps its source namespace while sharing value-cell ownership with Trade.
class NativeSmithViewBinding final : public NativeControlListBinding {
public:
    NativeSmithViewBinding(std::shared_ptr<portable::ControlPageView> view,portable::UiReader reader)
        :NativeControlListBinding("SmithWindow/",std::move(view),std::move(reader),1u){}
};
}
