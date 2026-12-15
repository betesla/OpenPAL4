#include "ui/rmlui/views/font_metrics.h"
#include <RmlUi/Core.h>
#include <stdexcept>
#include <ft2build.h>
#include FT_FREETYPE_H
namespace pal4::rmlui {
float OriginalFontBaseline(std::span<const std::uint8_t> bytes,int size){
    FT_Library library{};FT_Face face{};
    if(bytes.empty()||size<=0||FT_Init_FreeType(&library))throw std::runtime_error("original font baseline initialization failed");
    if(FT_New_Memory_Face(library,bytes.data(),static_cast<FT_Long>(bytes.size()),0,&face)){FT_Done_FreeType(library);throw std::runtime_error("original font baseline face failed");}
    if(FT_Set_Pixel_Sizes(face,0,unsigned(size))||!face->units_per_EM){FT_Done_Face(face);FT_Done_FreeType(library);throw std::runtime_error("invalid original font baseline size");}
    const float result=float(face->ascender)/float(face->units_per_EM)*float(face->size->metrics.y_ppem);
    FT_Done_Face(face);FT_Done_FreeType(library);return result;
}

portable::DialogFontMetrics FontMetrics(const std::string& family,int size,std::span<const std::uint8_t> original_font){
    auto* engine=Rml::GetFontEngineInterface();
    const auto face=engine->GetFontFaceHandle(family,Rml::Style::FontStyle::Normal,Rml::Style::FontWeight::Normal,size);
    if(!face)throw std::runtime_error("missing RmlUi font: "+family);
    portable::DialogFontMetrics result;
    result.line_spacing=engine->GetFontMetrics(face).line_spacing;
    if(!original_font.empty()){
        FT_Library library{};FT_Face original{};
        if(FT_Init_FreeType(&library))throw std::runtime_error("original font metrics initialization failed");
        const auto error=FT_New_Memory_Face(library,original_font.data(),static_cast<FT_Long>(original_font.size()),0,&original);
        if(error){FT_Done_FreeType(library);throw std::runtime_error("original font metrics face failed");}
        if(FT_Set_Pixel_Sizes(original,0,unsigned(size))||!original->units_per_EM){FT_Done_Face(original);FT_Done_FreeType(library);throw std::runtime_error("invalid original font metrics size");}
        // CEGUI 0.4.1 uses the unrounded design height, rather than FreeType's
        // rounded size->metrics.height. Preserve it for the original line flow.
        result.line_spacing=(float(original->height)/float(original->units_per_EM))*float(original->size->metrics.y_ppem);
        FT_Done_Face(original);FT_Done_FreeType(library);
    }
    result.extent=[engine,face](std::u32string_view value){
        const Rml::String language="zh";const Rml::TextShapingContext shaping{language,Rml::Style::Direction::Auto,Rml::Style::FontKerning::None,0};
        return float(engine->GetStringWidth(face,portable::EncodeDialogUtf8(value),shaping));
    };
    result.character_at_pixel=[extent=result.extent](std::u32string_view value,float pixel){
        if(pixel<=0)return std::size_t{0};
        float advance=0;
        for(std::size_t i=0;i<value.size();++i){advance+=extent(value.substr(i,1));if(pixel<advance)return i;}
        return value.size();
    };
    return result;
}
}
