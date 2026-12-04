#include "core/characters/original_actor.h"
#include "core/characters/original_animation.h"
#include "core/effects/effect_texture.h"
#include "core/effects/image_texture.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <cmath>
#include <bit>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
using namespace pal4::portable;
void Check(bool value,const char* error){if(!value)throw std::runtime_error(error);}
void JsonText(std::string_view text){std::cout << '"';for(unsigned char c:text){if(c=='"' || c=='\\')std::cout << '\\' << char(c);else if(c>=32 && c<127)std::cout << char(c);else {const char* h="0123456789abcdef";std::cout << "\\u00" << h[c>>4] << h[c&15];}}std::cout << '"';}
int main(int argc,char** argv){try{
    if(argc==3 && std::string_view(argv[1])=="--q04c-uv"){
        std::ifstream in(argv[2],std::ios::binary);Check(bool(in),"Q04C DFF fixture unavailable");
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
        const auto actor=ReadOriginalActor(bytes,[](std::string_view){Texture t;t.width=t.height=1;t.rgba={255,255,255,255};return t;});
        std::size_t sentinels{};for(const auto& vertex:actor.mesh.vertices)for(float uv:vertex.uv0)
            if(std::bit_cast<std::uint32_t>(uv)==0xffffffffu)++sentinels;
        Check(sentinels>0,"original Q04C UV bit pattern was not preserved");
        std::cout<<"Q04C source UV sentinel components preserved="<<sentinels<<"\n";return 0;
    }
    if(argc==1){
        Actor legacy;bool rejected=false;try{(void)FindActorHookAtomic(legacy,"hook_hand");}catch(const std::exception&){rejected=true;}Check(rejected,"legacy hook metadata accepted");
        Actor actor;actor.frames.resize(2);auto& b=actor.render_bindings.emplace();b.geometry_materials.resize(2);b.atomics={{0,4},{1,4}};b.atomic_frames=std::vector<std::uint32_t>{1,0};b.geometry_user_data.emplace(2);
        (*b.geometry_user_data)[0]={{"other",3,{}, {"hook_handShape"}},{"other",1,{7},{}}};
        Check(FindActorHookAtomic(actor,"hook_hand")==0 && FindActorHookFrame(actor,"hook_hand")==1,"hook prefix lookup failed");Check(!FindActorHookAtomic(actor,"hook_RHWeapon"),"absent hook found");
        (*b.geometry_user_data)[0][0].strings.push_back("second");rejected=false;try{(void)FindActorHookAtomic(actor,"hook_hand");}catch(const std::exception&){rejected=true;}Check(rejected,"unverified multistring accepted");
        return 0;
    }
    if((argc==3 && std::string_view(argv[1])=="--hook-json") ||
       (argc==4 && std::string_view(argv[1])=="--hook-cpk")){
        std::ifstream file(ResolveOriginalPath(argv[2]),std::ios::binary);std::vector<std::uint8_t> bytes;
        if(argc==4){PackageReader package(file);const std::string model(argv[3]);bytes=package.Read(model+"\\"+model+".dff");}
        else bytes.assign(std::istreambuf_iterator<char>(file),{});
        auto actor=ReadOriginalActor(bytes,[](std::string_view){return Texture{1,1,{255,255,255,255},false};});const auto& b=*actor.render_bindings;
        Check(b.geometry_user_data && b.atomic_frames && b.atomic_frames->size()==b.atomics.size(),"hook metadata absent");std::cout.precision(9);
        for(std::size_t i=0;i<b.atomics.size();++i){std::cout << "{\"atomic_index\":" << i << ",\"frame\":" << (*b.atomic_frames)[i] << ",\"geometry_userdata\":[";bool first=true;
            for(const auto& array:b.geometry_user_data->at(b.atomics[i].geometry)){if(!first)std::cout << ',';first=false;std::cout << "{\"name\":";JsonText(array.name);std::cout << ",\"type\":" << array.format << ",\"values\":[";
                if(array.format==3){for(std::size_t j=0;j<array.strings.size();++j){if(j)std::cout << ',';JsonText(array.strings[j]);}}
                else for(std::size_t j=0;j<array.words.size();++j){if(j)std::cout << ',';if(array.format==1)std::cout << std::bit_cast<std::int32_t>(array.words[j]);else std::cout << std::bit_cast<float>(array.words[j]);}
                std::cout << "]}";}
            std::cout << "]}\n";}
        for(auto name:{"hook_LHWeapon","hook_RHWeapon","hook_hand"})if(auto index=FindActorHookAtomic(actor,name))Check(FindActorHookFrame(actor,name)==(*b.atomic_frames)[*index],"hook frame mismatch");
        return 0;
    }
    if(argc!=4 && argc!=5 && argc!=6){bool rejected=false;try{(void)ReadOriginalActor({},{});}catch(const std::exception&){rejected=true;}Check(rejected,"empty actor DFF accepted");return 0;}
    std::ifstream stream(argv[1],std::ios::binary),cache(argv[3],std::ios::binary);PackageReader package(stream);const auto model=std::string(argv[2]);const auto dff=package.Read(model+"\\"+model+".dff");const auto expected=ReadActor(cache);
    for(const auto size:{std::size_t{1},std::size_t{11},dff.size()/2,dff.size()-1}){bool rejected=false;try{(void)ReadOriginalActor(std::vector<std::uint8_t>(dff.begin(),dff.begin()+size),{});}catch(const std::exception&){rejected=true;}Check(rejected,"truncated actor DFF accepted");}
    EffectTextures images([&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{const auto member=model+"\\"+std::string(name.substr(name.find_last_of('\\')+1));if(!package.Find(member))return {};return package.Read(member);});
    const std::string variant=argc==6?argv[5]:"";auto actual=ReadOriginalActor(dff,[&](std::string_view name){return images.Load("gamedata\\effect\\tex\\"+std::string(name))->image;},variant,[&]{return DecodeOriginalTexture(package.Read(model+"\\"+variant+".png"),false);});
    Check(actual.frames.size()==expected.frames.size() && actual.palettes.size()==expected.palettes.size() && actual.mesh.vertices.size()==expected.mesh.vertices.size() && actual.mesh.draws.size()==expected.mesh.draws.size() && actual.mesh.textures.size()==expected.mesh.textures.size(),"actor counts differ");
    for(std::size_t i=0;i<actual.frames.size();++i)Check(actual.frames[i].parent==expected.frames[i].parent && actual.frames[i].local==expected.frames[i].local,"actor frames differ");
    for(std::size_t i=0;i<actual.palettes.size();++i)Check(actual.palettes[i].frame==expected.palettes[i].frame && actual.palettes[i].inverse_bind==expected.palettes[i].inverse_bind,"actor palettes differ");
    for(std::size_t i=0;i<actual.influences.size();++i)Check(actual.influences[i].bones==expected.influences[i].bones && actual.influences[i].weights==expected.influences[i].weights,"actor skin differs");
    for(std::size_t i=0;i<actual.mesh.vertices.size();++i){const auto& x=actual.mesh.vertices[i];const auto& y=expected.mesh.vertices[i];for(unsigned j=0;j<3;++j)Check(x.position[j]==y.position[j],"actor vertex differs");for(unsigned j=0;j<2;++j)Check(x.uv0[j]==y.uv0[j] && x.uv1[j]==y.uv1[j],"actor UV differs");for(unsigned j=0;j<4;++j)Check(std::abs(x.color[j]-y.color[j])<0.00001f,"actor color differs");}
    for(std::size_t i=0;i<actual.mesh.draws.size();++i){const auto& x=actual.mesh.draws[i];const auto& y=expected.mesh.draws[i];Check(x.first==y.first && x.count==y.count && x.diffuse==y.diffuse && x.lightmap==y.lightmap,"actor draw differs");for(unsigned j=0;j<4;++j)Check(std::abs(x.color[j]-y.color[j])<0.00001f,"actor material color differs");}
    if(!expected.atomic_spheres.empty()){Check(actual.atomic_spheres.size()==expected.atomic_spheres.size(),"actor sphere count differs");for(std::size_t i=0;i<actual.atomic_spheres.size();++i)Check(actual.atomic_spheres[i].frame==expected.atomic_spheres[i].frame && actual.atomic_spheres[i].sphere==expected.atomic_spheres[i].sphere,"actor sphere differs");}
    if(expected.render_bindings){Check(actual.render_bindings && actual.render_bindings->materials==expected.render_bindings->materials && actual.render_bindings->geometry_materials==expected.render_bindings->geometry_materials,"actor material identity differs");
        Check(actual.render_bindings->atomics.size()==expected.render_bindings->atomics.size() && actual.render_bindings->draws.size()==expected.render_bindings->draws.size(),"actor binding counts differ");
        for(std::size_t i=0;i<actual.render_bindings->atomics.size();++i)Check(actual.render_bindings->atomics[i].geometry==expected.render_bindings->atomics[i].geometry && actual.render_bindings->atomics[i].flags==expected.render_bindings->atomics[i].flags,"actor atomic binding differs");
        for(std::size_t i=0;i<actual.render_bindings->draws.size();++i)Check(actual.render_bindings->draws[i].atomic==expected.render_bindings->draws[i].atomic && actual.render_bindings->draws[i].material_slot==expected.render_bindings->draws[i].material_slot,"actor draw binding differs");}
    if(expected.bind_vertices)Check(actual.bind_vertices==expected.bind_vertices,"actor bounds vertices differ");
    for(std::size_t i=0;i<actual.mesh.textures.size();++i){const auto& x=actual.mesh.textures[i];const auto& y=expected.mesh.textures[i];Check(x.width==y.width && x.height==y.height && x.rgba.size()==y.rgba.size(),"actor texture dimensions differ");for(std::size_t j=0;j<x.rgba.size();++j)Check(std::abs(int(x.rgba[j])-int(y.rgba[j]))<=(j%4==3?0:1),"actor texture differs");}
    const auto hierarchy=ReadDffAnimationHierarchy(dff);for(const auto& clip:expected.clips)actual.clips.push_back(ReadOriginalAnimation(package.Read(model+"\\"+clip.name+".anm"),clip.name,hierarchy));
    if(argc==5){std::set<std::string> names;for(auto name:package.ListFiles()){if(name.size()<=4)continue;std::string extension=name.substr(name.size()-4);for(auto& c:extension)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');if(extension!=".anm" || !package.Find(model+"\\"+name))continue;name.resize(name.size()-4);names.insert(name);}std::uint64_t keys=0;for(const auto& name:names){const auto clip=ReadOriginalAnimation(package.Read(model+"\\"+name+".anm"),name,hierarchy);for(const auto& track:clip.tracks)keys+=track.keys.size();}std::cout<<"discovered="<<names.size()<<" keys="<<keys<<'\n';}
    std::vector<Vertex> a,b;for(std::size_t i=0;i<actual.clips.size();++i)for(float fraction:{0.f,.5f,1.f}){SampleActorVertices(actual,static_cast<int>(i),actual.clips[i].duration*fraction,a,AnimationTimeMode::clamp);SampleActorVertices(expected,static_cast<int>(i),expected.clips[i].duration*fraction,b,AnimationTimeMode::clamp);Check(a.size()==b.size(),"sample count differs");for(std::size_t j=0;j<a.size();++j)for(unsigned k=0;k<3;++k)Check(std::abs(a[j].position[k]-b[j].position[k])<.001f,"sampled animation differs");}
    std::cout<<"model="<<model<<" vertices="<<actual.mesh.vertices.size()<<" palettes="<<actual.palettes.size()<<" clips="<<actual.clips.size()<<'\n';
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
