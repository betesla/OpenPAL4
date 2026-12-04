#pragma once
#include "ui/game/inventory_view.h"
namespace pal4::portable {
// Existing Property consumers retain their typed facade over the shared
// inventory-page contract used by Property and Equipment.
using PropertyRow=InventoryRow;
using PropertyPointerEvent=InventoryPointerEvent;
using PropertyViewSnapshot=InventoryPageSnapshot;
class PropertyView:public InventoryPageView {};
}
