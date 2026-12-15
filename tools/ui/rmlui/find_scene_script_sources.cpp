#include "core/resources/native_game_database.h"
#include "core/resources/native_package_archive.h"
#include "core/characters/native_monster_info_reader.h"
#include <bit>
#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

// Read-only source discovery for natural UI triggers. Scene names come from
// the real database, never from guessed paths or synthetic save headers.
int main(int argc,char** argv) try {
    if(argc<4)throw std::invalid_argument("usage: pal4_scene_script_sources GAME_ROOT WORLD SCRIPT_ENTRY...");
    const auto root=std::filesystem::absolute(argv[1]);const std::string world=argv[2];
    if(world.empty()||world.find_first_of("/\\:")!=world.npos)throw std::invalid_argument("invalid world name");
    pal4::NativeGameDatabase database;
    if(!database.Load(root))throw std::runtime_error(std::string(database.LastError()));
    pal4::NativePackageArchive archive;
    const auto package=root/"gamedata/scenedata.cpk";
    if(!archive.Open(package.string().c_str()))throw std::runtime_error("scene data package unavailable");
    std::set<std::string> scenes,members;
    for(const auto& row:database.Tables().at("Scene").rows)
        if(std::get<std::string>(row[1])==world)scenes.insert(std::get<std::string>(row[2]));
    if(scenes.empty())throw std::runtime_error("world has no source Scene records");
    std::cout<<"{\"scope\":\"read-only decoded source scene script-name search\",\"world\":"<<std::quoted(world)<<",\"scenes\":[";
    bool first=true;
    for(const auto& scene:scenes){
        if(scene.empty()||scene.find_first_of("/\\:")!=scene.npos)throw std::runtime_error("invalid source scene name");
        if(!first)std::cout<<',';first=false;std::cout<<std::quoted(scene);
        const auto directory=world+"\\"+scene;
        for(const auto& file:archive.ListFiles(directory.c_str())){
            if(file.empty()||file.find_first_of("/\\:")!=file.npos)throw std::runtime_error("scene inventory did not return leaf names");
            members.insert(directory+"\\"+file);
        }
        // Keep the actual GOB/EVF consumers explicit even if a directory list
        // omits either member. Missing optional resources are reported below.
        for(const auto& file:{std::string("GameObjs.gob"),scene+".evf"}){
            const auto member=directory+"\\"+file;
            if(archive.Find(member.c_str())>=0)members.insert(member);
        }
    }
    // Save headers name the Scene record ID, not its area string. Publish the
    // source relationship so checkpoint selection never edits archive headers.
    std::cout<<"],\"scene_records\":[";first=true;
    for(const auto& row:database.Tables().at("Scene").rows){
        if(std::get<std::string>(row[1])!=world)continue;
        if(!first)std::cout<<',';first=false;
        std::cout<<"{\"id\":"<<std::get<std::uint32_t>(row[0])
                 <<",\"area\":"<<std::quoted(std::get<std::string>(row[2]))<<'}';
    }
    std::cout<<"],\"members\":[";first=true;std::size_t hits{};
    for(const auto& member:members){
        const auto bytes=archive.ReadLoadedMember(member.c_str());
        if(!bytes)throw std::runtime_error("listed scene member could not be read: "+member);
        if(!first)std::cout<<',';first=false;
        std::cout<<"{\"name\":"<<std::quoted(member)<<",\"decoded_bytes\":"<<bytes->size()<<",\"matches\":[";
        bool first_match=true;
        for(int i=3;i<argc;++i){
            const std::string_view entry=argv[i];if(entry.empty())throw std::invalid_argument("empty script name");
            auto cursor=bytes->begin();
            while((cursor=std::search(cursor,bytes->end(),entry.begin(),entry.end()))!=bytes->end()){
                if(!first_match)std::cout<<',';first_match=false;++hits;
                std::cout<<"{\"entry\":"<<std::quoted(std::string(entry))<<",\"offset\":"<<(cursor-bytes->begin())<<'}';
                ++cursor;
            }
        }
        std::cout<<"]";
        if(std::filesystem::path(member).extension()==".mst"){
            pal4::NativeMonsterInfoReader monsters;
            if(!monsters.Parse(*bytes))throw std::runtime_error(monsters.LastError());
            std::cout<<",\"monsters\":[";bool first_monster=true;
            for(const auto& monster:monsters.Records()){
                if(!first_monster)std::cout<<',';first_monster=false;
                std::cout<<"{\"name\":"<<std::quoted(monster.name)<<",\"resource\":"<<std::quoted(monster.resource)<<",\"position\":[";
                for(unsigned i=0;i<3;++i){if(i)std::cout<<',';std::cout<<std::bit_cast<float>(monster.position_bits[i]);}
                std::cout<<"],\"fields\":[";for(unsigned i=0;i<monster.fields.size();++i){if(i)std::cout<<',';std::cout<<monster.fields[i];}
                std::cout<<"],\"behavior_entries\":[";bool first_entry=true;
                std::function<void(const pal4::BinaryXmlNode&,std::string)> visit;
                visit=[&](const auto& node,std::string path){
                    path+="/"+node.name;
                    for(const auto& attribute:node.attributes)if(const auto* value=std::get_if<std::string>(&attribute.value))
                        for(int i=3;i<argc;++i)if(value->find(argv[i])!=value->npos){
                            if(!first_entry)std::cout<<',';first_entry=false;
                            std::cout<<"{\"node\":"<<std::quoted(path)<<",\"attribute\":"<<std::quoted(attribute.name)<<",\"value\":"<<std::quoted(*value)<<'}';
                        }
                    for(const auto& child:node.children)visit(child,path);
                };
                visit(monster.behavior.Root(),"/behavior");
                visit(monster.buffer_cache.Root(),"/buffer_cache");std::cout<<"]}";
            }
            std::cout<<"]";
        }
        std::cout<<'}';
    }
    if(members.empty())throw std::runtime_error("source world has no readable scene members");
    std::cout<<"],\"match_count\":"<<hits<<",\"natural_story_entry_verified\":false,\"all_ui_migrated\":false}\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
