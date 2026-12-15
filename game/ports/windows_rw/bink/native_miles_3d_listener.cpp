#include "ports/windows_rw/bink/native_miles_3d_listener.h"
#include "ports/windows_rw/bink/native_miles_digital_driver.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <map>
#include <stdexcept>
#include <utility>

static_assert(sizeof(void*) == 4u);
namespace pal4 {
namespace {
template<class T> T Export(void* library, const char* name) {
    const auto entry = GetProcAddress(static_cast<HMODULE>(library), name);
    if (!entry) throw std::runtime_error(std::string("Missing Miles export: ") + name);
    return reinterpret_cast<T>(entry);
}
}
class NativeMiles3dListener::Impl final : public IAudioProviderSearchRuntime {
public:
    NativeMilesDigitalDriver& driver;
    void* driver_handle{};
    std::function<void(std::uint32_t)> logger;
    using EnumerateFn = int(__stdcall*)(std::uint32_t*,std::uint32_t*,const char**);
    using OpenFn = int(__stdcall*)(std::uint32_t);
    using CloseFn = void(__stdcall*)(std::uint32_t);
    using ListenerFn = void*(__stdcall*)(std::uint32_t);
    using CloseListenerFn = void(__stdcall*)(void*);
    using PositionFn = void(__stdcall*)(void*,float,float,float);
    using GetPositionFn = void(__stdcall*)(void*,float*,float*,float*);
    using OrientationFn = void(__stdcall*)(void*,float,float,float,float,float,float);
    EnumerateFn enumerate;
    OpenFn open_provider;
    CloseFn close_provider;
    ListenerFn open_listener;
    CloseListenerFn close_listener;
    PositionFn position;
    GetPositionFn get_position;
    OrientationFn orientation;
    std::uint32_t provider{};
    void* listener{};
    bool provider_open{};
    bool silent_open{};
    std::array<float, 3> silent_position{};
    std::map<std::uint32_t,std::string> names;
    static Impl* active;
    Impl(NativeMilesDigitalDriver& d,std::function<void(std::uint32_t)> log)
        : driver(d),logger(std::move(log)),
          enumerate(Export<EnumerateFn>(d.Library(),"_AIL_enumerate_3D_providers@12")),
          open_provider(Export<OpenFn>(d.Library(),"_AIL_open_3D_provider@4")),
          close_provider(Export<CloseFn>(d.Library(),"_AIL_close_3D_provider@4")),
          open_listener(Export<ListenerFn>(d.Library(),"_AIL_open_3D_listener@4")),
          close_listener(Export<CloseListenerFn>(d.Library(),"_AIL_close_3D_listener@4")),
          position(Export<PositionFn>(d.Library(),"_AIL_set_3D_position@16")),
          get_position(Export<GetPositionFn>(d.Library(),"_AIL_3D_position@16")),
          orientation(Export<OrientationFn>(d.Library(),"_AIL_set_3D_orientation@28")) {}
    bool Enumerate(std::uint32_t& cursor,std::uint32_t& candidate,const char*& name) override {
        if (!enumerate(&cursor,&candidate,&name)) return false;
        names[candidate] = name ? name : "";
        return true;
    }
    std::int32_t Open(std::uint32_t candidate) override { return open_provider(candidate); }
    void Close(std::uint32_t candidate) override { close_provider(candidate); }
    bool HasLastError() override { return !driver.LastError().empty(); }
    void ReadLastError() override { (void)driver.LastError(); }
    void Log(std::uint32_t id) override { if(logger)logger(id); }
    void RequireListener() const {
        if (!listener || !driver_handle || driver.Handle() != driver_handle || active != this)
            throw std::logic_error("Miles 3D listener or creating driver is not active");
    }
};
NativeMiles3dListener::Impl* NativeMiles3dListener::Impl::active = nullptr;
NativeMiles3dListener::NativeMiles3dListener(NativeMilesDigitalDriver& driver,
    std::function<void(std::uint32_t)> logger) : impl_(std::make_unique<Impl>(driver,std::move(logger))) {}
NativeMiles3dListener::~NativeMiles3dListener() { Close(); }
bool NativeMiles3dListener::Open(std::string_view preferred) {
    auto& p=*impl_;
    if(p.listener){p.RequireListener();return true;}
    if(preferred.find('\0')!=std::string_view::npos)throw std::invalid_argument("Miles provider name contains NUL");
    if(p.driver.Silent()){
        p.silent_open=true;
        p.silent_position={};
        return true;
    }
    if(Impl::active)throw std::logic_error("Miles 3D listener already has an owner");
    if(!p.driver.Handle())throw std::logic_error("Miles 3D listener requires an opened digital driver");
    p.driver_handle=p.driver.Handle();Impl::active=&p;
    try {
        const std::string requested(preferred);
        p.provider=AudioSystem::Find3DProvider(requested.c_str(),p);
        if(!p.provider || p.open_provider(p.provider)!=0){Close();return false;}
        p.provider_open=true;
        p.listener=p.open_listener(p.provider);
        if(!p.listener){Close();return false;}
        p.position(p.listener,0.f,0.f,0.f);
        p.orientation(p.listener,0.f,0.f,1.f,0.f,1.f,-0.f);
        return true;
    } catch (...) { Close(); throw; }
}
void NativeMiles3dListener::SetPosition(const std::array<float,3>& value) {
    auto& p=*impl_;
    if(p.silent_open && p.driver.Silent()){p.silent_position=value;return;}
    p.RequireListener();p.position(p.listener,value[0],value[1],value[2]);
}
std::array<float,3> NativeMiles3dListener::Position() const {
    const auto& p=*impl_;
    if(p.silent_open && p.driver.Silent())return p.silent_position;
    p.RequireListener();std::array<float,3> value;
    p.get_position(p.listener,&value[0],&value[1],&value[2]);return value;
}
void NativeMiles3dListener::Close() {
    auto& p=*impl_;
    p.silent_open=false;
    if(p.listener){p.close_listener(p.listener);p.listener=nullptr;}
    if(p.provider_open){p.close_provider(p.provider);p.provider_open=false;}
    p.provider=0;p.driver_handle=nullptr;p.names.clear();
    if(Impl::active==&p)Impl::active=nullptr;
}
bool NativeMiles3dListener::Opened() const { return impl_->listener || (impl_->silent_open && impl_->driver.Silent()); }
std::uint32_t NativeMiles3dListener::Provider() const { return impl_->provider; }
std::string NativeMiles3dListener::ProviderName() const {
    const auto& p=*impl_;const auto found=p.names.find(p.provider);
    return found==p.names.end()?std::string{}:found->second;
}
}  // namespace pal4
