#include "material_world.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "core/scene/arena_source.h"
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_dff_source.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::sdl_game {
namespace {
using namespace portable;

std::string SafeName(std::string name){
    if(name.empty() || name.size()>200 || name.front()=='.' || name.back()=='.')
        throw std::runtime_error("material world: unsafe texture name");
    for(auto& c:name){
        if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))
            throw std::runtime_error("material world: unsafe texture name");
    }
    if(name.find("..")!=std::string::npos)throw std::runtime_error("material world: unsafe texture name");
    // Texture identity is the extension-free original name, matching the
    // loader's DDS/PNG lookup. Do not strip any other meaningful suffix.
    if(name.size()>4 && (name.substr(name.size()-4)==".dds" || name.substr(name.size()-4)==".png"))
        name.resize(name.size()-4);
    const auto base=name.substr(0,name.find('.'));
    if(base=="con"||base=="prn"||base=="aux"||base=="nul"||
       (base.size()==4 && (base.substr(0,3)=="com"||base.substr(0,3)=="lpt") && base[3]>='1'&&base[3]<='9'))
        throw std::runtime_error("material world: reserved texture name");
    return name;
}

std::vector<std::string> Names(const Scene& scene);
void Visit(const Scene& scene,const std::function<void(const Texture&,const std::string&)>& visit){
    if(!visit)return;
    const auto names=Names(scene);
    std::vector<bool> seen(scene.textures.size());
    for(const auto& draw:scene.draws){
        if(draw.diffuse<0)continue;
        const auto i=static_cast<std::size_t>(draw.diffuse);
        if(i>=scene.textures.size())throw std::runtime_error("material world: invalid diffuse index");
        const auto& texture=scene.textures[i];
        if(seen[i] || !texture.width || !texture.height || texture.rgba.empty())continue;
        seen[i]=true;
        visit(texture,SafeName(names[i]));
    }
}

std::vector<std::string> Names(const Scene& scene){
    std::vector<std::string> names(scene.textures.size());
    if(scene.bsp_source){
        if(scene.bsp_source->texture_names.size()!=names.size())
            throw std::runtime_error("material world: BSP texture name count mismatch");
        names=scene.bsp_source->texture_names;
    }else if(scene.dff_source){
        for(const auto& source:scene.dff_source->textures){
            if(source.texture>=names.size())throw std::runtime_error("material world: invalid DFF texture index");
            auto& name=names[source.texture];
            if(!name.empty() && SafeName(name)!=SafeName(source.name))
                throw std::runtime_error("material world: ambiguous DFF texture names");
            name=source.name;
        }
    }else throw std::runtime_error("material world: original texture identities unavailable");
    return names;
}

struct DumpEntry {const Texture* texture{};std::size_t draws{};};
void Collect(const Scene& scene,std::map<std::string,DumpEntry>& entries){
    const auto names=Names(scene);
    for(const auto& draw:scene.draws){
        if(draw.diffuse<0)continue;
        const auto i=static_cast<std::size_t>(draw.diffuse);
        if(i>=scene.textures.size())throw std::runtime_error("material world: invalid diffuse index");
        const auto& texture=scene.textures[i];
        if(!texture.width || !texture.height || texture.rgba.empty())continue;
        const auto w=std::size_t(texture.width),h=std::size_t(texture.height);
        if(w>std::numeric_limits<std::size_t>::max()/4/h || texture.rgba.size()!=w*h*4)
            throw std::runtime_error("material world: invalid texture RGBA");
        const auto name=SafeName(names[i]);
        auto [it,inserted]=entries.try_emplace(name,DumpEntry{&texture,0});
        if(!inserted){
            const auto& old=*it->second.texture;
            if(old.width!=texture.width||old.height!=texture.height||old.alpha!=texture.alpha||old.rgba!=texture.rgba)
                throw std::runtime_error("material world: distinct diffuse textures share name: "+name);
        }
        ++it->second.draws;
    }
}
void Dump(const std::filesystem::path& directory,const Scene& world,const std::vector<Scene>& layers){
    if(directory.empty())return;
    std::map<std::string,DumpEntry> entries;Collect(world,entries);
    for(const auto& layer:layers)Collect(layer,entries);
    std::filesystem::create_directories(directory);
    for(const auto& [name,entry]:entries){
        std::ofstream out(directory/(name+".rgba"),std::ios::binary|std::ios::trunc);
        const auto& bytes=entry.texture->rgba;
        if(!out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("material world: failed writing texture: "+name);
    }
    std::ofstream table(directory/"textures.tsv",std::ios::binary|std::ios::trunc);
    table<<"name\twidth\theight\talpha\tdraws\n";
    for(const auto& [name,entry]:entries)
        table<<name<<'\t'<<entry.texture->width<<'\t'<<entry.texture->height<<'\t'
             <<int(entry.texture->alpha)<<'\t'<<entry.draws<<'\n';
    if(!table)throw std::runtime_error("material world: failed writing texture table");
}
}

