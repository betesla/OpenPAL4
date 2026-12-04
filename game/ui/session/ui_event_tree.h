#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4::portable {class ObjectMemory;}

// Owns UIFrameManager+260, with original single-handler event semantics.
class ChapterUiEventTree final {
public:
    using Handler=std::function<std::uint8_t(const std::array<std::uint32_t,2>&)>;
    ChapterUiEventTree(pal4::portable::ObjectMemory&,std::uint32_t manager);
    ~ChapterUiEventTree();
    ChapterUiEventTree(const ChapterUiEventTree&)=delete;
    ChapterUiEventTree& operator=(const ChapterUiEventTree&)=delete;
    void Register(std::string_view key,Handler handler);
    bool Remove(std::string_view key);
    std::uint8_t Dispatch(std::string_view key,const std::array<std::uint32_t,2>& payload);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
