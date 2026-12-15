#pragma once
#include "ui/game/role_state_view.h"
namespace Rml {class Context;}
namespace pal4::rmlui {
std::shared_ptr<portable::RoleStateView> CreateRoleStateView(Rml::Context&,std::string assets,portable::UiReader,std::function<void()> activated);
}
