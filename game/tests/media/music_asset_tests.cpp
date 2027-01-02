#include "media/audio/music_asset.h"
#include "media/audio/sound_asset.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "tests/support/package_fixture.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using namespace pal4::portable;
using pal4::test::package::Fixture;
void Check(bool valid,const std::string& reason){if(!valid)throw std::runtime_error(reason);}
template<class F> void Reject(F action) {
    try{action();}catch(const std::exception&){return;}
    throw std::runtime_error("invalid music source accepted");
}
void Write(const fs::path& path,const std::string& bytes) {
    std::ofstream out(path,std::ios::binary);
    out<<bytes;
    out.close();
    Check(bool(out),"cannot write test fixture");
}
struct FixtureRoot {
    fs::path root=fs::temp_directory_path()/("pal4-music-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    FixtureRoot(){
        Check(fs::create_directory(root),"cannot create private test directory");
        fs::create_directory(root/"Music");
        fs::create_directory(root/"PALSound");
    }
    ~FixtureRoot(){std::error_code error;fs::remove_all(root,error);}
};
void Synthetic(){
    Check(lzo_init()==LZO_E_OK,"LZO init");
    FixtureRoot files;
    const auto& root=files.root;
    const auto outer=root/"mUsIc.CPK";
    Write(root/"Music"/"P23.SMP",Fixture(1,false,false,"loose"));
    Write(root/"Music"/"p04.smp",Fixture(1,false,false,"other","p04.mp3"));
    Write(root/"PALSound"/"s.wav","sfx");
    MusicLibrary library;
    const auto read=[&](std::string_view name){
        auto bytes=library.Read(root,name);
        return std::string(bytes.begin(),bytes.end());
    };
    Check(!library.ReadPacked(root,"p23.mp3") && read("p23.mp3")=="loose","loose SMP");
    Check(ReadOriginalSound(root,"gamedata\\PALSound\\s.wav")==std::vector<std::uint8_t>({'s','f','x'}),
          "loose PALSound");
    Write(outer,Fixture(1,false,false,Fixture(2,true),"p23.smp"));
    Write(root/"PALSound.cpk",Fixture(1,false,false,"packed","s.wav"));
    auto sound=OpenOriginalSoundArchive(root);
    Check(sound && sound("gamedata\\PALSound\\s.wav")==std::vector<std::uint8_t>({'p','a','c','k','e','d'}),
          "independent PALSound archive");
    Check(read("p23.mp3")=="ID3test!" && read("P23.MP3")=="ID3test!","nested compressed SMP");
    Check(read("p04.mp3")=="other","missing packed member must use loose SMP");
    Check(read("p23.mp3")=="ID3test!","cache lost packed source");
    Reject([&]{read("../p23.mp3");});
    Reject([&]{read("p23.smp");});
    Reject([&]{read("missing.mp3");});

    // A truncated inner member must not consume the outer filename bytes.
    auto inner=Fixture();
    inner.resize(128+0x100000+7);
    std::istringstream input(Fixture(1,false,false,inner,"p23.smp"));
    PackageReader package(input);
    PackageReader embedded(package,"p23.smp");
    Reject([&]{embedded.Read("p23.mp3");});
    Reject([&]{PackageReader missing(package,"p04.smp");});
    std::istringstream unsupported(Fixture(3,false,false,inner,"p23.smp"));
    PackageReader encoded(unsupported);
    Reject([&]{PackageReader bad(encoded,"p23.smp");});

    // Explicitly present corrupt data is not an excuse to play a stale loose copy.
    const auto corrupt=root/"corrupt";
    fs::create_directories(corrupt/"Music");
    Write(corrupt/"Music"/"p23.smp",Fixture());
    Write(corrupt/"Music.cpk",Fixture(1,false,false,"invalid","p23.smp"));
    Reject([&]{library.Read(corrupt,"p23.mp3");});
    std::cout<<"Music archive, loose fallback, PALSound independence and nested bounds passed\n";
}
void Installed(const fs::path& data,const fs::path& loose) {
    std::ifstream input(ResolveOriginalPath(data/"Music.cpk"),std::ios::binary);
    PackageReader packed(input);
    auto sound=OpenOriginalSoundArchive(data,false);
    Check(bool(sound),"missing PALSound.cpk");
    Check(!sound("gamedata\\PALSound\\WA05.wav").empty(),"missing WA05.wav");
    MusicLibrary library;
    const auto files=packed.ListFiles();
    Check(!files.empty() && packed.Find("p01-1.smp").has_value(),"missing title package");
    std::uint64_t total{};
    for(const auto& name:files){
        auto member=fs::path(name);
        Check(member.filename()==member && member.has_extension(),"invalid SMP leaf: "+name);
        member.replace_extension(".mp3");
        try {
            auto bytes=library.ReadPacked(data,member.string());
            Check(bytes && !bytes->empty(),"empty or missing packed track");
            if(!loose.empty()){
                std::ifstream original(ResolveOriginalPath(loose/"Music"/name),std::ios::binary);
                PackageReader smp(original);
                Check(smp.Read(member.string())==*bytes,"different decoded MP3 bytes");
            }
            total+=bytes->size();
        }catch(const std::exception& error){
            throw std::runtime_error(name+": "+error.what());
        }
    }
    std::cout<<"Music.cpk tracks="<<files.size()<<" decoded_bytes="<<total
             <<" loose_match="<<(loose.empty()?"not checked":"all")<<" PALSound=WA05.wav\n";
}
}
int main(int argc,char** argv)try{
    Check(argc<=3,"usage: pal4_music_asset_contract [packed-gamedata [loose-gamedata]]");
    Synthetic();
    if(argc>=2)Installed(argv[1],argc>=3?fs::path(argv[2]):fs::path{});
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
