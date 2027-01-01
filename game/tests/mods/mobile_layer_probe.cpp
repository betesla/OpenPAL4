// Headless S4 transfer probe. No database, platform UI or installed game paths.
#include "mods.h"
#include "core/saves/game_data_save.h"
#include "core/saves/layer_bindings.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>

namespace {
namespace fs=std::filesystem;
using namespace pal4::mods;
using namespace pal4::portable;
using Bytes=std::vector<std::byte>;

void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
Bytes read(const fs::path& path) {
    const auto size=fs::file_size(path);
    require(size && size<=kMaxLayerArchive,"archive size");
    Bytes data(static_cast<std::size_t>(size));
    std::ifstream stream(path,std::ios::binary);
    require(bool(stream.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size))),"read");
    return data;
}
std::string_view text(std::span<const std::byte> data) {
    if (data.empty()) return {};
    return {reinterpret_cast<const char*>(data.data()),data.size()};
}
Json fingerprints(const SaveLayers& archive) {
    Json rows=Json::array();
    for (const auto& layer:archive.layers)
        rows.push_back({{"id",layer.package},{"key",layer.author},{"schema",layer.schema},
                        {"bytes",layer.payload.size()},{"sha256",sha256(text(layer.payload))}});
    return rows;
}

Json probe(const fs::path& directory) {
    const auto root=fs::canonical(directory);
    const auto profile=root/"mobile";
    const auto input=root/"22.dat",output=root/"receipts"/"23.dat";
    require(!fs::exists(output) && fs::canonical(output.parent_path())==output.parent_path() &&
            !fs::is_symlink(output),"refusing existing or unsafe branch");
    auto files=std::make_shared<const Library>(discover(profile/"library",read_json(profile/"trust.json")));
    Runtime vm(make_guest);
    const auto status=vm.activate(files,read_json(profile/"profile.json"),"mobile-load",read_json(profile/"profile.lock"));
    const auto& lock=status.at("lock");
    require(files->size()==2 && lock.at("base")=="pal4.base" && lock.at("packages").size()==2 &&
            lock.at("packages").contains("demo.wardrobe"),"unexpected mobile package set");
    const auto signedOutfit=vm.signed_text("actor/outfit");
    require(signedOutfit.at("handle").at("source")=="demo.wardrobe","missing outfit");
    const auto signer=signedOutfit.at("author").get<std::string>();
    const auto outfit=parse_json(signedOutfit.at("text").get<std::string>(),"actor/outfit");
    const LayerRegistry registry{{"demo.wardrobe",{signer,1,[](std::string_view b){return b.empty();},{}}}};
    const auto before=read(input);
    const auto archive=DecodeLayerArchive(before);
    require(archive.layered,"not layered");
    pal4::NativeGameSaveArchiveReader reader;
    pal4::GameSaveHeader header;
    require(reader.OpenFile(input) && reader.Layers()==archive.state,"native load");
    const auto marker=reader.ReadMarker();
    require(marker && reader.ReadHeader(header),"legacy prefix");
    const auto game=ReadGameDataSaveSection(reader);
    require(reader.Remaining()>0 && reader.Position()<archive.base.size(),"missing legacy sections");
    const auto tail=archive.base.subspan(static_cast<std::size_t>(reader.Position()));
    const auto mounted=MountLayers(reader.Layers(),"pal4.base",registry);
    require(mounted.active.size()==1 && mounted.active.contains("demo.wardrobe") &&
            !mounted.suspended.empty() && mounted.needs_branch,"missing suspended layers");
    const auto& outfitLayer=mounted.active.at("demo.wardrobe");
    require(parse_json(text(outfitLayer.payload),"outfit")==outfit &&
            outfit.at("role")==1001 && outfit.at("appearance")=="demo.wardrobe/traveller","appearance mismatch");

    auto next=AdvanceSaveLayers(reader.Layers(),sha256("ndk-branch:"+archive.state.snapshot));
    next.lock=status.at("lockSha256").get<std::string>();
    PutLayer(next,registry,outfitLayer);
    auto advanced=game;
    require(advanced.elapsed_time<UINT32_MAX,"clock overflow");
    ++advanced.elapsed_time;
    pal4::NativeGameSaveArchiveBuffer legacy;
    require(legacy.WritePrefix(*marker,header),"legacy header write");
    WriteGameDataSaveSection(legacy,advanced);
    require(legacy.WriteBytes(tail),"legacy tail write");
    const auto encoded=EncodeLayerArchive(next,legacy.Bytes(),archive.preview,archive.runtime);
    {
        std::ofstream out(output,std::ios::binary);
        out.write(reinterpret_cast<const char*>(encoded.data()),static_cast<std::streamsize>(encoded.size()));
        out.close();
        require(bool(out),"branch write");
    }
    const auto after=read(output);
    const auto reopened=DecodeLayerArchive(after);
    require(reopened.state==next && reopened.state.layers==archive.state.layers &&
            reopened.state.parent==archive.state.snapshot && reopened.state.lineage==archive.state.lineage &&
            text(reopened.preview)==text(archive.preview) && text(reopened.runtime)==text(archive.runtime),
            "branch metadata or suspended payload changed");
    pal4::NativeGameSaveArchiveReader round;
    pal4::GameSaveHeader restored;
    require(round.OpenFile(output) && round.ReadMarker()==marker && round.ReadHeader(restored) &&
            std::memcmp(&header,&restored,sizeof(header))==0 && ReadGameDataSaveSection(round)==advanced &&
            text(reopened.base.subspan(static_cast<std::size_t>(round.Position())))==text(tail),"base mismatch");
    const auto again=MountLayers(round.Layers(),"pal4.base",registry);
    require(mounted.active==again.active && mounted.suspended==again.suspended && before==read(input),"remount");
    return {{"ok",true},{"scope","headless-save"},{"input",sha256(text(before))},{"output",sha256(text(after))},
            {"baseBefore",sha256(text(archive.base))},{"baseAfter",sha256(text(reopened.base))},
            {"unchangedTail",sha256(text(tail))},{"legacyVersion",header.version},{"gameKey",header.game_key},
            {"mvar",game.mvar},{"elapsed",game.elapsed_time},{"advanced",advanced.elapsed_time},
            {"appearance",outfit},{"lock",next.lock},{"suspended",mounted.suspended},
            {"before",fingerprints(archive.state)},{"after",fingerprints(reopened.state)}};
}
}

int main(int argc,char** argv) try {
    require(argc==2,"expected isolated fixture directory");
    std::cout<<probe(argv[1]).dump()<<std::endl;
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"mobile layer probe: "<<e.what()<<'\n';
    return 1;
}
