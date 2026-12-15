#pragma once
#include <filesystem>
#include <functional>
#include <memory>
class asIScriptContext;
namespace pal4 {class NativeWorldMapWindow;class NativeScriptWorldMapRuntime;}
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Opt-in synthetic SDK script fixture. The production game frame loop owns
// WorldMap updates; this probe only ticks its own SDK context and queues input.
class NativeWorldMapScriptProbe final {
public:
    using WaitFactory=std::function<std::unique_ptr<NativeScriptWorldMapRuntime>(asIScriptContext&)>;
    using Layout=std::function<NativeWorldMapWindow&()>;
    NativeWorldMapScriptProbe(std::filesystem::path,WaitFactory,Layout);
    ~NativeWorldMapScriptProbe();
    bool Observe(const NativeSmokeObservation&,bool ready,const std::function<void(const std::filesystem::path&)>& capture);
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
