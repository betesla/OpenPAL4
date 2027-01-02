#include "ui/rmlui/host/packed_images.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;

void Require(bool ok,const std::string& message) {
    if(!ok)throw std::runtime_error(message);
}

struct Fixture {
    const fs::path path=fs::temp_directory_path()/("pal4-packed-images-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture(){Require(fs::create_directory(path),"cannot create fresh atlas fixture");}
    ~Fixture(){
        std::error_code ec;
        fs::remove(path/"atlases.txt",ec);
        fs::remove(path,ec);
    }
};

struct System final:Rml::SystemInterface {
    pal4::rmlui::detail::PackedImages images;
    void JoinPath(Rml::String& out,const Rml::String& document,const Rml::String& path) override {
        if(fs::path(path).is_absolute())out=fs::path(path).lexically_normal().generic_string();
        else Rml::SystemInterface::JoinPath(out,document,path);
        if(const auto* sheet=images.Sheet(out))out=*sheet;
    }
};

// Observe actual submitted quads. Only the texture dimensions are synthetic.
struct Renderer final:Rml::RenderInterface {
    struct Texture {Rml::Vector2i size; Rml::TextureHandle id; unsigned loads{};};
    struct Draw {Rml::TextureHandle texture; Rml::CompiledGeometryHandle geometry;};
    std::map<std::string,Texture> textures;
    std::map<Rml::CompiledGeometryHandle,std::vector<Rml::Vertex>> meshes;
    std::map<int,Draw> draws;
    Rml::CompiledGeometryHandle next{};

    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String& path) override {
        Require(textures.find(path)!=textures.end(),"unexpected texture "+path);
        auto& texture=textures.at(path);
        ++texture.loads;
        size=texture.size;
        return texture.id;
    }
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,Rml::Span<const int>) override {
        meshes[++next].assign(vertices.begin(),vertices.end());
        return next;
    }
    void RenderGeometry(Rml::CompiledGeometryHandle mesh,Rml::Vector2f offset,Rml::TextureHandle texture) override {
        if(texture)draws.emplace(int(offset.x),Draw{texture,mesh});
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle mesh) override {meshes.erase(mesh);}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i) override{return 0;}
    void ReleaseTexture(Rml::TextureHandle) override{}
    void EnableScissorRegion(bool) override{}
    void SetScissorRegion(Rml::Rectanglei) override{}

    void Check(int left,const std::string& path,int x,int y,int w,int h,int scale) const {
        Require(textures.find(path)!=textures.end(),"unexpected texture "+path);
        auto& texture=textures.at(path);
        Require(draws.find(left)!=draws.end(),"missing draw at "+std::to_string(left));
        const auto& draw=draws.at(left);
        Require(draw.texture==texture.id,"wrong sheet for "+path);
        unsigned corners=0;
        Require(meshes.find(draw.geometry)!=meshes.end(),"missing mesh");
        for(const auto& vertex:meshes.at(draw.geometry)){
            const int right=vertex.position.x>0, bottom=vertex.position.y>0;
            Require(vertex.position==Rml::Vector2f(float(right*w*scale),float(bottom*h*scale)),
                    "wrong intrinsic dimensions for "+path);
            Require(std::abs(vertex.tex_coord.x*texture.size.x-(x+right*w))<.001f &&
                    std::abs(vertex.tex_coord.y*texture.size.y-(y+bottom*h))<.001f,"wrong UV for "+path);
            corners|=1u<<(right+2*bottom);
        }
        Require(corners==15,"incomplete quad for "+path);
    }
};

void Test(Renderer& renderer,const std::string& root) {
    const auto first=root+"skins/atlases/common-0.tga",second=root+"skins/atlases/common-1.tga";
    const auto loose=root+"skins/loose.tga";
    const std::string original="pal4-ui:imagesets/gy0.tga,8,12,19,31";
    renderer.textures={{first,{{128,64},1}},{second,{{64,128},2}},{loose,{{23,17},3}},{original,{{19,31},4}}};
    auto* context=Rml::CreateContext("packed-images",{800,600});
    Require(context,"missing context");
    // StreamFile::Open escapes Windows drive letters before constructing an Rml URL.
    auto source=root+"layouts/test.rml";
    std::replace(source.begin(),source.end(),':','|');
    auto* doc=context->LoadDocumentFromMemory(R"(<rml><head><style>
        body { margin:0; } img { position:absolute; top:0; }
        </style></head><body>
        <img id="changing" style="left:0;" src="../skins/a.tga"/>
        <img style="left:100px;" src="../skins/b.tga"/>
        <img style="left:200px;" src="../skins/loose.tga" rect="1 2 8 6"/>
        </body></rml>)",source);
    Require(doc,"cannot load packed image layout");
    doc->Show();
    auto* image=doc->GetElementById("changing");
    Require(image,"missing dynamic image");
    auto frame=[&](const std::string& src,const std::string& sheet,int x,int y,int w,int h,int scale=1){
        renderer.draws.clear();
        context->SetDensityIndependentPixelRatio(float(scale));
        context->Update();
        context->Render();
        Require(image->GetAttribute<std::string>("src","")==src,"logical src replaced: "+src);
        Require(image->HasAttribute("rect")==(sheet==first || sheet==second),"stale or missing crop: "+src);
        renderer.Check(0,sheet,x,y,w,h,scale);
        renderer.Check(100,first,42,26,20,30,scale);
        renderer.Check(200,loose,1,2,8,6,scale);
    };
    frame("../skins/a.tga",first,2,2,32,16);
    // Same intrinsic size, different sheet and coordinates. A resize must not be required.
    image->SetAttribute("src",root+"skins/c.tga");
    frame(root+"skins/c.tga",second,11,17,32,16);
#ifdef _WIN32
    // Session appends forward-slash sprite names to a native Windows asset root.
    auto native = root;
    std::replace(native.begin(),native.end(),'/','\\');
    native += "skins/b.tga";
    image->SetAttribute("src",native);
    frame(native,first,42,26,20,30);
#endif
    image->SetAttribute("src",original);
    frame(original,original,0,0,19,31);
    image->SetAttribute("src","../skins/b.tga");
    frame("../skins/b.tga",first,42,26,20,30,2);
    image->SetAttribute("src","../skins/a.tga");
    frame("../skins/a.tga",first,2,2,32,16,2);
    image->SetAttribute("src",loose);
    frame(loose,loose,0,0,23,17,2);
    for(const auto& [path,texture]:renderer.textures)
        Require(texture.loads==1,"expected a single texture load: "+path);
}
}

int main() {
    System system;
    Renderer renderer;
    Rml::FontEngineInterface fonts;
    std::unique_ptr<Rml::ElementInstancer> instancer;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if(!Rml::Initialise())return 2;
    int status=0;
    try {
        Fixture fixture;
        const auto root=fixture.path.generic_string()+"/";
        system.images.Load(root);
        Require(!system.images.CreateInstancer(),"loose assets must keep the default img instancer");
        std::ofstream(fixture.path/"atlases.txt")
            <<"skins/a.tga\tskins/atlases/common-0.tga\t2 2 32 16\n"
              "skins/b.tga\tskins/atlases/common-0.tga\t42 26 20 30\n"
              "skins/c.tga\tskins/atlases/common-1.tga\t11 17 32 16\n";
        system.images.Load(root);
        instancer=system.images.CreateInstancer();
        Require(bool(instancer),"missing packed image instancer");
        Rml::Factory::RegisterElementInstancer("img",instancer.get());
        Test(renderer,root);
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        status=1;
    }
    Rml::Shutdown();
    return status;
}
