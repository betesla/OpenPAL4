#pragma once
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementInstancer.h>
#include "../views/prepared_sprite.h"
#include "third_party/rmlui/Source/Core/Elements/ElementImage.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace pal4::rmlui::detail {
// Keep src as the original logical path for CSS, animation, and page code.
// RmlUi applies the rect when generating geometry, and caches one GPU texture
// per sheet via System::JoinPath. The normal img instancer handles loose builds.
class PackedImages {
    struct Region { std::string sheet,rect; };
    std::unordered_map<std::string,Region> regions_;
    std::string root_;

    const Region* Find(const std::string& path) const {
        if(regions_.empty() || !path.ends_with(".tga"))return nullptr;
        // Layouts and templates are both one directory down from the UI root.
        auto it=regions_.find(path.starts_with("../")?root_+path.substr(3):path);
#ifdef _WIN32
        // Dynamic sprites may carry a native Windows root. Match JoinPath's
        // absolute name here too, or the atlas loads without its crop.
        if(it==regions_.end() && path.find('\\')!=path.npos){
            const std::filesystem::path native(path);
            if(native.is_absolute())it=regions_.find(native.lexically_normal().generic_string());
        }
#endif
        return it==regions_.end()?nullptr:&it->second;
    }
    class Image final:public Rml::ElementImage {
        const PackedImages& catalog_;
        bool packed_{};
    public:
        Image(const Rml::String& tag,const PackedImages& catalog):ElementImage(tag),catalog_(catalog){}
        void OnAttributeChange(const Rml::ElementAttributes& changed) override {
            ElementImage::OnAttributeChange(changed);
            if(changed.find("src")==changed.end())return;
            const auto* entry=catalog_.Find(GetAttribute<Rml::String>("src",""));
            if(entry)SetAttribute("rect",entry->rect);
            else if(packed_)RemoveAttribute("rect");
            packed_=entry!=nullptr;
        }
    };
    struct Instancer final:Rml::ElementInstancer {
        const PackedImages& catalog;
        explicit Instancer(const PackedImages& images):catalog(images){}
        Rml::ElementPtr InstanceElement(Rml::Element*,const Rml::String& tag,const Rml::XMLAttributes&) override {
            return Rml::ElementPtr(new Image(tag,catalog));
        }
        void ReleaseElement(Rml::Element* element) override {delete element;}
    };
public:
    void Load(const std::string& root) {
        std::ifstream file(root+"atlases.txt");
        if(!file)return;
        root_=root;
        std::string line;
        while(std::getline(file,line)){
            std::istringstream in(line);
            std::string path,sheet,extra;
            int x,y,w,h;
            if(!std::getline(in,path,'\t') || !std::getline(in,sheet,'\t') ||
               !(in>>x>>y>>w>>h) || (in>>extra) || x<0 || y<0 || w<=0 || h<=0 ||
               x>16384-w || y>16384-h || !path.ends_with(".tga") ||
               !sheet.starts_with("skins/atlases/") || !sheet.ends_with(".tga") ||
               sheet.find("..")!=sheet.npos || sheet.find_first_of("\\:")!=sheet.npos)
                throw std::runtime_error("Invalid packed UI image: "+path);
            Region r{root+sheet,std::to_string(x)+" "+std::to_string(y)+" "+std::to_string(w)+" "+std::to_string(h)};
            if(!regions_.emplace(root+path,std::move(r)).second)
                throw std::runtime_error("Duplicate packed UI image: "+path);
        }
        if(file.bad() || regions_.empty())throw std::runtime_error("Invalid UI atlas catalog");
    }
    const std::string* Sheet(const std::string& path) const {
        const auto* r=Find(path);
        return r?&r->sheet:nullptr;
    }
    PreparedSprite Sprite(const std::string& member)const{
        const auto* region=Find(root_+member);
        if(!region)return {};
        PreparedSprite result;
        result.texture=region->sheet;
        std::istringstream(region->rect)>>result.x>>result.y>>result.width>>result.height;
        return result;
    }
    std::unique_ptr<Rml::ElementInstancer> CreateInstancer() const {
        if(regions_.empty())return {};
        return std::make_unique<Instancer>(*this);
    }
};
}
