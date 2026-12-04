#include "core/saves/game_data_save.h"
#include "core/saves/game_data_save_fields.h"
#include "core/session/game_data_bitset_codec.h"
#include <algorithm>
#include <bit>
#include <set>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::array<std::string_view,3> names{"ElapsedTime","MVar","MovieFlag"};
constexpr std::string_view marker="GA_SERIALIZE_FLAG";
void Require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
}
GameDataSaveState ReadGameDataSaveSection(pal4::NativeGameSaveArchiveReader& input) {
    Require(input.ReadMarker()==marker,"GameData save marker is missing or invalid");
    std::int32_t count{};
    Require(input.ReadBytes(std::as_writable_bytes(std::span(&count,1))),"GameData native record count is truncated");
    // Original records are a temporary set, never transferred to gameplay.
    // Negative signed counts consume no elements, just as 5C345A does.
    std::set<std::uint32_t> discarded;
    for(std::int32_t i=0;i<count;++i) {
        std::uint32_t value{};
        Require(input.ReadBytes(std::as_writable_bytes(std::span(&value,1))),"GameData native record is truncated");
        discarded.insert(value);
    }
    pal4::BinaryXmlConfig xml;
    Require(input.ReadConfig(xml),"GameData save XML is invalid or truncated");
    Require(xml.MajorVersion()==1 && xml.MinorVersion()==1 && xml.Root().name=="gameData",
            "GameData save XML version or root is invalid");
    GameDataSaveState state;
    const std::array scalars{&state.elapsed_time,&state.mvar,&state.movie_flags};
    const auto read=[&](std::string_view key,std::uint32_t fallback){
        const auto* attribute=xml.Root().FindAttribute(key);
        return attribute?attribute->ToInt(fallback):fallback;
    };
    for(unsigned i=0;i<names.size();++i)*scalars[i]=read(names[i],0);
    pal4::detail::ReadGameDataEntries(read,
        [&](unsigned i,std::uint32_t value){state.entries[i]=value;});
    const auto* attribute=xml.Root().FindAttribute("TUTORIAL");
    const auto* text=attribute?std::get_if<std::string>(&attribute->value):nullptr;
    state.tutorial_words=pal4::GameDataBitsetCodec::FromString(text?*text:std::string_view{});
    return state;
}
void WriteGameDataSaveSection(pal4::NativeGameSaveArchiveBuffer& output,const GameDataSaveState& state) {
    Require(output.WriteMarker(marker),"GameData save marker write failed");
    constexpr std::uint32_t count=0;
    Require(output.WriteBytes(std::as_bytes(std::span(&count,1))),"GameData native record write failed");
    pal4::BinaryXmlNode root;root.name="gameData";
    const std::array scalars{state.elapsed_time,state.mvar,state.movie_flags};
    const auto write=[&](std::string_view key,std::uint32_t value){
        root.attributes.push_back({std::string(key),1u,std::bit_cast<std::int32_t>(value)});
    };
    for(unsigned i=0;i<names.size();++i)write(names[i],scalars[i]);
    pal4::detail::WriteGameDataEntries(
        [&](unsigned i){return state.entries[i];},write);
    std::string tutorial; (void)pal4::GameDataBitsetCodec::ToString(state.tutorial_words,tutorial);
    root.attributes.push_back({"TUTORIAL",3u,std::move(tutorial)});
    // Native XML owns a lexicographically ordered attribute tree.
    std::sort(root.attributes.begin(),root.attributes.end(),[](const auto& a,const auto& b){return a.name<b.name;});
    Require(output.WriteConfig(root),"GameData save XML write failed");
}
} // namespace pal4::portable
