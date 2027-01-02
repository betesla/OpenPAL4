#pragma once
#include "launcher/ui/home.h"
#include <string_view>

namespace pal4::switch_game {
// Offline OpenCV QRCodeEncoder, byte mode, level M, v3. Bit 0 is leftmost.
// Keep a four-module white margin on every side when drawing.
static_assert(std::string_view(ui::cnb) == "https://cnb.cool/OpenPAL4/OpenPAL4",
              "Regenerate the offline QR for the new CNB project URL");
inline constexpr unsigned cnbQr[29] = {
    0x1fc5347fu, 0x104bdd41u, 0x1751665du, 0x175ee25du, 0x17464f5du, 0x104e3641u,
    0x1fd5557fu, 0x00137c00u, 0x091fc655u, 0x1276d9a5u, 0x1c412de4u, 0x095b8727u,
    0x1a7615f0u, 0x12f02182u, 0x1a335f74u, 0x0acff996u, 0x1a61c56eu, 0x1671d910u,
    0x1822247du, 0x0b568c26u, 0x01fb1cd7u, 0x1d1fb500u, 0x1b55527fu, 0x1b12ea41u,
    0x11f2555du, 0x1d93de5du, 0x13893d5du, 0x095f3441u, 0x1953c57fu,
};
} // namespace pal4::switch_game
