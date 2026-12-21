#pragma once
#include "core/scene/scene.h"
#include "core/scene/scene_dff_source.h"
#include <algorithm>
#include <array>
#include <span>
#include <string_view>

namespace pal4::vulkan {
enum class ShellFaces : std::uint8_t { layer, exterior, both };

// Original stream ordinals, NOT draw indices. Exposed openings need both
// faces; openings covered by the surrounding geometry keep single-sided depth.
inline std::vector<ShellFaces> EnvironmentShellFaces(const portable::Scene& scene,
                                                    const std::vector<bool>& alpha) {
    if(!scene.dff_source || scene.dff_source->draws.size()!=scene.draws.size() ||
       alpha.size()!=scene.draws.size())return {};
    const auto& source=*scene.dff_source;
    struct Range {unsigned first,last;};
    struct Rule {
        std::string_view texture;
        std::array<unsigned,4> triangles;
        std::span<const Range> atomics;
        ShellFaces faces{ShellFaces::exterior};
    };
    static constexpr Range stump[]={{1092,1092}}, rocks[]={{2263,2264}};
    // Shared placements in day/night clumps use the exposed side if it was
    // visible in either variant. Don't key a geometry decision on illumination.
    static constexpr Range roots[]={{9,9},{15,15},{21,21},{33,33},{39,39},{47,47},{63,63},{75,75},{79,79}};
    static constexpr Range openRoots[]={{5,5},{27,27},{43,43},{51,51},{55,55},{59,59},{69,69}};
    static constexpr Range peakRoots[]={{39,39},{41,41}};
    static constexpr Range villageBeams[]={{1061,1061},{1066,1066},{1071,1071},{1076,1076}};
    static constexpr Range garden[]={{3085,3088},{3116,3116}};
    static constexpr Range valley[]={{276,277},{324,327},{330,335}}, ribs[]={{341,341}};
    static constexpr Range openValley[]={{328,329},{336,336}}, openRibs[]={{337,340},{342,343}};
    static constexpr Range flower[]={{2032,2082}};
    static constexpr Range caps[]={
        {57,57},{154,154},{239,239},{266,266},{293,293},{320,320},{347,347},{430,430},
        {483,483},{510,510},{635,635},{704,704},{731,731},{758,758},{813,813},{840,840},
        {867,867},{894,894},{921,921},{948,948},{975,975},{1002,1002},{1029,1029},
        {1056,1056},{1083,1083},{1110,1110},{1137,1137},{1164,1164},{1387,1387},
        {1456,1457},{1490,1490},{1837,1842}};
    static constexpr Range cactus[]={
        {30,30},{36,38},{45,45},{54,54},{60,61},{186,186},{334,334},{1387,1403},
        {1405,1447},{1450,1452},{1454,1460}};
    static constexpr Range openCactus[]={{44,44},{1404,1404}};
    static constexpr Range timber[]={{335,335}};
    static constexpr Rule top[]={{"s01",{48},stump}}, bottom[]={{"st",{26},rocks}};
    static constexpr Rule lake[]={{"shui2",{210,218},roots},{"shui2",{210,218},openRoots,ShellFaces::both}};
    static constexpr Rule peak[]={{"shui1",{66},peakRoots,ShellFaces::both}};
    static constexpr Rule village[]={{"fb",{10},villageBeams,ShellFaces::both}};
    static constexpr Rule mansion[]={{"st",{16,24,52},garden}};
    static constexpr Rule desert[]={{"04",{17,76,79,108},valley},{"minju",{338},ribs},
        {"04",{17,108,507},openValley,ShellFaces::both},{"minju",{338},openRibs,ShellFaces::both}};
    static constexpr Rule grove[]={{"shan02",{20,24,52},flower},{"di14",{16},flower}};
    static constexpr Rule city[]={{"07",{16},caps}};
    static constexpr Rule town[]={{"xrz",{10,23,43,86},cactus},{"07",{10},timber},
        {"xrz",{23},openCactus,ShellFaces::both}};
    struct Layer {std::string_view path;std::span<const Rule> rules;};
    static constexpr Layer layers[]={
        {R"(gamedata\palworld\m02\1\1_clip.dff)",top},
        {R"(gamedata\palworld\m02\3\3_clip.dff)",bottom},
        {R"(gamedata\palworld\m03\1\1_clip.dff)",lake},
        {R"(gamedata\palworld\m03\1y\1y_clip.dff)",lake},
        {R"(gamedata\palworld\m04\1\1_clip.dff)",mansion},
        {R"(gamedata\palworld\m11\1\1_clip.dff)",desert},
        {R"(gamedata\palworld\m12\1\1_clip.dff)",grove},
        {R"(gamedata\palworld\q01\q01\q01_clip.dff)",peak},
        {R"(gamedata\palworld\q01\q01y\q01y_clip.dff)",peak},
        {R"(gamedata\palworld\q02\q02\q02_clip.dff)",village},
        {R"(gamedata\palworld\q03\q03s\q03s_clip.dff)",city},
        {R"(gamedata\palworld\q03\q03x\q03x_clip.dff)",mansion},
        {R"(gamedata\palworld\q05\q05\q05_clip.dff)",town},
        {R"(gamedata\palworld\q05\q05p\q05p_clip.dff)",town}};
    const auto layer=std::ranges::find_if(layers,[&](const Layer& item){
        return std::ranges::equal(source.original_member,item.path,[](char a,char b){
            return (a>='A' && a<='Z'?a-'A'+'a':a)==b;
        });
    });
    if(layer==std::end(layers))return {};
    // Resolve once at load; drawing only reads the flag, including on Switch.
    std::vector<ShellFaces> result(scene.draws.size());
    for(const auto& rule:layer->rules){
        const auto texture=std::ranges::find(source.textures,rule.texture,&portable::SceneDffTexture::name);
        if(texture==source.textures.end())continue;
        for(std::size_t i=0;i<scene.draws.size();++i){
            const auto& draw=scene.draws[i];
            if(alpha[i] || draw.diffuse!=int(texture->texture) || !draw.count ||
               std::ranges::none_of(rule.triangles,[&](unsigned n){return draw.count==3*n;}))continue;
            const auto id=source.draws[i].atomic;
            if(std::ranges::any_of(rule.atomics,[&](Range r){return id>=r.first && id<=r.last;}))
                result[i]=rule.faces;
        }
    }
    return result;
}
}
