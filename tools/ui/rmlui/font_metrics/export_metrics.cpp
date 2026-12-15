#include <ft2build.h>
#include FT_FREETYPE_H
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <limits>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct Library {
    FT_Library value{};
    Library(){Check(FT_Init_FreeType(&value)==0,"FreeType initialization failed");}
    ~Library(){FT_Done_FreeType(value);}
};
struct Face {
    FT_Face value{};
    Face(FT_Library library,const std::vector<unsigned char>& bytes){
        Check(FT_New_Memory_Face(library,bytes.data(),static_cast<FT_Long>(bytes.size()),0,&value)==0,"font face creation failed");
    }
    ~Face(){FT_Done_Face(value);}
};
// Original Image::setHorzScaling at CEGUIBase+0xbe0f0 adds .5 then
// truncates, including negative bearings. floor(x+.5) changes seven of the
// first 95 kai.ttf glyph extents at size 20 and is not the original policy.
int SourcePixel(float value){return static_cast<int>(value+.5f);}
}

int main(int argc,char** argv)try{
    Check(argc==4,"usage: pal4-rmlui-font-metrics FONT SIZE NEW_OUTPUT_XML");
    const auto output=std::filesystem::u8path(argv[3]);
    Check(!std::filesystem::exists(output),"output already exists");
    std::size_t end{};const int size=std::stoi(argv[2],&end);
    Check(end==std::string(argv[2]).size()&&size>0&&size<128,"invalid source font size");
    std::ifstream input(std::filesystem::u8path(argv[1]),std::ios::binary);
    Check(bool(input),"font input open failed");
    const auto length=std::filesystem::file_size(std::filesystem::u8path(argv[1]));
    Check(length>0&&length<=64*1024*1024,"font input size out of range");
    std::vector<unsigned char> bytes(static_cast<std::size_t>(length));
    input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    Check(bool(input),"font input read failed");
    Library library;Face face(library.value,bytes);
    int major{},minor{},patch{};FT_Library_Version(library.value,&major,&minor,&patch);
    Check(major==2&&minor==3&&patch==1,"unexpected source metrics FreeType version");
    Check(FT_Set_Pixel_Sizes(face.value,0,static_cast<FT_UInt>(size))==0&&face.value->units_per_EM,"font size setup failed");
    std::ofstream out(output,std::ios::binary);
    Check(bool(out),"metrics output open failed");
    out<<std::setprecision(std::numeric_limits<float>::max_digits10);
    const float baseline=float(face.value->ascender)/float(face.value->units_per_EM)*float(face.value->size->metrics.y_ppem);
    const float spacing=float(face.value->height)/float(face.value->units_per_EM)*float(face.value->size->metrics.y_ppem);
    out<<"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<SourceFontMetrics Version=\"1\" FreeType=\"2.3.1\" Size=\""<<size<<"\" LineSpacing=\""<<spacing<<"\" Baseline=\""<<baseline<<"\">\n";
    FT_UInt index{};auto code=FT_Get_First_Char(face.value,&index);unsigned count{};
    while(index){
        const auto error=FT_Load_Char(face.value,code,FT_LOAD_RENDER);
        // The original glyph loader logs and skips failed glyphs. Keep the
        // absence and error explicit instead of fabricating fallback metrics.
        if(error){out<<" <UnavailableGlyph Codepoint=\""<<code<<"\" Error=\""<<error<<"\"/>\n";code=FT_Get_Next_Char(face.value,code,&index);continue;}
        const auto glyph=face.value->glyph;
        const auto bearing=SourcePixel(float(glyph->metrics.horiBearingX>>6));
        out<<" <Glyph Codepoint=\""<<code<<"\" Advance=\""<<(glyph->advance.x>>6)
           <<"\" Right=\""<<(static_cast<int>(glyph->bitmap.width)+2+bearing)<<"\"/>\n";
        ++count;code=FT_Get_Next_Char(face.value,code,&index);
    }
    out<<"</SourceFontMetrics>\n";out.close();Check(bool(out),"metrics output write failed");
    std::cout<<"Exported "<<count<<" source glyph metrics at size "<<size<<"\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
