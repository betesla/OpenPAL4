#pragma once
#include <filesystem>
#include <functional>
#include <memory>
class asIScriptContext;
namespace pal4 {class NativeSelectDialogLayout;class NativeScriptSelectDialogRuntime;}
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Opt-in synthetic SDK script fixture. The production game frame loop owns
// ModalFrame updates; this probe only ticks its own SDK context and queues input.
class NativeSelectScriptProbe final {
public:
    using WaitFactory=std::function<std::unique_ptr<NativeScriptSelectDialogRuntime>(asIScriptContext&)>;
    using Layout=std::function<NativeSelectDialogLayout&()>;
    NativeSelectScriptProbe(std::filesystem::path,WaitFactory,Layout);
    ~NativeSelectScriptProbe();
    bool Observe(const NativeSmokeObservation&,bool ready,const std::function<void(const std::filesystem::path&)>& capture);
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
