#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "core/scene/scene_data.h"
#include "core/scene/scene_obstacle_config.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;

namespace {
void Check(bool condition, const char* reason) {
    if (!condition) throw std::logic_error(reason);
}
const BinaryXmlNode& Child(const BinaryXmlNode& node, std::string_view name) {
    for (const auto& child : node.children)
        if (child.name == name) return child;
    throw std::logic_error("missing original Obstacle configuration child");
}
const BinaryXmlAttribute& Field(const BinaryXmlNode& node, std::string_view name) {
    const auto* field = node.FindAttribute(name);
    if (!field) throw std::logic_error("missing original Obstacle configuration field");
    return *field;
}
}

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "usage: pal4_scene_obstacle_original_contract GAME_ROOT");
        std::ifstream stream(ResolveOriginalPath(std::filesystem::path(argv[1]) / "gamedata" / "scenedata.cpk"),
                             std::ios::binary);
        Check(bool(stream), "cannot open original scene package");
        PackageReader package(stream);
        const auto bytes = package.Read("M14\\1\\GameObjs.gob");
        const std::string data(bytes.begin(),bytes.end());
        std::istringstream gob_data(data,std::ios::binary);
        const auto objects = ReadSceneGobs(gob_data);
        constexpr std::array<unsigned,6> task_types{16,19,0,0,19,6};
        unsigned count = 0;
        bool first = false;
        for (const auto& object : objects) {
            if (object.type != 10) continue;
            ++count;
            first |= object.name == "lava01";
            Check(object.name.starts_with("lava") && object.model == "E" && object.script.empty(),
                  "M14/1 Obstacle model and touch profile");
            const auto& config = Child(Child(object.config.Root(),"PAL4-GameObject-Parameters"),
                                       kObstacleConfigSection);
            const auto obstacle = ReadSceneObstacleConfig(config);
            Check(!obstacle.self_visible && obstacle.immediate_damage == 10.f &&
                  obstacle.launch_min == 0.f && obstacle.launch_max == 0.f,
                  "M14/1 hidden lava with immediate damage and inert launch timer");
            Check(Field(object.config.Root(),"PAL4-GameObject-object-store").ToInt(1) == 0,
                  "M14/1 lava has no per-object persistence");
            const auto& tasks = Child(config,"PAL4_GameObject-machine-tasks").children;
            Check(tasks.size() == task_types.size(),"M14/1 Obstacle owns six tasks");
            for (std::size_t index=0; index<tasks.size(); ++index)
                Check(Field(tasks[index],"PAL4_GOMTask_type").ToInt(99) == task_types[index],
                      "M14/1 authored obstacle task order");
            for (const auto index : {2u,3u})
                Check(Field(tasks[index],"PAL4_GOMTask_expt_time").ToFloat(0) == 2.f &&
                      std::get<std::string>(Field(tasks[index],"PAL4_GOMTask_move_effect_name").value) == "H_187",
                      "M14/1 lava movement uses original timed H_187 effect");
        }
        Check(first && count == 13,"original M14/1 Obstacle population");
        bool auto_lava = false;
        for(const auto& object:objects)
            if(object.name=="autoLava")auto_lava=object.type==5 && object.model=="JDumy";
        Check(auto_lava,"M14/1 trigger is the original JDumy Machine");
        const auto root=std::filesystem::path(argv[1])/"gamedata";
        std::ifstream object_stream(ResolveOriginalPath(root/"palobject.cpk"),std::ios::binary);
        Check(bool(object_stream),"cannot open original GOB model package");
        PackageReader actor_package(object_stream);
        Check(actor_package.Find("JDumy\\JDumy.dff").has_value() &&
              !actor_package.Find("JDumy\\JDumy.tab"),"original JDumy has geometry and no TAB");
        std::ifstream world_stream(ResolveOriginalPath(root/"PALWorld"/"m14.cpk"),std::ios::binary);
        Check(bool(world_stream),"cannot open original M14 world package");
        PackageReader world_package(world_stream);
        Check(world_package.Find("1\\E.tab").has_value() &&
              world_package.Find("1\\E.anm").has_value(),"lava E retains its authored TAB and animation");
        std::cout << "Original M14/1: 13 E-clump lava obstacles with damage and original task lists\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
