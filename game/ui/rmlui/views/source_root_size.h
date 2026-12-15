#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
namespace pal4::rmlui::detail {
inline std::array<float,4> ParseSourceRootMaximum(const std::string& text){
    std::array<float,4> maximum{};
    if(std::sscanf(text.c_str(),"{{%f,%f},{%f,%f}}",&maximum[0],&maximum[1],&maximum[2],&maximum[3])!=4)throw std::runtime_error("source root maximum size syntax");
    for(const auto value:maximum)if(!std::isfinite(value))throw std::runtime_error("source root maximum size value");
    return maximum;
}
}
