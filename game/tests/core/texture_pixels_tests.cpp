#include "core/scene/compact_texture.h"
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool ok) { if (!ok) throw std::logic_error("shared texture contract"); }
}
int main() {
    Texture a;
    a.width=3; a.height=1;
    a.rgba={0,10,20,255, 10,20,30,255, 50,60,70,255};
    auto original=a.rgba.data();
    auto b=a;
    Check(b.rgba.data()==original);
    b.rgba.Edit()[3]=3;
    Check(a.rgba[3]==255 && b.rgba[3]==3 && b.rgba.data()!=original);
    auto c=a;
    c.rgba.resize(4);
    Check(a.rgba.size()==12 && c.rgba.size()==4);
    auto d=a;
    CompactSceneTexture(d,3);
    Check(d.rgba.data()==original);
    d.blocks=std::make_shared<TextureBlocks>(TextureBlocks{BlockCompression::bc3,{}});
    CompactSceneTexture(d,2);
    Check(d.width==2 && d.height==1 && d.alpha && !d.blocks);
    Check(d.rgba==TexturePixels{5,15,25,255, 50,60,70,255});
    Check(a.rgba.data()==original && a.width==3);
    TexturePixels held=a.rgba;
    a={};
    Check(held.data()==original && held[8]==50);
    Scene scene;
    scene.textures.push_back(Texture{});
    scene.textures[0].rgba.resize(1024*1024*4,255);
    const std::vector<Scene> copies(32,scene);
    for(const auto& copy:copies) Check(copy.textures[0].rgba.data()==scene.textures[0].rgba.data());
}
