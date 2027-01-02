#pragma once

#include <windows.h>

namespace pal4::sdl_game::windows {
// Load both sizes from the executable, not from the process working directory.
inline HICON WindowIcon(bool isSmall) {
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(102),
        IMAGE_ICON, GetSystemMetrics(isSmall ? SM_CXSMICON : SM_CXICON),
        GetSystemMetrics(isSmall ? SM_CYSMICON : SM_CYICON), LR_SHARED));
}
} // namespace pal4::sdl_game::windows
