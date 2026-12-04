#include "core/saves/game_data_save.h"
#include "core/session/game_data_bitset_codec.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Fixtures {
    std::filesystem::path root=std::filesystem::temp_directory_path()/"pal4-game-data-save"/
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    Fixtures(){std::filesystem::create_directories(root/"save");}
    ~Fixtures(){std::error_code error;std::filesystem::remove_all(root,error);}
    void Write(const std::vector<std::byte>& bytes){
        std::ofstream out(root/"save/0.dat",std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        Check(bool(out),"write fixture");
    }
    GameDataSaveState Read(){NativeGameSaveArchiveReader input;Check(input.OpenSlot(root,0),"open fixture");return ReadGameDataSaveSection(input);}
};
void Originals(const std::filesystem::path& root){
    unsigned slots=0;
    for(int slot=0;slot<100;++slot){
        if(!std::filesystem::exists(root/"save"/(std::to_string(slot)+".dat")))continue;
        NativeGameSaveArchiveReader input;GameSaveHeader header;
        Check(input.OpenSlot(root,slot),"open original");const auto marker=input.ReadMarker();
        Check(marker && input.ReadHeader(header),"original prefix");
        const auto state=ReadGameDataSaveSection(input);
        const auto end=input.Position();
        Check(input.ReadMarker()=="IY_SERIALIZE_FLAG","GameData cursor reaches Inventory exactly");
        NativeGameSaveArchiveBuffer output;Check(output.WritePrefix(*marker,header),"prefix write");
        WriteGameDataSaveSection(output,state);
        std::vector<std::byte> original(static_cast<std::size_t>(end));
        std::ifstream file(root/"save"/(std::to_string(slot)+".dat"),std::ios::binary);
        file.read(reinterpret_cast<char*>(original.data()),static_cast<std::streamsize>(original.size()));
        Check(bool(file) && output.Bytes()==original,"decoded original GameData re-encodes byte-for-byte");++slots;
    }
    Check(slots>0,"original saves supplied");std::cout<<"original GameData semantic decode/re-encode byte-identical: "<<slots<<" slots\n";
}
}
int main(int argc,char** argv){try{
    Fixtures fixture;GameDataSaveState state;state.elapsed_time=0xf1234567u;state.mvar=10201;state.movie_flags=0x80000005u;
    for(unsigned i=0;i<state.entries.size();++i)state.entries[i]=0x87654321u+i;
    state.tutorial_words={1u,0x80000000u,0x01020304u,0x80000001u};
    NativeGameSaveArchiveBuffer output;WriteGameDataSaveSection(output,state);fixture.Write(output.Bytes());
    Check(fixture.Read()==state,"all scalar, 71 integer and 128 tutorial bit values round trip");
    // Minimal original XML: absent integer defaults, signed record counts,
    // duplicate records discarded, and tutorial bit orientation.
    for(const std::int32_t count:{-1,0,3}){
        NativeGameSaveArchiveBuffer minimal;Check(minimal.WriteMarker("GA_SERIALIZE_FLAG"),"marker");
        Check(minimal.WriteBytes(std::as_bytes(std::span(&count,1))),"count");
        for(int i=0;i<count;++i){const std::uint32_t duplicate=7;Check(minimal.WriteBytes(std::as_bytes(std::span(&duplicate,1))),"record");}
        BinaryXmlNode node;node.name="gameData";node.attributes.push_back({"TUTORIAL",3u,std::string("10")});
        Check(minimal.WriteConfig(node),"minimal XML");fixture.Write(minimal.Bytes());const auto loaded=fixture.Read();
        Check(loaded.elapsed_time==0 && loaded.movie_flags==0 && loaded.mvar==0 && loaded.tutorial_words[0]==2,"scalar defaults and tutorial orientation");
        for(unsigned i=0;i<71;++i)Check(loaded.entries[i]==(((i>=8 && i<21)||i==26)?1u:0u),"original permission defaults");
    }
    auto truncated=output.Bytes();truncated.resize(truncated.size()-1);fixture.Write(truncated);
    bool rejected=false;try{fixture.Read();}catch(const std::runtime_error&){rejected=true;}Check(rejected,"truncated XML fails");
    const auto words=GameDataBitsetCodec::FromString(std::string(127,'0')+"1BAD");
    Check(words[0]==1,"overlong tutorial uses first 128 characters");
    rejected=false;try{(void)GameDataBitsetCodec::FromString("1x");}catch(const std::invalid_argument&){rejected=true;}Check(rejected,"invalid tutorial character fails");
    for(const auto& xml: {std::pair{std::string("wrongRoot"),1u},std::pair{std::string("gameData"),0u}}){
        NativeGameSaveArchiveBuffer bad;Check(bad.WriteMarker("GA_SERIALIZE_FLAG"),"bad XML marker");
        const std::uint32_t count=0;Check(bad.WriteBytes(std::as_bytes(std::span(&count,1))),"bad XML count");
        BinaryXmlNode node;node.name=xml.first;const auto encoded=BinaryXmlConfig::Serialize(node,xml.second,1);
        Check(encoded && bad.WriteBytes(std::as_bytes(std::span(*encoded))),"bad XML payload");fixture.Write(bad.Bytes());
        rejected=false;try{fixture.Read();}catch(const std::runtime_error&){rejected=true;}Check(rejected,"wrong root/version fails");
    }
    if(argc>1)Originals(argv[1]);
    std::cout<<"GameData values, defaults, signed records, tutorial bits and malformed sections passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
