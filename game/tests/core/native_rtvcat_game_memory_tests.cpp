#include "ports/windows_rw/renderware/native_renderware_game_memory.h"
#include "core/session/native_game_allocator.h"
#include "diagnostics/comparison_game_heap_trace.h"
#include <rwcore.h>
#include <rpworld.h>
#include <rtvcat.h>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#include <vector>

int main(int argc,char** argv) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    bool initialized{};RpMeshHeader* header{};
    try {
        check(argc==2,"trace artifact path is required");
        _putenv_s("PAL4_COMPARE_SCRIPTED_INPUT","1");
        _putenv_s("PAL4_COMPARE_GAME_HEAP_TRACE","1");
        auto& trace=pal4::GetComparisonGameHeapTrace();
        initialized=RwEngineInit(pal4::NativeGameRenderWareMemoryFunctions(),0u,0x400000u)!=0;
        check(initialized,"public SDK engine initializes without a window or audio device");
        const auto host_before=pal4_game_accounted_bytes();
        void* host=::operator new(48u);
        *static_cast<volatile unsigned char*>(host)=0x5au;
        check(pal4_game_accounted_bytes()==host_before,"ordinary host operator new remains outside game heap");
        ::operator delete(host);
        RpMaterial material{};
        material.color={255u,255u,255u,255u};
        std::array<RpBuildMeshTriangle,2> triangles{};
        triangles[0].vertIndex[0]=0;triangles[0].vertIndex[1]=1;triangles[0].vertIndex[2]=2;
        triangles[1].vertIndex[0]=2;triangles[1].vertIndex[1]=1;triangles[1].vertIndex[2]=3;
        for(auto& triangle:triangles)triangle.material=&material;
        const auto before=pal4_game_accounted_bytes();
        // Public SDK callback, unmodified original library machine code.
        // Exercise both its ordinary strip and nonnull-context list branches.
        for(void* context:std::array<void*,2>{nullptr,reinterpret_cast<void*>(1u)}) {
            RpBuildMesh build{2u,2u,triangles.data()};
            header=RpBuildMeshGenerateCacheAwareTriStrip(&build,context);
            check(header && header->numMeshes==1u,"SDK generates one material mesh");
            auto* mesh=reinterpret_cast<RpMesh*>(header+1);
            check(mesh->material==&material && mesh->numIndices>=4u,"SDK preserves material and index output");
            std::vector<std::array<RwUInt16,3>> decoded;
            const auto append=[&](RwUInt16 a,RwUInt16 b,RwUInt16 c){
                if(a==b || a==c || b==c)return;
                check(a<4u && b<4u && c<4u,"SDK indices remain within source vertices");
                std::array<RwUInt16,3> t{a,b,c};
                const auto minimum=std::min_element(t.begin(),t.end());std::rotate(t.begin(),minimum,t.end());
                decoded.push_back(t);
            };
            if(header->flags&rpMESHHEADERTRISTRIP){
                for(RwUInt32 i=2u;i<mesh->numIndices;++i)
                    if(i%2u)append(mesh->indices[i-1u],mesh->indices[i-2u],mesh->indices[i]);
                    else append(mesh->indices[i-2u],mesh->indices[i-1u],mesh->indices[i]);
            }else{
                check(mesh->numIndices%3u==0u,"SDK list contains complete triangles");
                for(RwUInt32 i=0u;i<mesh->numIndices;i+=3u)append(mesh->indices[i],mesh->indices[i+1u],mesh->indices[i+2u]);
            }
            std::sort(decoded.begin(),decoded.end());
            check(decoded==std::vector<std::array<RwUInt16,3>>{{0u,1u,2u},{1u,3u,2u}},"SDK preserves both oriented source triangles");
            _rpMeshHeaderDestroy(header);header=nullptr;
            check(pal4_game_accounted_bytes()==before,"SDK temporary arrays and mesh header release through creating heap");
        }
        check(RwEngineTerm()!=0,"SDK terminates with creating memory table");initialized=false;
        std::ofstream output(argv[1]);trace.Write(output);output.close();check(bool(output),"write actual allocation trace");
        std::cout<<"PASS: unmodified SDK strip/list output, oriented triangles, game allocation balance and isolated host new/delete; no window/audio\n";
        return 0;
    }catch(const std::exception& error){
        if(header)_rpMeshHeaderDestroy(header);if(initialized)(void)RwEngineTerm();
        std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;
    }
}
