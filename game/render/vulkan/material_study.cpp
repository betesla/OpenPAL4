#include "material_study.h"
#include "core/scene/scene.h"
#include <rw.h>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace pal4::vulkan {
namespace {
thread_local MaterialStudy* active{};
struct Release {void operator()(rw::Texture* p)const{p->destroy();}};
struct Entry {
    unsigned width{},height{};
    std::unique_ptr<rw::Texture,Release> baked,detail;
};
}
struct MaterialStudy::Impl {
    std::filesystem::path root;
    std::unordered_map<std::string,Entry> files;
    std::unordered_map<const portable::Texture*,std::string> slots;
    std::unordered_map<rw::Texture*,Entry*> layers;
};
MaterialStudy::MaterialStudy(const std::filesystem::path& root):data_(std::make_unique<Impl>()){
    if(active)throw std::logic_error("nested material study");
    data_->root=root;
    std::ifstream manifest(root/"manifest.tsv");
    std::string line;
    if(!std::getline(manifest,line) || line!="name\twidth\theight\tfamily")
        throw std::runtime_error("material study: missing or invalid manifest.tsv");
    while(std::getline(manifest,line)){
        std::istringstream row(line);
        Entry e;
        std::string name,family,extra;
        if(!(row>>name>>e.width>>e.height>>family) || row>>extra ||
           !data_->files.emplace(name,std::move(e)).second)
            throw std::runtime_error("invalid material entry: "+line);
    }
    if(data_->files.empty())throw std::runtime_error("empty material selection");
    active=this;
}
MaterialStudy::~MaterialStudy(){active=nullptr;}
MaterialStudy* MaterialStudy::Current() noexcept{return active;}
void MaterialStudy::Register(const portable::Texture& src,const std::string& name){
    if(data_->files.contains(name))data_->slots.emplace(&src,name);
}
void MaterialStudy::Attach(const portable::Texture& src,rw::Texture* base,Upload upload){
    const auto slot=data_->slots.find(&src);
    if(slot==data_->slots.end())return;
    const auto& name=slot->second;
    auto& entry=data_->files.at(name);
    if(entry.width!=src.width || entry.height!=src.height)
        throw std::runtime_error("material size changed: "+name);
    if(!entry.detail){
        auto load=[&](bool offline){
            portable::Texture map=src;
            map.blocks.reset();map.original_dds=false;
            auto path=offline?data_->root/"baked":data_->root;
            std::ifstream file(path/(name+".rgba"),std::ios::binary);
            if(!file.read(reinterpret_cast<char*>(map.rgba.data()),map.rgba.size()) || file.peek()!=EOF)
                throw std::runtime_error("missing or invalid map: "+name);
            for(std::size_t i=3;i<map.rgba.size();i+=4)
                if(map.rgba[i]!=(offline?src.rgba[i]:255))
                    throw std::runtime_error("unexpected material alpha: "+name);
            if(!offline)map.alpha=false;
            return upload(map);
        };
        entry.baked.reset(load(true));entry.detail.reset(load(false));
    }
    data_->layers.emplace(base,&entry);
}
void MaterialStudy::Verify() const{
    for(const auto& [name,entry]:data_->files)
        if(!entry.detail)throw std::runtime_error("unbound material: "+name);
}
MaterialStudy::Layer MaterialStudy::Select(rw::Texture* src)const{
    const auto it=data_->layers.find(src);
    if(it==data_->layers.end() || mode==Mode::original)return {src,nullptr};
    if(mode==Mode::baked)return {it->second->baked.get(),nullptr};
    return {src,it->second->detail.get()};
}
}