struct MaterialWorld::Impl {
    portable::RenderBackend& backend;
    portable::Scene world;
    std::vector<portable::Scene> layers;
    std::vector<std::string> kinds;
    std::unique_ptr<portable::SceneRenderer> worldRenderer;
    std::vector<std::unique_ptr<portable::SceneRenderer>> renderers;
    std::unique_ptr<portable::SceneWorldRenderer> binding;

    Impl(portable::RenderBackend& b,const std::filesystem::path& data,const std::filesystem::path& dump,
         const std::function<void(const portable::Texture&,const std::string&)>& visit):backend(b){
        portable::ArenaSource source(data);
        world=source.ReadOriginalWorld("Q01","Q01");
        constexpr std::string_view directory="gamedata\\PALWorld\\Q01\\Q01\\";
        // Same load order as ArenaSource::ReadOriginalDescription. Sky and
        // water remain separate direct passes, not BSP-associated layers.
        for(const auto* kind:{"trans","clip","clipNA","water","sky"}){
            const auto file=std::string("Q01_")+kind+".dff";
            if(!source.ReadObjectMember(directory,file))continue;
            layers.push_back(source.ReadOriginalEnvironment("Q01","Q01",kind));
            kinds.emplace_back(kind);
        }
        // Names remain attached to the BSP/DFF source when Build is called.
        Dump(dump,world,layers);
        worldRenderer=backend.createScene();
        if(!worldRenderer)throw std::runtime_error("material world: scene renderer unavailable");
        Visit(world,visit);
        worldRenderer->Build(world);
        std::vector<portable::SceneRenderer*> bound;
        for(std::size_t i=0;i<layers.size();++i){
            auto renderer=backend.createScene();
            if(!renderer)throw std::runtime_error("material world: environment renderer unavailable");
            Visit(layers[i],visit);
            renderer->Build(layers[i]);
            if(kinds[i]!="sky" && kinds[i]!="water")bound.push_back(renderer.get());
            renderers.push_back(std::move(renderer));
        }
        binding=backend.createSceneWorld(*worldRenderer,bound,portable::WorldRenderOrder::back_to_front);
        if(!binding)throw std::runtime_error("material world: BSP world renderer unavailable");
        std::string error;
        if(!backend.device().setAmbientLight({1,1,1,1},error))
            throw std::runtime_error("material world: ambient light: "+error);
    }

    void Render(){
        const auto camera=backend.device().observedCamera();
        if(!camera)throw std::logic_error("material world: active camera required");
        portable::SceneRenderQueue geometry,environment;
        const auto direct=[&](std::string_view kind){
            for(std::size_t i=0;i<kinds.size();++i)if(kinds[i]==kind){
                portable::SceneRenderOptions options;
                options.culling=backend.environmentLayerCulling("Q01","Q01",kind);
                options.alpha_cutoff=0;options.sky=kind=="sky";
                renderers[i]->Render({},options);
            }
        };
        if(backend.needsSkyBackdropBeforeWorld())direct("sky");
        portable::SceneRenderOptions worldOptions;
        worldOptions.culling=portable::SceneCulling::clockwise;worldOptions.alpha_cutoff=0;
        if(backend.defersWorldAlphaUntilOpaque()){
            worldOptions.alpha_queue=&geometry;worldOptions.world_alpha_sort_eye=camera->eye;
        }
        std::vector<portable::SceneWorldLayer> views;
        for(std::size_t i=0;i<kinds.size();++i)if(kinds[i]!="sky"&&kinds[i]!="water"){
            portable::SceneRenderOptions options;
            options.culling=backend.environmentLayerCulling("Q01","Q01",kinds[i]);
            options.alpha_cutoff=0;options.alpha_queue=&environment;options.world_alpha_sort_eye=camera->eye;
            views.push_back({{},std::move(options)});
        }
        binding->Render({},worldOptions,views);
        if(!backend.needsSkyBackdropBeforeWorld())direct("sky");
        direct("water");geometry.Flush();environment.Flush();
    }
};

MaterialWorld::MaterialWorld(portable::RenderBackend& backend,const std::filesystem::path& data,
                             const std::filesystem::path& dump,
                             const std::function<void(const portable::Texture&,const std::string&)>& visit)
    :impl_(std::make_unique<Impl>(backend,data,dump,visit)){}
MaterialWorld::~MaterialWorld()=default;
void MaterialWorld::Render(){impl_->Render();}
}
