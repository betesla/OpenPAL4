#pragma once
// Portable CPFIT replay. No identity, filesystem or renderer assumptions.
// Signed resources and model binding must be established by the caller.
#include "core/resources/mounted_resource.h"
#include <lodepng.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable::actorfx {
using Json=nlohmann::json;
using Matrix=std::array<float,12>;
struct Bind {float xyz[3],normal[3],uv[2],weight[4],joint[4];};
static_assert(sizeof(Bind)==64);
struct Panel {std::string texture;std::uint32_t vertices{},first{};};
struct Pose {std::vector<Matrix> bones;};
struct Bank {
    struct Stats {std::uint64_t samples{},poseCacheHits{},unmatched{},pageLoads{},frameDecodes{},sameFrameCopies{};
        std::uint64_t pageHits{},frameHits{},readNs{},inflateNs{},decodeNs{},searchNs{},searchSamples{},compressedBytes{};
    };
    Stats stats;
    struct Frame {std::uint32_t clip,page,index;};
    struct Page {std::uint64_t offset;std::uint32_t size,count;bool full;};
    struct Clip {std::string name;std::uint32_t first,count;};
    std::string actor,rig;
    std::vector<unsigned> features;
    std::vector<Panel> panels;
    std::vector<Clip> clips;
    std::vector<Frame> frames;
    std::vector<Page> pages;
    std::vector<float> keys,delta[2],lastQuery;
    bool lastValid{},lastMatched{};
    std::vector<Bind> bind;
    float threshold{},alpha{},error{};
    std::size_t best{};
    MountedResource resource;
    std::size_t pageIndex=~std::size_t{};
    std::vector<std::uint8_t> pageBytes;
    static void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
    static std::uint32_t word(const std::uint8_t* p){return std::uint32_t(p[0])|std::uint32_t(p[1])<<8|std::uint32_t(p[2])<<16|std::uint32_t(p[3])<<24;}
    void read(std::uint64_t p,void* dst,std::size_t size)const{
        require(p<=resource.size&&size<=resource.size-p,"actorfx cache truncated");
        auto out=std::span<std::uint8_t>(static_cast<std::uint8_t*>(dst),size);
        require(resource.read(p,out)==size,"actorfx cache short read");
    }
    void load(const Json& character,const Json& outfit,MountedResource file){
        require(!resource && bool(file),"actorfx cache already loaded or not mounted");resource=std::move(file);
        require(character.at("schema")==1&&outfit.at("schema")==1&&character.at("actor")==outfit.at("actor")&&character.at("rig")==outfit.at("rig"),"actorfx incompatible character");
        actor=outfit.at("actor").get<std::string>();rig=outfit.at("rig").get<std::string>();
        const auto boneCount=character.at("bones").get<unsigned>();
        require(boneCount>0&&boneCount<=256,"actorfx bone count");
        features=outfit.at("features").get<std::vector<unsigned>>();
        require(!features.empty()&&features.size()<=96,"actorfx feature count");
        std::vector<bool> used(boneCount);
        for(auto n:features){require(n<boneCount&&!used[n],"actorfx feature index");used[n]=true;}
        threshold=outfit.at("threshold").get<float>();require(std::isfinite(threshold)&&threshold>0&&threshold<=2,"actorfx threshold");
        std::uint32_t total=0;
        for(const auto& item:outfit.at("batches")){
            const auto n=item.at("vertices").get<unsigned>();auto name=item.at("texture").get<std::string>();
            require(n>0&&n<=65535&&total<=250000-n&&!name.empty()&&name.size()<32,"actorfx panel");
            for(const auto& p:panels)require(p.texture!=name||p.vertices!=n,"actorfx duplicate panel");
            panels.push_back({name,n,total});total+=n;
        }
        require(total&&panels.size()<=64,"actorfx panels");
        std::array<std::uint8_t,20> head{};read(0,head.data(),head.size());
        require(!std::memcmp(head.data(),"CPVK0001",8),"actorfx cache magic");
        const auto count=word(head.data()+8),featureCount=word(head.data()+12),vertexCount=word(head.data()+16);
        require(count&&count<=65536&&featureCount==features.size()&&vertexCount==total&&std::uint64_t(count)*featureCount*12<=8388608,"actorfx cache bounds");
        keys.resize(std::size_t(count)*featureCount*12);bind.resize(total);
        std::uint64_t cursor=20;read(cursor,keys.data(),keys.size()*sizeof(float));cursor+=keys.size()*sizeof(float);
        read(cursor,bind.data(),bind.size()*sizeof(Bind));cursor+=bind.size()*sizeof(Bind);
        for(float v:keys)require(std::isfinite(v),"actorfx non-finite pose");
        for(const auto& v:bind){float sum=0;for(unsigned i=0;i<4;++i){
            require(std::isfinite(v.joint[i])&&v.joint[i]>=0&&v.joint[i]<boneCount&&std::floor(v.joint[i])==v.joint[i]&&std::isfinite(v.weight[i])&&v.weight[i]>=0&&v.weight[i]<=1.001f,"actorfx invalid skin");sum+=v.weight[i];}
            require(std::abs(sum-1.f)<.003f,"actorfx invalid weights");
            for(float x:v.xyz)require(std::isfinite(x),"actorfx invalid vertex");
            for(float x:v.normal)require(std::isfinite(x),"actorfx invalid normal");
            for(float x:v.uv)require(std::isfinite(x),"actorfx invalid UV");}
        for(const auto& clip:outfit.at("clips")){
            auto name=clip.at("name").get<std::string>();auto storage=clip.at("storage").get<std::string>();auto n=clip.at("frames").get<unsigned>();
            require(!name.empty()&&n&&n<=count-frames.size()&&(storage=="q10"||storage=="f32"),"actorfx invalid clip");
            clips.push_back({name,static_cast<std::uint32_t>(frames.size()),n});
            for(unsigned i=0;i<n;){
                auto width=std::min(12u,n-i);std::array<std::uint8_t,4> field{};read(cursor,field.data(),4);cursor+=4;
                auto size=word(field.data());require(size&&size<=std::uint64_t(width)*total*14+65536&&size<=resource.size-cursor,"actorfx invalid page");
                pages.push_back({cursor,size,width,storage=="f32"});cursor+=size;
                for(unsigned t=0;t<width;++t)frames.push_back({static_cast<std::uint32_t>(clips.size()-1),static_cast<std::uint32_t>(pages.size()-1),t});
                i+=width;
            }
        }
        require(frames.size()==count&&cursor==resource.size,"actorfx invalid final length");
        delta[0].resize(total*3);delta[1].resize(total*3);
    }
    // Each immutable, already verified Bank owns its own cache. No actor pointer,
    // bone index, clip name, pose distance or generation can alias another bank.
    // Additional payload is split across all mounted banks by the session.
    struct Decoded {
        std::size_t frame{};
        std::uint64_t used{};
        std::vector<float> values;
    };
    std::vector<Decoded> recent;
    std::vector<std::uint8_t> previousBytes;
    std::size_t previousPage=~std::size_t{};
    std::size_t pageBudget{},frameLimit{};
    std::uint64_t age{};
    void budget(std::size_t bytes){
        std::vector<Decoded>().swap(recent);
        std::vector<std::uint8_t>().swap(previousBytes);
        previousPage=~std::size_t{};
        pageBudget=bytes/2;
        const auto frameBytes=delta[0].size()*sizeof(float);
        frameLimit=frameBytes?std::min<std::size_t>(24,(bytes-pageBudget)/frameBytes):0;
    }
    // Only publish fully decoded frames, never an output already interpolated
    // with a pose. A miss or allocation failure retains the ordinary decoder.
    void remember(std::size_t frame,const std::vector<float>& values) noexcept {
        if(!frameLimit)return;
        try{
            if(recent.size()<frameLimit)recent.push_back(Decoded{frame,++age,values});
            else{
                auto& item=*std::min_element(recent.begin(),recent.end(),
                    [](const auto& a,const auto& b){return a.used<b.used;});
                std::copy(values.begin(),values.end(),item.values.begin());
                item.frame=frame;item.used=++age;
            }
        }catch(const std::bad_alloc&){budget(0);}
    }
    static std::uint64_t nowNs()noexcept{
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
    }

