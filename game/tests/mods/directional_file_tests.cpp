#include "core/mods/directional_file.h"
#include "render/initial_light.h"
#include <iostream>

int main(){
    using namespace pal4::mods::lighting;
    using Boot=pal4::portable::InitialLight;
    using Json=nlohmann::json;
    auto test=[](bool ok){if(!ok)throw std::runtime_error("directional contract mismatch");};
    const auto base=Json::parse(R"({"format":1,"mode":"query","toLight":[-1,0,1],"color":[1,2,3],"strength":0.5})");
    const auto light=Parse(base.dump());
    test(light.enabled() && light.mode==Light::Mode::query && !light.audit && light.strength==.5f);
    test(!Boot::Current());
    {
        const Boot outer(light);
        test(Boot::Current()->enabled());
        { const Boot inner(Light{});test(!Boot::Current()->enabled()); }
        test(Boot::Current()->enabled());
    }
    test(!Boot::Current());
    auto raster=base;raster["mode"]="raster";
    test(Parse(raster.dump()).mode==Light::Mode::raster);
    auto invalid=[&](const char* key,Json value){
        auto doc=base;doc[key]=std::move(value);
        try{(void)Parse(doc.dump());}catch(const std::exception&){return;}
        throw std::runtime_error(key);
    };
    invalid("format",2);invalid("mode","unsupported");invalid("toLight",{0,0,0});
    invalid("toLight",{0,1,0,1});invalid("color",{true,1,1});invalid("color",{-1,1,1});
    invalid("strength",1.001);invalid("bias",0);invalid("distance",.01);invalid("audit",1);
    invalid("dynamicTriangles",65537);invalid("dynamicTriangles",-1);invalid("dynamicTriangles",0.5);
    raster["dynamicTriangles"]=65536;
    test(Parse(raster.dump()).dynamicTriangles==65536);
    invalid("reflection",-1);invalid("indirect",1.1);invalid("roughness",2);
    invalid("bounceDistance",0);invalid("sky",{5,5,5});
    raster["reflection"]=.15;raster["indirect"]=.1;
    test(Parse(raster.dump()).bounceEnabled());
    invalid("extra","unrecognized");
    std::cout<<"directional resource and scoped initialization passed\n";
}
