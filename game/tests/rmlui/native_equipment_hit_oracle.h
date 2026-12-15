#pragma once
#include <filesystem>
#include <array>
#include <fstream>
#include <stdexcept>

// Public DLL queries only. System injection remains inside the hidden UI;
// it does not move the desktop cursor or post native window messages.
inline void EquipmentHitOracle(HMODULE base,HMODULE look,void* manager,const std::filesystem::path& output){
    using pal4::detail::Export;using pal4::detail::NativeString;
    const auto system=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@System@CEGUI@@SAPAV12@XZ")();
    const auto move=Export<bool (__thiscall*)(void*,float,float)>(base,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z");
    const auto down=Export<bool (__thiscall*)(void*,unsigned)>(base,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto up=Export<bool (__thiscall*)(void*,unsigned)>(base,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z");
    const auto hit=Export<bool (__thiscall*)(const void*,const pal4::CeguiPoint*)>(look,"?isHit@OLButton@CEGUI@@UBE_NABVVector2@2@@Z");
    const auto hovering=Export<bool (__thiscall*)(const void*)>(base,"?isHovering@ButtonBase@CEGUI@@QBE_NXZ");
    const auto pushed=Export<bool (__thiscall*)(const void*)>(base,"?isPushed@ButtonBase@CEGUI@@QBE_NXZ");
    const auto enabled=Export<void (__thiscall*)(void*,bool)>(base,"?setEnabled@Window@CEGUI@@QAEX_N@Z");
    const auto selected=Export<void (__thiscall*)(void*,bool)>(base,"?setSelected@ButtonBase@CEGUI@@QAEX_N@Z");
    std::ofstream report(output/"precise-hit.json");report<<"[";bool comma{};
    for(unsigned category=0;category<6;++category){
        const auto name="BtnEquipmentClass"+std::to_string(category);NativeString key(base,"inventoryOracle/"+name);
        const auto button=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());
        const auto p=pal4::NativeCeguiWindowPointerEvents(base).AbsolutePosition(reinterpret_cast<unsigned>(button));
        const float w=*reinterpret_cast<const float*>(static_cast<const char*>(button)+268),h=*reinterpret_cast<const float*>(static_cast<const char*>(button)+272);
        if(w!=65||h!=65)throw std::runtime_error("Equipment precise source geometry changed");
        for(unsigned state=0;state<6;++state){
            (void)up(system,0);(void)move(system,799,599);enabled(button,true);selected(button,state==3);
            if(state==1||state==2||state==5){
                pal4::CeguiPoint entered{};
                bool found{};
                for(unsigned y=15;y<50&&!found;++y)for(unsigned x=15;x<50&&!found;++x){
                    pal4::CeguiPoint point{p.x+x+.25f,p.y+y+.25f};
                    const pal4::CeguiPoint local{(x+.25f)/65,(y+.25f)/65};bool stable=hit(button,&point);
                    for(const char* symbol:{"?NormalImage@OLButton@CEGUI@@QBEPBVImage@2@XZ","?HoverImage@OLButton@CEGUI@@QBEPBVImage@2@XZ","?PushedImage@OLButton@CEGUI@@QBEPBVImage@2@XZ"}){
                        const auto image=Export<const void* (__thiscall*)(const void*)>(look,symbol)(button);
                        stable&=image&&!Export<bool (__thiscall*)(const void*,const pal4::CeguiPoint*)>(base,"?pixelAlphaTest@Image@CEGUI@@QBE_NABVVector2@2@@Z")(image,&local);
                    }
                    if(stable){(void)move(system,point.x,point.y);found=hovering(button);if(found)entered=point;}
                }
                if(!found)throw std::runtime_error("Equipment oracle cannot enter real button");
                if(state==2||state==5)(void)down(system,0);
                if(state==5)(void)move(system,entered.x+.125f,entered.y+.125f);
            }
            if(state==4)enabled(button,false);
            if(comma)report<<',';comma=true;
            report<<"{\"control\":\""<<name<<"\",\"state\":"<<state<<",\"hovering\":"<<(hovering(button)?"true":"false")<<",\"pushed\":"<<(pushed(button)?"true":"false")<<",\"enabled\":"<<(state==4?"false":"true")<<",\"rect\":["<<p.x<<','<<p.y<<','<<w<<','<<h<<"],\"grid_origin\":-0.75,\"grid_size\":67,\"hits\":\"";
            for(int y=-1;y<=65;++y)for(int x=-1;x<=65;++x){const pal4::CeguiPoint point{p.x+x+.25f,p.y+y+.25f};report<<(hit(button,&point)?'1':'0');}
            report<<"\"}";
        }
        (void)up(system,0);(void)move(system,799,599);enabled(button,true);selected(button,false);
    }
    report<<']';report.close();if(!report)throw std::runtime_error("Equipment precise oracle receipt");
    const auto target=Export<void* (__thiscall*)(const void*,const pal4::CeguiPoint*)>(base,"?getTargetWindow@System@CEGUI@@ABEPAVWindow@2@ABVVector2@2@@Z");
    std::array<void*,6> buttons{};
    for(unsigned i=0;i<6;++i){NativeString key(base,"inventoryOracle/BtnEquipmentClass"+std::to_string(i));buttons[i]=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());}
    std::ofstream targets(output/"precise-targets.txt");
    for(auto* button:buttons){const auto p=pal4::NativeCeguiWindowPointerEvents(base).AbsolutePosition(reinterpret_cast<unsigned>(button));
        for(int y=-1;y<=65;++y)for(int x=-1;x<=65;++x){const pal4::CeguiPoint point{p.x+x+.25f,p.y+y+.25f};const auto* w=target(system,&point);char result='-';for(unsigned i=0;i<6;++i)if(w==buttons[i])result=char('0'+i);targets<<result;}
    }
    if(!targets)throw std::runtime_error("Equipment precise target oracle receipt");

}
