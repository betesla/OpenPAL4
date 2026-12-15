#include "../../render/vulkan/landscape/package.h"
#include <bit>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using pal4::vulkan::landscape::LoadPackage;
namespace {
using Bytes=std::vector<std::uint8_t>;
void word(Bytes& b,std::uint32_t n){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
void scalar(Bytes& b,float f){word(b,std::bit_cast<std::uint32_t>(f));}
void set(Bytes& b,std::size_t at,std::uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=static_cast<std::uint8_t>(n>>(8*i));}
Bytes fixture(){
    Bytes b{'P','4','L','A','N','D','0','1'};
    for(auto n:{3u,3u,1u,2u,1u})word(b,n);
    for(float f:{1.f,2.f,3.f,0.f,0.f,-1.f,.8f})scalar(b,f);
    for(auto n:{0u,3u,0u,1u,9u})word(b,n);
    for(float f:{.8f,1.f,.2f})scalar(b,f);
    for(int i=0;i<3;++i){
        for(float f:{float(i),0.f,0.f,0.f,0.f,0.f,0.f,0.f})scalar(b,f);
        for(int j=0;j<8;++j)b.push_back(static_cast<std::uint8_t>(j*31));
    }
    for(auto n:{0u,1u,2u})word(b,n);
    for(int i=0;i<2;++i){word(b,1);word(b,1);for(auto n:{1,2,3,255})b.push_back(static_cast<std::uint8_t>(n));}
    return b;
}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("pal4-landscape-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    ~Temporary(){std::error_code ec;std::filesystem::remove(path,ec);}
    void save(const Bytes& bytes){
        std::ofstream f(path,std::ios::binary|std::ios::trunc);
        if(!f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("cannot write fixture");
    }
};
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void reject(Temporary& file,const Bytes& bytes){
    file.save(bytes);
    try{(void)LoadPackage(file.path);}catch(const std::runtime_error&){return;}
    throw std::runtime_error("invalid fixture unexpectedly accepted");
}
}
int main(){
    try{
        Temporary file;const auto good=fixture();file.save(good);
        const auto p=LoadPackage(file.path);
        check(p.vertices.size()==3 && p.indices.size()==3 && p.views.size()==1 && p.draws.size()==1 && p.textures.size()==2,"counts");
        check(p.draws[0].albedo==0 && p.draws[0].normal==1 && p.draws[0].kind==9,"texture ids");
        check(p.vertices[0].normal[0]==0 && p.vertices[0].tint[1]==31 && p.textures[1].rgba[3]==255,"payload");
        check(!p.detail,"v1 must not bind detail maps");
        auto newer=good;newer[7]='2';
        newer.insert(newer.begin()+28,{0,0,0,0,1,0,0,0});
        file.save(newer);
        const auto v2=LoadPackage(file.path);
        check(v2.detail && (*v2.detail)[1]==1 && v2.indices==p.indices,"v2 detail and layout");
        auto b=newer;set(b,32,2);reject(file,b);
        b=newer;set(b,28,2);reject(file,b);
        b=newer;b[7]='3';reject(file,b);
        b=good;b[0]='X';reject(file,b);
        b=good;b.resize(11);reject(file,b);
        b=good;set(b,8,0);reject(file,b);
        b=good;set(b,8,6'000'001);reject(file,b);
        b=good;set(b,12,18'000'003);reject(file,b);
        b=good;set(b,12,4);reject(file,b);
        b=good;set(b,20,129);reject(file,b);
        b=good;set(b,28,0x7fc00000);reject(file,b); // NaN eye
        b=good;set(b,48,0);reject(file,b); // zero forward
        b=good;set(b,52,0);reject(file,b); // invalid FOV
        b=good;set(b,60,6);reject(file,b); // draw exceeds index buffer
        b=good;set(b,64,2);reject(file,b); // albedo id equals count
        b=good;set(b,68,2);reject(file,b); // normal id equals count
        b=good;set(b,72,10);reject(file,b); // unsupported kind
        b=good;set(b,76,0x7f800000);reject(file,b); // infinite roughness
        b=good;set(b,100,0x7fc00000);reject(file,b); // NaN vertex normal
        b=good;set(b,208,3);reject(file,b); // vertex index out of bounds
        b=good;set(b,220,0);reject(file,b); // zero texture width
        b=good;set(b,220,2049);reject(file,b); // oversized texture
        b=good;b.pop_back();reject(file,b);
        b=good;b.push_back(0);reject(file,b);
        std::cout<<"landscape package contracts passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
