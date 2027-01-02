#pragma once
#include "alpha_footprint.h"
#include "atomic_mesh.h"
#include "librw_vulkan_device.h"
#include <map>
#include <new>
#include <utility>

namespace pal4::vulkan {

// A BSP batch may address a small, solid part of an otherwise transparent
// light atlas. The mesh lease fixes its indices and both UV streams. Texture
// contents are NOT covered by that lease; revalidate both at each draw.
class BspCoverage {
    friend class BspCoverageBuilder;
    using Key=std::pair<std::uint64_t,std::uint64_t>;
    Key diffuse_{},light_{};

    static Key Current(rw::Texture* t) {
        if(!t || !t->raster || t->getAddressU()!=rw::Texture::WRAP ||
           t->getAddressV()!=rw::Texture::WRAP ||
           (t->raster->privateFlags & rw::Raster::PRIVATELOCK_WRITE))return {};
        const auto stamp=ReadRasterTextureStamp(*t->raster);
        return {stamp.identity,stamp.revision};
    }
public:
    bool Matches(const AtomicBatch& batch) const {
        return diffuse_.first && batch.color[3]>=1.f && std::isfinite(batch.color[3]) &&
               !batch.sky && !batch.environment && batch.alphaCutoff==0.f &&
               diffuse_==Current(batch.texture) && light_==Current(batch.lightTexture);
    }
};

// Short-lived scratch for a single BSP preparation. Nothing here is built
// on a cache miss during playback. Never let a failed proof suppress a pass.
class BspCoverageBuilder final {
    using Key=BspCoverage::Key;
    std::map<Key,AlphaFootprint> masks_;
    std::size_t remaining_=8u*1024u*1024u;
    bool Covers(const AtomicMesh& mesh,rw::Texture* t,bool light,Key& key) {
        key=BspCoverage::Current(t);
        if(!key.first)return false;
        const auto* r=t->raster;
        if(!r->pixels || r->depth!=32 || r->format!=rw::Raster::C8888 ||
           r->width<=0 || r->height<=0 || r->width>2048 || r->height>2048)return false;
        auto it=masks_.find(key);
        if(it==masks_.end()){
            const auto words=(r->width+63)/64;
            const auto bytes=std::size_t(r->height)*(words*sizeof(std::uint64_t)+(words+1)*sizeof(std::uint16_t));
            if(bytes>remaining_ || masks_.size()>=1024)return false;
            // If every contributing tap from BOTH textures has A >= 200
            // and the vertex alpha is one, the product is >= .615, above
            // the .5 solid/fringe split. Keep applying both RGBA samples.
            AlphaFootprint mask;
            if(!mask.Build(r->pixels,r->width,r->height,r->stride,200))return false;
            it=masks_.try_emplace(key,std::move(mask)).first;
            remaining_-=bytes;
        }
        return it->second.Covers(mesh,mesh.batches.front(),light,true);
    }
public:
    // Only called on the finalized, immutable, unit-vertex-alpha mesh.
    BspCoverage Prepare(const AtomicMesh& mesh,rw::Texture* lightmap) {
        BspCoverage result;
        if(mesh.batches.size()!=1 || !lightmap)return {};
        try{
            if(Covers(mesh,lightmap,true,result.light_) &&
               Covers(mesh,mesh.batches.front().texture,false,result.diffuse_))return result;
        }catch(const std::bad_alloc&){
            remaining_=0;
        }
        return {};
    }
};

} // namespace pal4::vulkan
