#pragma once

#include "core/scene/clump_distance_source.h"
#include "core/scene/scene_dff_source.h"
#include "core/effects/uv_animation.h"
#include <rw.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <stdexcept>

namespace pal4::graphics::native_dff {
inline void Check(bool ok,const std::string& error){if(!ok)throw std::runtime_error(error);}
template<class T>struct Destroy {void operator()(T* p)const{if(p)p->destroy();}};
template<class T>using Owner=std::unique_ptr<T,Destroy<T>>;
inline std::string Key(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return s;}
struct TextureScope {
    const portable::SceneDffSource& source;const std::vector<rw::Texture*>& textures;
    rw::TexDictionary* previous;decltype(rw::Texture::readCB) callback;
    rw::TexDictionary* dictionary;
    std::map<rw::Texture*,rw::uint32> samplers;std::string error;
    inline static TextureScope* active{};
    TextureScope(const portable::SceneDffSource& s,const std::vector<rw::Texture*>& t,rw::TexDictionary* dictionary)
        :source(s),textures(t),previous(rw::TexDictionary::getCurrent()),callback(rw::Texture::readCB),dictionary(dictionary){
        Check(!active,"native environment: concurrent reader");active=this;
        rw::TexDictionary::setCurrent(dictionary);rw::Texture::readCB=Read;
    }
    ~TextureScope(){for(auto [texture,sampler]:samplers)texture->filterAddressing=sampler;
        // The scene owns the initial texture reference; this temporary lookup
        // dictionary must not consume it when the Clump is retired.
        for(auto* texture:textures)if(texture->dict==dictionary)dictionary->remove(texture);
        rw::Texture::readCB=callback;rw::TexDictionary::setCurrent(previous);active=nullptr;}
    static rw::Texture* Read(const char* name,const char* mask){
        auto& self=*active;
        try{
            Check(name,"native environment: missing texture name");
            const auto found=std::find_if(self.source.textures.begin(),self.source.textures.end(),[&](const auto& t){return Key(t.name)==Key(name);});
            Check(found!=self.source.textures.end(),"native environment: missing texture binding");
            Check(Key(found->mask)==Key(mask?mask:""),"native environment: texture mask differs from parsed binding");
            auto* texture=self.textures.at(found->texture);self.samplers.emplace(texture,texture->filterAddressing);
            Check(!texture->dict || texture->dict==self.dictionary,"native environment: borrowed texture belongs to another dictionary");
            std::strncpy(texture->name,name,31);texture->name[31]=0;
            std::strncpy(texture->mask,mask?mask:"",31);texture->mask[31]=0;
            texture->addRef();return texture;
        }catch(const std::exception& e){self.error=e.what();return nullptr;}
    }
};

inline Owner<rw::Clump> ReadClump(const portable::Scene& source,const std::vector<rw::Texture*>& textures){
    Check(bool(source.dff_source),"native environment: original stream absent");
    const auto& original=*source.dff_source;
    Check(original.draws.size()==source.draws.size(),"native environment: appearance mapping count differs");
    Owner<rw::TexDictionary> dictionary(rw::TexDictionary::create());
    Check(bool(dictionary),"native environment: dictionary allocation failed");
    Owner<rw::Clump> clump;
    const auto read=[&]{
        TextureScope scope(original,textures,dictionary.get());auto bytes=original.bytes;
        rw::StreamMemory stream;stream.open(bytes.data(),bytes.size());
        Check(rw::findChunk(&stream,rw::ID_CLUMP,nullptr,nullptr),"native environment: Clump chunk missing");
        clump.reset(rw::Clump::streamRead(&stream));
        Check(bool(clump) && scope.error.empty(),"native environment: stream read failed: "+scope.error);
        Check(stream.tell()==bytes.size(),"native environment: trailing stream bytes");
        };
        bool bound=false;
        if(source.uv_bindings)for(const auto& material:source.uv_bindings->materials)
            for(const auto& name:material)bound|=!name.empty();
        Check(!bound||bool(source.uv_dictionary),"native environment: bound UV dictionary absent");
        if(source.uv_dictionary){
            portable::UvAnimationDictionary uvDictionary(source.uv_dictionary);
            Check(bool(source.uv_bindings),"native environment: UV material identities absent");
            uvDictionary.WithCurrent(source.uv_bindings->materials,read);
        }else read();
    return clump;
}

inline std::vector<rw::Atomic*> AtomicsInStreamOrder(rw::Clump& clump,const portable::SceneDffSource& original){
    std::vector<rw::Atomic*> atomics;
    FORLIST(link,clump.atomics)atomics.push_back(rw::Atomic::fromClump(link));
    Check(atomics.size()==original.atomic_count,"native environment: Atomic count differs");
    return atomics;
}

inline std::shared_ptr<portable::ClumpDistanceSource> BuildDistanceSource(
        const std::vector<rw::Atomic*>& atomics,const portable::SceneDffSource& original){
    auto result=std::make_shared<portable::ClumpDistanceSource>();
    auto& distance=*result;
    std::map<rw::Geometry*,std::uint32_t> geometryIds;
    std::map<rw::Material*,std::uint32_t> materialIds;
    for(std::size_t i=0;i<atomics.size();++i){
        auto* atomic=atomics[atomics.size()-1-i];auto* geometry=atomic->geometry;
        const auto [item,inserted]=geometryIds.emplace(geometry,static_cast<std::uint32_t>(geometryIds.size()));
        if(inserted){
            std::vector<std::uint32_t> materials;
            for(int slot=0;slot<geometry->matList.numMaterials;++slot){auto* material=geometry->matList.materials[slot];
                const auto [id,created]=materialIds.emplace(material,static_cast<std::uint32_t>(materialIds.size()));
                if(created){const auto c=material->color;distance.bindings.materials.push_back({c.red,c.green,c.blue,c.alpha});}
                materials.push_back(id->second);
            }
            distance.bindings.geometry_materials.push_back(std::move(materials));
            distance.bindings.geometry_flags.push_back(geometry->flags&~0x00ff0000u);
        }
        const auto& sphere=atomic->boundingSphere;
        distance.atomic_spheres.push_back({static_cast<std::uint32_t>(i),{sphere.center.x,sphere.center.y,sphere.center.z,sphere.radius}});
        distance.bindings.atomics.push_back({item->second,atomic->object.object.flags});
        const auto& m=*atomic->getFrame()->getLTM();
        distance.world_frames.push_back({m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,
            m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1});
        distance.world_frame_flags.push_back(m.flags);
    }
    for(const auto& draw:original.draws)distance.bindings.draws.push_back({original.atomic_count-1-draw.atomic,draw.material_slot});
    return result;
}
}
