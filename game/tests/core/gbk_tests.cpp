#include "core/base/gbk.h"
#include "core/resources/game_path.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
using pal4::portable::DecodeGbk;
using pal4::portable::EncodeGbk;
namespace {
void Check(bool value){if(!value)throw std::runtime_error("CP936 contract failed");}
void Reject(std::string_view value){bool failed=false;try{(void)DecodeGbk(value);}catch(const std::exception&){failed=true;}Check(failed);}
void RejectUtf8(std::string_view value){bool failed=false;try{(void)EncodeGbk(value);}catch(const std::exception&){failed=true;}Check(failed);}
}
int main(int argc,char** argv){try {
    if(argc==3){std::ifstream in(argv[1],std::ios::binary);std::string text{std::istreambuf_iterator<char>(in),{}};std::ofstream out(argv[2],std::ios::binary);const auto decoded=DecodeGbk(text);out.write(decoded.data(),static_cast<std::streamsize>(decoded.size()));Check(bool(in) && bool(out));return 0;}
    Check(DecodeGbk("")=="" && DecodeGbk("Q01_N01_init")=="Q01_N01_init");
    Check(DecodeGbk("\xd4\xc6\xcc\xec\xba\xd3")=="\xe4\xba\x91\xe5\xa4\xa9\xe6\xb2\xb3");
    Check(DecodeGbk("\x80")=="\xe2\x82\xac");Check(DecodeGbk(std::string("A\0B",3))==std::string("A\0B",3));
    Check(EncodeGbk("\xe4\xba\x91\xe5\xa4\xa9\xe6\xb2\xb3")=="\xd4\xc6\xcc\xec\xba\xd3");
    Check(EncodeGbk("\xe2\x82\xac")=="\x80" && EncodeGbk(std::string("A\0B",3))==std::string("A\0B",3));
    const std::string original="qizi\xa3\xad" "buguatan.dds";
    Check(pal4::portable::NormalizeOriginalArenaMember(original)==original);
    Check(pal4::portable::NormalizeOriginalArenaMember("scene/file.dds")=="scene\\file.dds");
    Check(pal4::portable::NormalizeOriginalArenaMember("103/103_2 (ss).png")=="103\\103_2 (ss).png");
    for(const auto path:{"../file.dds","scene/../file.dds","/absolute.dds","scene//file.dds","bad\xff.dds"}){
        bool rejected=false;try{(void)pal4::portable::NormalizeOriginalArenaMember(path);}catch(const std::exception&){rejected=true;}Check(rejected);
    }
    Check(pal4::portable::NormalizeOriginalTextureName("Map #36")=="Map #36");
    for(const auto path:{"../Map #36","/Map #36","C:Map #36","x/Map #36","x\\Map #36","Map #36\n"}){
        bool rejected=false;try{(void)pal4::portable::NormalizeOriginalTextureName(path);}catch(const std::exception&){rejected=true;}Check(rejected);
    }
    {bool rejected=false;try{(void)pal4::portable::NormalizeOriginalArenaMember("Map #36.dds");}catch(const std::exception&){rejected=true;}Check(rejected);}
    RejectUtf8("\xc0\x80");RejectUtf8("\xed\xa0\x80");RejectUtf8("\xf0\x9f\x98\x80");RejectUtf8("\xe4\xba");
    Reject("\x81");Reject("\xff");Reject("\x81\x7f");Reject("\x81\x30");Reject("\xfe\xfe");
    std::cout<<"CP936 ASCII, Chinese, euro, embedded NUL, malformed and unmapped sequences passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
