#pragma once
#include <cstdint>
#include <vector>
namespace pal4::vkmods {
struct DirectionalShaders {std::vector<std::uint32_t> vertex,fragment;};
// Only trusted built-in code. User-provided forward programs remain atomic-v1.
DirectionalShaders CompileDirectional(bool query,bool audit,bool bounce=false);
DirectionalShaders CompilePoints(bool query,bool audit);
DirectionalShaders CompileSkin();
}
