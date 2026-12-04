#pragma once
#include "render/librw/librw_render_backend.h"
namespace pal4::graphics {
// Native composition boundary, usable with EGL/EAGL or another host. The host
// owns and retains user/context/current thread until every GPU resource retires.
// This descriptor never creates, switches, destroys or presents a context.
struct HostGlContext {
    void* user{};
    bool (*isCurrent)(void*){};
    void* (*getProcAddress)(const char*){};
    void (*drawableSize)(void*,int*,int*){};
    bool gles{true};
    int version{30}; // Minimum shared shader dialect: ES3.0 or desktop3.3.
    std::string driver{"host"};
    // Optional compiler/linker log sink. Must not throw or retain message data.
    void (*shaderDiagnostics)(const char* stage,const char* message){};
};
std::unique_ptr<portable::RenderBackend> CreateLibrwHostBackend(const HostGlContext&,std::string& error,LibrwBackendOptions={});
}
