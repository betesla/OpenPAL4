#pragma once
#include <string>
#include <vector>
namespace pal4::portable {
// Ordinary formatted-text presentation state, independent of script/tutorial
// services, fonts, layout engines and platform objects.
struct TextWindowSnapshot {
    bool visible{},hint{};
    float content_height{},viewport_width{},viewport_height{},scroll{},maximum{};
    std::vector<std::string> lines;
    std::string layout;
};
}
