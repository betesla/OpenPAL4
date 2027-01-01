#pragma once
#include "app/mods/content_provider.h"
#include "app/mods/dev_provider.h"
#include "core/mods/presentation_files.h"
#include <ostream>

namespace pal4::mods::presentation_files {
class FontSession {
    portable::text::Faces faces_;
    portable::text::Binding binding_;
    static portable::text::Faces Load(std::ostream& trace){
        const auto input=GetContent(fonts);
        if(!input)return {};
        const auto status=Data::parse(DevRequest(R"({"op":"status"})"));
        const auto& lock=status.at("lock");
        require(input->generation==status.at("generation")&&input->package==lock.at("resources").at(fonts).get<std::string>(),
                "font policy changed during host initialization");
        auto result=ParseFonts(Data::parse(input->text),lock.at("settings").at(input->package));
        for(const auto& [family,choice]:result)
            trace<<"UI typography family="<<family<<" member="<<(choice.file.empty()?"default":choice.file)
                 <<" raster="<<choice.scale<<std::endl;
        return result;
    }
public:
    explicit FontSession(std::ostream& trace):faces_(Load(trace)),binding_(faces_){}
};
}
