#include "ports/windows_rw/renderware/comparison_headless_gpu.h"
#include <cstdlib>

namespace {
unsigned streams{},indices{};
HRESULT __stdcall Stream(IDirect3DDevice9*,UINT slot,IDirect3DVertexBuffer9* buffer,UINT offset,UINT stride){
    if(slot || buffer || offset || stride)return E_FAIL;++streams;return D3D_OK;
}
HRESULT __stdcall Indices(IDirect3DDevice9*,IDirect3DIndexBuffer9* buffer){if(buffer)return E_FAIL;++indices;return D3D_OK;}
}
int main(){
    _putenv_s("PAL4_COMPARE_HEADLESS_GPU","1");_putenv_s("PAL4_COMPARE_SCRIPTED_INPUT","1");_putenv_s("PAL4_COMPARE_FRAME_STEP_MS","17");
    std::array<void*,140> table{};table[100]=reinterpret_cast<void*>(&Stream);table[104]=reinterpret_cast<void*>(&Indices);
    for(const auto slot:{17u,81u,82u,83u,84u})table[slot]=reinterpret_cast<void*>(&Stream);
    table[130]=reinterpret_cast<void*>(&Indices);
    auto replacement=table;
    struct Fake {void** table;} fake{table.data()};auto* device=reinterpret_cast<IDirect3DDevice9*>(&fake);
    if(!pal4::InstallComparisonHeadlessGpu(device) || !pal4::InstallComparisonHeadlessGpu(device))return 1;
    if(fake.table!=table.data() || fake.table[130]!=reinterpret_cast<void*>(&Indices))return 8;
    if(device->Present(nullptr,nullptr,nullptr,nullptr)!=D3D_OK)return 2;
    if(device->DrawPrimitive(D3DPT_TRIANGLELIST,0,1)!=D3D_OK || device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,3,0,1)!=D3D_OK)return 3;
    if(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,nullptr,12)!=D3D_OK || device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,3,1,nullptr,D3DFMT_INDEX16,nullptr,12)!=D3D_OK)return 4;
    const auto& state=pal4::GetComparisonHeadlessGpu();
    if(state.presents!=1 || state.draws!=4 || state.up_stream_resets!=2 || state.up_index_resets!=1 || streams!=2 || indices!=1)return 5;
    if(fake.table[3]!=replacement[3] || fake.table[16]!=replacement[16] || fake.table[42]!=replacement[42] || fake.table[43]!=replacement[43])return 6;
    fake.table=replacement.data();
    if(pal4::ComparisonHeadlessGpuActive())return 10;
    if(!pal4::InstallComparisonHeadlessGpu(device) || !pal4::ComparisonHeadlessGpuActive() || state.installations!=2)return 11;
    Fake other{table.data()};if(pal4::InstallComparisonHeadlessGpu(reinterpret_cast<IDirect3DDevice9*>(&other)))return 7;
    return 0;
}
