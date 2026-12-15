#pragma once
#include "ui/game/control_page_view.h"
#include <array>
#include <functional>
#include <memory>
#include <string>
namespace Rml { class Context; }
namespace pal4::sdl_game {
class RmlInnSelector final {
public:
    using Choose=std::function<void(unsigned)>;
    RmlInnSelector(Rml::Context&,std::string,portable::UiReader,Choose);
    ~RmlInnSelector();
    RmlInnSelector(const RmlInnSelector&)=delete;
    RmlInnSelector& operator=(const RmlInnSelector&)=delete;
    void Sync(bool visible,bool delegate_enabled,const std::array<std::string,3>& labels);
    bool Active() const noexcept;
    bool Key(std::uint32_t);
    void Draw(float);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class RmlCommonSelection final {
public:
    RmlCommonSelection(Rml::Context&,std::string,portable::UiReader,RmlInnSelector::Choose);
    ~RmlCommonSelection();
    void Sync(bool,std::string_view,float,float,bool message_only=false,std::uint64_t id=0);
    bool Active() const noexcept;
    bool Key(std::uint32_t);
    void Draw(float);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