    bool fetch(unsigned slot,std::size_t frame){
        require(slot<2,"actorfx delta slot");
        const auto& f=frames.at(frame);const auto& p=pages.at(f.page);auto& result=delta[slot];
        for(auto& entry:recent)if(entry.frame==frame){
            std::copy(entry.values.begin(),entry.values.end(),result.begin());
            entry.used=++age;++stats.frameHits;return true;
        }
        ++stats.frameDecodes;
        if(pageIndex!=f.page && previousPage==f.page){
            std::swap(pageIndex,previousPage);
            pageBytes.swap(previousBytes);++stats.pageHits;
        }
        if(pageIndex!=f.page){
            ++stats.pageLoads;
            std::vector<std::uint8_t> input(p.size);
            const auto beginRead=nowNs();
            read(p.offset,input.data(),input.size());
            const auto beginInflate=nowNs();
            stats.readNs+=beginInflate-beginRead;stats.compressedBytes+=input.size();
            const auto expected=std::size_t(p.count)*result.size()*(p.full?4:2);
            LodePNGDecompressSettings setting;lodepng_decompress_settings_init(&setting);setting.max_output_size=expected;
            unsigned char* raw=nullptr;std::size_t length=0;
            const auto e=lodepng_zlib_decompress(&raw,&length,input.data(),input.size(),&setting);
            std::unique_ptr<unsigned char,decltype(&std::free)> guard(raw,&std::free);
            require(!e&&raw&&length==expected,"actorfx bad compressed page");
            if(!pageBytes.empty() && pageBytes.capacity()<=pageBudget && length<=pageBudget){
                // Reuse the displaced storage. Do not mark either slot as
                // containing the incoming page until its complete copy succeeds.
                previousBytes.swap(pageBytes);previousPage=pageIndex;
                pageIndex=~std::size_t{};
            }
            pageBytes.assign(raw,raw+length);pageIndex=f.page;
            stats.inflateNs+=nowNs()-beginInflate;
        }
        const auto beginDecode=nowNs();
        if(p.full){
            for(std::size_t k=0;k<result.size();++k){std::uint32_t bits=0;
                for(unsigned byte=0;byte<4;++byte)bits|=std::uint32_t(pageBytes[(p.count*byte+f.index)*result.size()+k])<<(8*byte);
                std::memcpy(&result[k],&bits,4);require(std::isfinite(result[k])&&std::abs(result[k])<256,"actorfx invalid offset");}
        }else{
            for(std::size_t k=0;k<result.size();++k){unsigned sum=0;const auto* src=pageBytes.data()+2*p.count*k;
                for(unsigned t=0;t<=f.index;++t)sum+=src[2*t]+256u*src[2*t+1];
                const auto u=static_cast<std::uint16_t>(sum);const auto signedValue=u<32768?int(u):int(u)-65536;
                result[k]=float(signedValue)/1024.f;}
        }
        stats.decodeNs+=nowNs()-beginDecode;
        remember(frame,result);
        return true;
    }
    bool sample(const Pose& pose){
        ++stats.samples;
        std::vector<float> query;query.reserve(features.size()*12);
        for(auto j:features){if(j>=pose.bones.size())return false;for(float x:pose.bones[j]){if(!std::isfinite(x))return false;query.push_back(x);}}
        if(lastValid && query==lastQuery){++stats.poseCacheHits;return lastMatched;}
        lastQuery=query;lastValid=true;lastMatched=false;
        const bool measure=(stats.samples-stats.poseCacheHits)%8==1;
        const auto beginSearch=measure?nowNs():0;
        const auto width=query.size();float lowest=1e30f;best=frames.size();
        for(std::size_t i=0;i<frames.size();++i){float d=0;for(std::size_t j=0;j<width;++j){float x=query[j]-keys[i*width+j];d+=x*x*(j%4==3?.001f:1.f);if(d>=lowest)break;}if(d<lowest){lowest=d;best=i;}}
        if(measure){stats.searchNs+=nowNs()-beginSearch;++stats.searchSamples;}
        if(best==frames.size())return false;
        auto second=best;alpha=0;error=lowest;
        for(int step:{-1,1}){const auto k=static_cast<std::int64_t>(best)+step;if(k<0||std::size_t(k)>=frames.size()||frames[k].clip!=frames[best].clip)continue;
            float a=0,b=0;for(std::size_t j=0;j<width;++j){float q=keys[k*width+j]-keys[best*width+j],w=j%4==3?.001f:1.f;a+=q*(query[j]-keys[best*width+j])*w;b+=q*q*w;}
            if(a>0&&b>.000001f&&b<1.6f&&a<b&&lowest-a*a/b<error){second=std::size_t(k);alpha=a/b;error=lowest-a*alpha;}}
        if(!(error<threshold)){++stats.unmatched;return false;}
        if(!fetch(0,best))return false;
        if(second==best){delta[1]=delta[0];++stats.sameFrameCopies;lastMatched=true;}
        else lastMatched=fetch(1,second);
        return lastMatched;
    }
    bool hasPanel(const char* texture,std::size_t vertexCount)const noexcept{
        if(!texture)return false;
        for(const auto& p:panels)if(p.texture==texture&&p.vertices==vertexCount)return true;
        return false;
    }
    // Keep caller output unchanged unless all coordinates validate. The caller
    // must establish signed model identity and exact panel topology beforehand.
    bool apply(const Pose& pose,const std::string& texture,std::size_t vertexCount,
               std::vector<std::array<float,3>>& result){
        const Panel* selected=nullptr;
        for(const auto& p:panels)if(p.texture==texture&&p.vertices==vertexCount)selected=&p;
        if(!selected || !sample(pose))return false;
        std::vector<std::array<float,3>> out(vertexCount);
        for(std::size_t i=0;i<vertexCount;++i){
            const auto index=selected->first+i;const auto& v=bind[index];
            for(unsigned axis=0;axis<3;++axis){
                float x=0;
                for(unsigned j=0;j<4;++j)if(v.weight[j]>0){
                    const auto bone=static_cast<std::size_t>(v.joint[j]);
                    if(bone>=pose.bones.size())return false;
                    const auto& m=pose.bones[bone];const auto row=axis*4;
                    x+=v.weight[j]*(m[row]*v.xyz[0]+m[row+1]*v.xyz[1]+m[row+2]*v.xyz[2]+m[row+3]);
                }
                x+=delta[0][3*index+axis]*(1-alpha)+delta[1][3*index+axis]*alpha;
                if(!std::isfinite(x))return false;out[i][axis]=x;
            }
        }
        result.swap(out);return true;
    }
};
} // namespace pal4::portable::actorfx
