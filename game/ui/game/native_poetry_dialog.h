#pragma once
#include <cstdint>
#include <memory>
#include <functional>
namespace pal4 {
namespace portable {class PoetryView;}
using NativePoetryViewFactory=std::function<std::shared_ptr<portable::PoetryView>(unsigned)>;
class NativeCeguiUiSession;
class NativeUiFrameUpdate;
class NativeGameTimerQueue;
class NativePoetryRuntime;
// Owns the original game frame and a selected view. The recovered timing/wait
// logic is shared; explicit legacy diagnostics retain their real DLL path.
class NativePoetryDialog final {
public:
    NativePoetryDialog(NativeCeguiUiSession&, NativeUiFrameUpdate&, NativeGameTimerQueue&,NativePoetryViewFactory={});
    ~NativePoetryDialog();
    void Show(std::uint32_t index);
    void Close();
    bool Visible() const;
    std::uint32_t FrameAddress() const;
    bool HandleTimer(std::uint32_t owner, std::uint32_t method);
    float CharacterAlpha(unsigned index)const;
    std::shared_ptr<portable::PoetryView> View()const;
private:
    std::unique_ptr<NativePoetryRuntime> runtime_;
};
}
