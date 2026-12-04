#pragma once
#include <cstdint>
#include <memory>
#include <string_view>
#include <stdexcept>
namespace pal4 {
namespace portable {class ControlPageView;}
// Shared navigation borrows the creating selector's bounded image and controls.
class INativeSelectorNavigationLayout {
public:
    virtual ~INativeSelectorNavigationLayout()=default;
    virtual std::uint32_t FrameAddress()const noexcept=0;
    virtual std::uint32_t RootAddress()const noexcept=0;
    // Input identity can be page-owned even when no legacy DLL root exists.
    virtual std::uint32_t InputRootIdentity()const noexcept{return RootAddress();}
    virtual std::uint32_t ImageSize()const noexcept=0;
    virtual bool AcceptsInputWindow(std::uint32_t)const noexcept=0;
    virtual std::uint32_t& Word(std::uint32_t)=0;
    virtual void RethrowEventError()=0;
    // Optional modern presentation. Legacy selectors keep their existing path.
    virtual std::shared_ptr<portable::ControlPageView> ControlView()const{return {};}
    virtual std::string_view ControlName(std::uint32_t)const{throw std::logic_error("selector has no modern controls");}
    virtual void ActivateControl(std::uint32_t){throw std::logic_error("selector has no modern input");}
};
}
