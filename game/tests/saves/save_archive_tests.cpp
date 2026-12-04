#include "core/saves/native_game_save_archive_buffer.h"
#include "core/saves/native_game_save_summary.h"
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
namespace fs=std::filesystem;
using namespace pal4;
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
void Write(const fs::path& path,std::span<const std::byte> bytes){std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));Check(bool(f),"fixture write failed");}
std::vector<std::uint8_t> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);Check(bool(f),"raw source open failed");return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
std::uint32_t Word(const std::vector<std::uint8_t>& bytes,std::size_t offset){Check(offset+4<=bytes.size(),"raw word outside file");return std::uint32_t(bytes[offset])|(std::uint32_t(bytes[offset+1])<<8)|(std::uint32_t(bytes[offset+2])<<16)|(std::uint32_t(bytes[offset+3])<<24);}
int main(int argc,char** argv){try{
    static_assert(std::endian::native==std::endian::little);
    Check(argc==2||argc==3,"usage: save-archive-tests FIXTURE_DIRECTORY [ORIGINAL_GAME_ROOT]");
    const auto fixture=fs::absolute(argv[1]);fs::create_directories(fixture/"save");
    if(argc==3)Check(fs::weakly_canonical(fixture)!=fs::weakly_canonical(argv[2]),"fixtures must be isolated from original game root");
    NativeGameSaveArchiveBuffer buffer;GameSaveHeader header;header.game_key=907;header.game_global=10100;header.arena_record_id=225;
    Check(buffer.WritePrefix("TEST",header),"prefix write failed");
    Check(buffer.Bytes().size()==60&&std::memcmp(buffer.Bytes().data(),"\4\0\0\0TEST",8)==0,"prefix byte format changed");
    BinaryXmlNode first;first.name="First";first.attributes.push_back({"value",1u,std::int32_t{27}});
    BinaryXmlNode second;second.name="Second";second.attributes.push_back({"scene",3u,std::string("N01")});
    Check(buffer.WriteMarker("GA_SERIALIZE_FLAG")&&buffer.WriteConfig(first)&&buffer.WriteMarker(std::string(512,'L'))&&buffer.WriteConfig(second)&&buffer.WriteMarker(std::string_view("AB\0CD",5))&&buffer.WriteMarker(""),"section write failed");
    Write(fixture/"save/0.dat",buffer.Bytes());
    NativeGameSaveArchiveReader stream;GameSaveHeader loaded;
    Check(stream.OpenSlot(fixture,0)&&stream.ReadMarker()=="TEST"&&stream.ReadHeader(loaded)&&loaded.game_key==907&&stream.Position()==60,"prefix read/cursor changed");
    const auto prefix_end=stream.Position();BinaryXmlConfig xml;
    Check(!stream.ReadConfig(xml)&&stream.Position()==prefix_end&&stream.ReadMarker()=="GA_SERIALIZE_FLAG","rejected config did not rewind");
    Check(stream.ReadConfig(xml)&&xml.Root().name=="First"&&xml.Root().FindAttribute("value")->ToInt(0)==27,"first config parse failed");
    const auto section_end=stream.Position();
    try{(void)stream.ReadPrefix([](auto,auto&)->bool{throw std::logic_error("parser failure");});Check(false,"parser exception swallowed");}catch(const std::logic_error&){}
    Check(stream.Position()==section_end&&stream.ReadMarker()==std::string(512,'L'),"throwing parser moved cursor or long marker changed");
    Check(stream.ReadConfig(xml)&&xml.Root().name=="Second"&&stream.ReadMarker()=="AB"&&stream.ReadMarker()==""&&stream.Remaining()==0,"continuous/embedded NUL/empty marker consumption changed");
    std::uint32_t sentinel=0x11223344;const auto end=stream.Position();
    Check(!stream.ReadBytes(std::as_writable_bytes(std::span(&sentinel,1)))&&sentinel==0x11223344&&stream.Position()==end,"failed read changed destination/cursor");
    Check(!stream.OpenSlot(fixture,99999)&&!stream.IsOpen()&&stream.Position()==0&&stream.Remaining()==0,"missing reopen retained old file");
    auto invalid=buffer.Bytes();const std::int32_t negative=-1;std::memcpy(invalid.data(),&negative,4);Write(fixture/"save/1.dat",invalid);
    Check(stream.OpenSlot(fixture,1)&&!stream.ReadMarker()&&stream.Position()==0&&stream.LastError()=="invalid save marker length","negative length accepted or consumed");
    const std::int32_t too_long=static_cast<std::int32_t>(invalid.size());std::memcpy(invalid.data(),&too_long,4);Write(fixture/"save/1.dat",invalid);
    Check(stream.OpenSlot(fixture,1)&&!stream.ReadMarker()&&stream.Position()==0,"marker beyond file accepted");
    Check(buffer.WritePrefix("TEST",header),"short fixture prefix");Write(fixture/"save/2.dat",std::span(buffer.Bytes()).first(56));
    loaded.game_key=123;Check(stream.OpenSlot(fixture,2)&&stream.ReadMarker()=="TEST"&&!stream.ReadHeader(loaded)&&loaded.game_key==123&&stream.Position()==8,"truncated header changed caller state");
    NativeGameSaveSummaryReader summary;
    const auto quick=summary.ReadSlot(fixture,0);
    Check(quick&&quick->header.game_key==907&&!summary.ReadSlot(fixture,2),"quick summary accepted truncated header");
    unsigned original_slots{};
    if(argc==3){
        const fs::path original=argv[2];
        for(int slot=0;slot<100;++slot){
            const auto path=original/"save"/(std::to_string(slot)+".dat");if(!fs::exists(path)){Check(!summary.ReadSlot(original,slot),"missing original slot accepted");continue;}
            const auto bytes=Read(path);const auto length=Word(bytes,0);Check(length<bytes.size()&&4ull+length+sizeof(GameSaveHeader)<=bytes.size(),"original save prefix is truncated");
            const std::string raw_marker(reinterpret_cast<const char*>(bytes.data()+4),length);auto expected_marker=raw_marker;const auto nul=expected_marker.find('\0');if(nul!=std::string::npos)expected_marker.resize(nul);
            const auto result=summary.ReadSlot(original,slot);Check(result&&result->marker==expected_marker,"original marker differs from raw source");
            std::array<std::uint32_t,13> words{};std::memcpy(words.data(),&result->header,sizeof(result->header));for(std::size_t i=0;i<words.size();++i)Check(words[i]==Word(bytes,4+length+4*i),"original header word differs from raw source");
            Check(buffer.WritePrefix(raw_marker,result->header)&&buffer.Bytes().size()==4+length+52&&std::memcmp(buffer.Bytes().data(),bytes.data(),buffer.Bytes().size())==0,"original prefix did not reproduce byte-for-byte");
            Check(stream.OpenSlot(original,slot)&&stream.ReadMarker()==expected_marker&&stream.ReadHeader(loaded)&&stream.Position()==4+length+52,"original prefix cursor changed");
            ++original_slots;
        }
        Check(original_slots>0,"original corpus contains no readable slots");
    }
    std::ofstream receipt(fixture/"receipt.json");receipt<<"{\"status\":\"passed\",\"pointer_bits\":"<<sizeof(void*)*8<<",\"original_slots\":"<<original_slots<<",\"original_prefix_bytes_equal\":"<<(original_slots?"true":"false")<<",\"continuous_sections\":true,\"full_game_restore\":false}";
    std::cout<<"PASS save archive boundary pointer_bits="<<sizeof(void*)*8<<" original_slots="<<original_slots<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
