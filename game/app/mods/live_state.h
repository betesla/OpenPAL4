#pragma once
#include <cstdint>
#include <string>
namespace pal4::mods::live {
// A frame snapshot is observational. The command channel never receives an
// engine pointer, a VM address, or a ledger mutation token.
struct Node {
    std::string key,owner,why;
    std::size_t step{};
    bool room{};
};
struct Stage {
    std::string key,owner,marker;
    std::size_t actors{};
    std::uint64_t ms{};
};
inline thread_local Node node;
inline thread_local Stage stage;
inline thread_local const char* view="original";
}
