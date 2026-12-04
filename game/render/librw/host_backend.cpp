#include "render/librw/librw_host_backend.h"
#include "render/librw/librw_device.h"
#include "backend_factory.h"
#include <utility>
#include <cstring>
#include <cstdio>

namespace pal4::graphics {
namespace {
bool Fail(std::string& error,const char* text){error=text;return false;}
class HostDevice final:public LibrwDevice {
    HostGlContext context_;
    rw::gl3::Shader::DiagnosticCallback previousDiagnostic_{};
    bool diagnosticBound_{};
public:
    ~HostDevice() override {
        shutdown();
        if(diagnosticBound_)rw::gl3::Shader::diagnosticCallback=previousDiagnostic_;
    }
    bool initialize(const HostGlContext& context,std::string& error){
        if(rw::Engine::state!=rw::Engine::Dead)return Fail(error,"host device requires an unused librw engine");
        if(!context.isCurrent || !context.getProcAddress || !context.drawableSize ||
           !context.isCurrent(context.user))
            return Fail(error,"host descriptor requires a current context, resolver and valid dimensions");
        if(context.version<(context.gles?30:33))return Fail(error,"current librw shader dialect requires ES3.0 or desktop3.3");
        // Inspect the actual API before modifying the process-wide loader. A
        // rejected descriptor must not replace another API's function table.
        const auto getString=reinterpret_cast<PFNGLGETSTRINGPROC>(context.getProcAddress("glGetString"));
        if(!getString)return Fail(error,"host GL version entry point is missing");
        const char* version=reinterpret_cast<const char*>(getString(GL_VERSION));
        if(!version || (std::strstr(version,"OpenGL ES")!=nullptr)!=context.gles)
            return Fail(error,"host GL API does not match its descriptor");
        const char* numeric=context.gles?std::strstr(version,"OpenGL ES "):version;
        if(context.gles && numeric)numeric+=10;
        int major{},minor{};
        if(!numeric || std::sscanf(numeric,"%d.%d",&major,&minor)!=2)return Fail(error,"host GL version cannot be read");
        if(major*10+minor<context.version)return Fail(error,"host GL version is below the requested API");
        if(!((context.gles?gladLoadGLES2Loader:gladLoadGLLoader)((GLADloadproc)context.getProcAddress,context.version)))
            return Fail(error,"host GL function loading failed");
        int width{},height{};context.drawableSize(context.user,&width,&height);
        if(width<=0 || height<=0)return Fail(error,"host drawable is unavailable");
        context_=context;rw::EngineOpenParams params{};
        params.width=width;params.height=height;params.windowtitle="PAL4 host GL";
        params.host.user=&context_;
        params.host.isCurrent=[](void* data)->rw::bool32{const auto& c=*static_cast<HostGlContext*>(data);return c.isCurrent(c.user);};
        params.host.getProcAddress=context_.getProcAddress;
        params.host.drawableSize=[](void* data,rw::int32* w,rw::int32* h){const auto& c=*static_cast<HostGlContext*>(data);c.drawableSize(c.user,w,h);};
        params.host.present=nullptr; // Presentation remains entirely host-owned.
        params.host.gles=context_.gles;params.host.version=context_.version;
        previousDiagnostic_=rw::gl3::Shader::diagnosticCallback;
        rw::gl3::Shader::diagnosticCallback=context_.shaderDiagnostics;diagnosticBound_=true;
        return initializeEngine(params,true,context_.driver,[this]{return context_.isCurrent(context_.user);},error);
    }
};
}
std::unique_ptr<portable::RenderBackend> CreateLibrwHostBackend(const HostGlContext& host,std::string& error,LibrwBackendOptions options){
    auto device=std::make_shared<HostDevice>();if(!device->initialize(host,error))return {};
    return MakeLibrwBackend(std::move(device),error,options);
}
}
