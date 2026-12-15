#include "core/resources/native_game_database.h"
#include "core/saves/native_game_save_summary.h"
#include "core/scene/native_scene_gob_catalog.h"
#include <bit>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace {
std::optional<std::uint32_t> Attribute(const pal4::BinaryXmlNode& node,std::string_view name){
    if(const auto* value=node.FindAttribute(name))return value->ToInt(0xffffffffu);
    for(const auto& child:node.children)if(const auto value=Attribute(child,name))return value;
    return {};
}
}
// Read-only fixture discovery. Never constructs a scene or modifies a save.
int main(int argc,char** argv)try{
    if(argc!=2)throw std::invalid_argument("usage: pal4-minimap-hover-sources GAME_ROOT");
    const auto root=std::filesystem::absolute(argv[1]);pal4::NativeGameDatabase database;
    if(!database.Load(root))throw std::runtime_error(std::string(database.LastError()));
    const auto& scenes=database.Tables().at("Scene");pal4::NativeGameSaveSummaryReader saves;
    for(int slot=0;slot<100;++slot){
        if(!std::filesystem::exists(root/"save"/(std::to_string(slot)+".dat")))continue;
        const auto summary=saves.ReadSlot(root,slot);if(!summary)throw std::runtime_error(saves.LastError());
        for(const auto& row:scenes.rows){
            if(std::get<std::uint32_t>(row[0])!=summary->header.arena_record_id)continue;
            const auto& world=std::get<std::string>(row[1]);const auto& scene=std::get<std::string>(row[2]);
            pal4::NativeSceneGobCatalog objects;
            if(!objects.Load(root,world,scene)){if(objects.SceneMemberMissing())break;throw std::runtime_error(objects.LastError());}
            std::cout<<"slot="<<slot<<" world="<<world<<" scene="<<scene<<" story="<<summary->header.game_global;
            unsigned members{};for(const auto enabled:summary->header.player_models)members+=enabled!=0u;
            std::cout<<" members="<<members<<" membership=";
            for(const auto enabled:summary->header.player_models)std::cout<<(enabled?1:0);
            unsigned hints{};
            for(const auto& object:objects.Records()){
                const auto hint=Attribute(object.config.Root(),"PAL4-GameObject-object-hint");
                const auto marker=Attribute(object.config.Root(),"PAL4-GameObject-object-marker");
                if(hint&&std::bit_cast<std::int32_t>(*hint)>=0){++hints;std::cout<<" object="<<object.name<<" type="<<object.type<<" hint="<<*hint<<" marker="<<marker.value_or(0u)<<" active="<<object.flags[0];}
            }
            std::cout<<" hint_objects="<<hints<<'\n';break;
        }
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
