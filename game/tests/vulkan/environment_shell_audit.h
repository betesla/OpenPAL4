#pragma once

#include "water_audit_inventory.h"
#include "../../render/vulkan/environment_culling.h"
#include "../../render/vulkan/environment_shells.h"
#include "../../render/vulkan/vulkan_render_texture.h"
#include "../../render/vulkan/vulkan_scene_renderer.h"
#include "core/scene/arena_source.h"
#include "core/scene/scene_dff_source.h"
#include "core/resources/original_database.h"
#include <cmath>
#include <limits>
#include <sstream>
#include <tuple>

namespace pal4::vulkan::test {
using namespace pal4::portable;

struct ShellBounds {
    std::array<float,3> center{};
    float span{};
    unsigned boundary{};
};

// Join UV seams by position. Keep open solids in a separate category:
// a rock seated on the ground need not have a bottom face.
inline std::optional<ShellBounds> ShellCandidate(const Scene& scene,std::size_t first,std::size_t end) {
    using Point=std::array<float,3>;
    std::map<std::pair<Point,Point>,unsigned> edges;
    Point low{},high{};
    low.fill(std::numeric_limits<float>::max());
    high.fill(std::numeric_limits<float>::lowest());
    double volume6{};
    if(!scene.draws[first].count)return {};
    const auto& origin=scene.vertices[scene.draws[first].first].position;
    for(auto index=first;index<end;++index){
        const auto& draw=scene.draws[index];
        if(!draw.count || draw.count%3)return {};
        if(draw.color[3]<1.f || (draw.diffuse>=0 && scene.textures[draw.diffuse].alpha))return {};
        for(auto offset=draw.first;offset<draw.first+draw.count;offset+=3){
            Point points[3];
            std::array<double,3> relative[3];
            for(unsigned i=0;i<3;++i){
                const auto& vertex=scene.vertices[offset+i];
                if(vertex.color[3]<1.f)return {};
                for(unsigned k=0;k<3;++k){
                    const auto value=vertex.position[k];
                    low[k]=std::min(low[k],value);
                    high[k]=std::max(high[k],value);
                    points[i][k]=value;
                    relative[i][k]=double(value)-origin[k];
                }
            }
            for(unsigned i=0;i<3;++i){
                const auto& a=points[i];
                const auto& b=points[(i+1)%3];
                if(a==b)return {};
                const auto bit=a<b?1u:2u;
                auto& used=edges[std::minmax(a,b)];
                if(used&bit)return {};
                used|=bit;
            }
            const auto& [a,b,c]=relative;
            volume6+=a[0]*(b[1]*c[2]-b[2]*c[1])+a[1]*(b[2]*c[0]-b[0]*c[2])+a[2]*(b[0]*c[1]-b[1]*c[0]);
        }
    }
    if(edges.size()<6)return {};
    ShellBounds bounds;
    bounds.boundary=std::ranges::count_if(edges,[](const auto& entry){return entry.second!=3;});
    for(unsigned k=0;k<3;++k){
        bounds.center[k]=(low[k]+high[k])*.5f;
        bounds.span=std::max(bounds.span,high[k]-low[k]);
    }
    if(std::abs(volume6)<=1.e-6*bounds.span*bounds.span*bounds.span)return {};
    return bounds;
}

// Recheck open edges in place, keeping BSP and neighbouring clip geometry
// fixed while changing only the winding of one Atomic.
using ShellLayer=std::tuple<std::string,std::string,std::string>;
inline auto ReadShellResiduals(const char* index){
    std::map<ShellLayer,std::set<unsigned>> requests;
    if(!index)return requests;
    std::ifstream in(index);
    std::string line;
    if(!std::getline(in,line) || line.find("reversed_diff")==std::string::npos)
        throw std::runtime_error("expected --shell-audit TSV");
    while(std::getline(in,line)){
        std::istringstream row(line);
        std::string world,name,layer,field;
        unsigned atomic{},residual{};
        row>>world>>name>>layer>>atomic;
        for(int i=0;i<10;++i)row>>field;
        if(!(row>>residual))throw std::runtime_error("invalid shell row");
        if(residual)requests[{world,name,layer}].insert(atomic);
    }
    return requests;
}

inline int AuditEnvironmentShells(Host& host,RenderDevice& device,const std::filesystem::path& data,
                                  const char* captureRoot,const char* indexFile=nullptr){
    const auto requests=ReadShellResiduals(indexFile);
    const int side=indexFile?192:96;
    std::string error;
    auto target=CreateVulkanRenderTexture(host,device,{side,side,RenderTextureFormat::rgba8},error);
    if(!target)throw std::runtime_error(error);
    if(captureRoot)std::filesystem::create_directories(captureRoot);
    std::vector<std::filesystem::path> archives;
    for(const auto& item:std::filesystem::directory_iterator(data/"PALWorld"))
        if(item.is_regular_file() && UpperAscii(item.path().extension().string())==".CPK")
            archives.push_back(item.path());
    std::sort(archives.begin(),archives.end());
    const auto definitions=ReadOriginalDatabasePackage(data).scenes;
    unsigned scenes{},layers{},atomics{},shells{},corrected{},twoSided{},failures{};
    std::cout<<"world\tscene\tlayer\tatomic\ttexture\ttriangles\tx\ty\tz\tspan\tyaw\tpitch\tvisible\tcurrent_diff\treversed_diff\tboundary\n";
    for(const auto& archive:archives){
        const auto world=UpperAscii(archive.stem().string());
        std::ifstream file(archive,std::ios::binary);
        PackageReader package(file);
        std::set<std::string> directories;
        for(const auto& entry:package.ListEntries()){
            const auto leaf=UpperAscii(entry.name);
            if(entry.directory || !leaf.ends_with(".BSP"))continue;
            auto name=leaf.substr(0,leaf.size()-4);
            if(package.Find(name+"\\"+leaf))directories.insert(name);
        }
        scenes+=directories.size();
        for(const auto& name:directories)for(const std::string kind:{"clip","trans"}){
            const auto request=requests.find({world,name,kind});
            if(indexFile && request==requests.end())continue;
            if(!package.Find(name+"\\"+name+"_"+kind+".dff"))continue;
            ++layers;
            try{
                ArenaSource source(data);
                auto scene=source.ReadOriginalEnvironment(world,name,kind);
                if(!scene.dff_source || scene.dff_source->draws.size()!=scene.draws.size())
                    throw std::runtime_error("missing native atomic bindings");
                const auto& bindings=scene.dff_source->draws;
                // Deliberately bypass the alpha guard here: even the raw allowlist
                // must not overlap transparent geometry in the original archives.
                const auto flags=EnvironmentShellFaces(scene,std::vector<bool>(bindings.size()));
                const auto mode=EnvironmentLayerCulling(world,name,kind);
                if(mode!=SceneCulling::clockwise)throw std::runtime_error("unexpected layer winding");
                std::vector<DrawAppearance> appearance(scene.draws.size());
                std::unique_ptr<SceneRenderer> renderer,terrain;
                std::vector<DrawAppearance> neighbours;
                if(indexFile){
                    terrain=CreateVulkanSceneRenderer();
                    terrain->Build(source.ReadOriginalWorld(world,name));
                    neighbours.resize(scene.draws.size());
                    for(std::size_t i=0;i<neighbours.size();++i){
                        neighbours[i].visible=true;
                        neighbours[i].preserve_native_uv=true;
                        std::copy_n(scene.draws[i].color,4,neighbours[i].color.begin());
                    }
                }
                for(std::size_t first=0,end=0;first<bindings.size();first=end){
                    const auto atomic=bindings[first].atomic;
                    while(end<bindings.size() && bindings[end].atomic==atomic)++end;
                    ++atomics;
                    if(indexFile && !request->second.contains(atomic))continue;
                    const auto bounds=ShellCandidate(scene,first,end);
                    const bool selected=!flags.empty() && std::any_of(flags.begin()+first,
                        flags.begin()+end,[](ShellFaces flag){return flag!=ShellFaces::layer;});
                    if(selected && (!bounds || end!=first+1))
                        throw std::runtime_error("unexpected shell binding: "+std::to_string(atomic));
                    if(!bounds)continue;
                    corrected+=selected;
                    const bool open=selected && flags[first]==ShellFaces::both;
                    twoSided+=open;
                    ++shells;
                    if(!renderer){
                        for(const auto& entry:definitions)
                            if(UpperAscii(entry.world)==world && UpperAscii(entry.scene)==name)
                                std::clog<<world<<'/'<<name<<": "<<entry.title<<'\n';
                        renderer=CreateVulkanSceneRenderer();
                        renderer->Build(scene);
                    }
                    unsigned triangles{};
                    std::string label;
                    for(auto i=first;i<end;++i){
                        const auto& draw=scene.draws[i];
                        triangles+=draw.count/3;
                        appearance[i].visible=true;
                        if(indexFile)neighbours[i].visible=false;
                        appearance[i].preserve_native_uv=true;
                        std::copy_n(draw.color,4,appearance[i].color.begin());
                        if(i!=first)label+="+";
                        if(draw.diffuse<0)label+="-";
                        else for(const auto& t:scene.dff_source->textures)if(int(t.texture)==draw.diffuse)label+=t.name;
                    }
                    struct View {int yaw,pitch;};
                    constexpr View views[]={{145,26},{325,26},{55,26},{235,26},
                        {10,6},{190,6},{100,55},{280,55},
                        {0,14},{45,14},{90,14},{135,14},{180,14},{225,14},{270,14},{315,14},
                        {22,40},{67,40},{112,40},{157,40},{202,40},{247,40},{292,40},{337,40}};
                    for(auto [yaw,elevation]:std::span(views).first(indexFile?std::size(views):8)){
                        const float angle=yaw*.01745329252f,pitch=elevation*.01745329252f;
                        RenderCamera camera;
                        camera.at={std::sin(angle)*std::cos(pitch),-std::sin(pitch),std::cos(angle)*std::cos(pitch)};
                        camera.right={std::cos(angle),0,-std::sin(angle)};
                        camera.up={std::sin(angle)*std::sin(pitch),std::cos(pitch),std::cos(angle)*std::sin(pitch)};
                        const auto span=bounds->span;
                        const float distance=!indexFile?5.f:elevation==40?3.5f:2.f;
                        for(unsigned k=0;k<3;++k)camera.eye[k]=bounds->center[k]-camera.at[k]*span*distance;
                        const auto window=indexFile?.9f/distance:.18f;
                        camera.viewWindow={window,window};
                        camera.nearPlane=span*(indexFile?.03f:.5f);
                        camera.farPlane=span*10;
                        if(!device.setCamera(camera,error))throw std::runtime_error(error);
                        const auto render=[&](SceneCulling culling,bool hide=false){
                            if(!device.setRenderTarget(target.get(),error) || !device.beginFrame({253,1,222,255},error))
                                throw std::runtime_error(error);
                            SceneRenderOptions options;
                            if(terrain){
                                options.alpha_cutoff=0;
                                options.culling=mode;
                                terrain->Render({},options);
                                renderer->Render(neighbours,options);
                            }
                            options.culling=culling;
                            if(!hide)renderer->Render(appearance,options);
                            if(!device.endFrame(error) || !device.present(error) || !device.setRenderTarget(nullptr,error))
                                throw std::runtime_error(error);
                            auto pixels=target->CapturePixels().rgba;
                            if(pixels.size()!=std::size_t(side)*side*4)throw std::runtime_error("incomplete shell readback");
                            return pixels;
                        };
                        const auto current=render(mode),reverse=render(SceneCulling::counter_clockwise),
                                   both=render(SceneCulling::none);
                        const auto background=terrain?render(mode,true):std::vector<std::uint8_t>{};
                        unsigned visible{},different{},residual{};
                        for(std::size_t i=0;i<both.size();i+=4){
                            visible+=terrain?!std::equal(both.begin()+i,both.begin()+i+3,background.begin()+i)
                                            :(both[i]!=253 || both[i+1]!=1 || both[i+2]!=222);
                            different+=!std::equal(both.begin()+i,both.begin()+i+3,current.begin()+i);
                            residual+=!std::equal(both.begin()+i,both.begin()+i+3,reverse.begin()+i);
                        }
                        const auto& center=bounds->center;
                        std::cout<<world<<'\t'<<name<<'\t'<<kind<<'\t'<<atomic<<'\t'<<label<<'\t'<<triangles
                                 <<'\t'<<center[0]<<'\t'<<center[1]<<'\t'<<center[2]<<'\t'<<span<<'\t'<<yaw
                                 <<'\t'<<elevation<<'\t'<<visible<<'\t'<<different<<'\t'<<residual<<'\t'<<bounds->boundary<<'\n';
                        // For a seated shell the isolated underside can be open.
                        // Require exact single-side output there, then exact depth
                        // reference output with the original terrain in place.
                        if(selected && (indexFile ? different!=0 :
                            visible<=100 || (open ? different!=0 : current!=reverse || (!bounds->boundary && residual))))
                            throw std::runtime_error("exterior regression: "+std::to_string(atomic));
                        if(captureRoot && (indexFile || yaw==145)){
                            const auto path=std::filesystem::path(captureRoot)/
                                (world+"-"+name+"-"+kind+"-"+std::to_string(atomic)+
                                 (indexFile?"-"+std::to_string(yaw):"")+".rgba");
                            std::ofstream out(path,std::ios::binary);
                            for(const auto* image:{&current,&reverse})
                                out.write(reinterpret_cast<const char*>(image->data()),image->size());
                            if(indexFile)out.write(reinterpret_cast<const char*>(both.data()),both.size());
                            if(!out)throw std::runtime_error("capture failed");
                        }
                    }
                    for(auto i=first;i<end;++i){
                        appearance[i].visible=false;
                        if(indexFile)neighbours[i].visible=true;
                    }
                }
                std::cout.flush();
            }catch(const std::exception& e){
                ++failures;
                std::cerr<<world<<'/'<<name<<' '<<kind<<": "<<e.what()<<'\n';
            }
        }
        std::clog<<world<<": cumulative "<<layers<<" layers, "<<atomics<<" atomics, "<<shells<<" shells\n";
    }
    std::size_t expected{};
    for(const auto& entry:requests)expected+=entry.second.size();
    if(indexFile && shells!=expected)throw std::runtime_error("missing requested shells");
    std::cerr<<archives.size()<<" packages, "<<scenes<<" scenes, "<<layers<<" layers, "<<atomics
             <<" atomics, "<<shells<<" shells, "<<corrected<<" corrected ("<<twoSided<<" two-sided), "
             <<failures<<" errors\n";
    return failures || !shells?1:0;
}
}
