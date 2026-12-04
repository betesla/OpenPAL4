#pragma once
#include "render/librw/librw_render_backend.h"
namespace pal4::graphics {
class LibrwDevice;
std::unique_ptr<portable::RenderBackend> MakeLibrwBackend(std::shared_ptr<LibrwDevice>,std::string&,LibrwBackendOptions);
}
