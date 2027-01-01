#pragma once
#include <string>

inline std::string compose(const std::string& stone, const std::string& rain, unsigned level) {
    std::string src = R"(#version 450
layout(local_size_x=8, local_size_y=8) in;
layout(binding=0, rgba8ui) uniform writeonly uimage2D target;
layout(push_constant) uniform Tag { uint frame; };
struct Surface { uvec3 color; uint roughness; };
#line 1 1
)" + stone;
    if (!rain.empty())
        src += "\nconst uint WET_LEVEL=" + std::to_string(level) + "u;\n#line 1 2\n" + rain;
    src += R"(
#line 1 0
void main() {
    uvec2 p = gl_GlobalInvocationID.xy;
    Surface s;
    addStone(s,p);
)";
    if (!rain.empty()) src += "    applyRain(s,p);\n";
    return src + R"(
    uint highlight = (255u - s.roughness) / 4u;
    imageStore(target, ivec2(p), uvec4(s.color + highlight, frame));
}
)";
}
