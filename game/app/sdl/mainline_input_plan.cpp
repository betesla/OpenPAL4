#include "mainline_input_plan.h"
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
namespace pal4::graphics::test {
MainlineInputPlan::MainlineInputPlan(std::istream& source){
    std::string line;
    while(std::getline(source,line)){
        if(const auto comment=line.find('#');comment!=std::string::npos)line.resize(comment);
        std::istringstream row(line);row>>std::ws;if(row.eof())continue;
        int frames{},confirm{};MainlineInput input;std::string trailing;
        if(!(row>>frames>>input.x>>input.y>>confirm)||row>>trailing||frames<1||frames>10000||
            !std::isfinite(input.x)||!std::isfinite(input.y)||std::abs(input.x)>1||std::abs(input.y)>1||
            (confirm!=0&&confirm!=1)||segments_.size()>=128||Frames()+frames>10000)
            throw std::invalid_argument("invalid or unbounded mainline input segment");
        input.confirm=confirm!=0;segments_.push_back({Frames()+static_cast<std::uint32_t>(frames),input});
    }
    if(!source.eof()||segments_.empty())throw std::invalid_argument("empty or unreadable mainline input plan");
}
std::uint32_t MainlineInputPlan::Frames()const{return segments_.empty()?0:segments_.back().end;}
std::optional<MainlineInput> MainlineInputPlan::At(std::uint32_t frame)const{
    for(const auto& segment:segments_)if(frame<segment.end)return segment.input;
    return {};
}
}
