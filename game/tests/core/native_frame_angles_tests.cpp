#include "core/math/native_frame_angles.h"
#include <bit>
#include <float.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

double ReferenceCosine(float angle){
    const float quadratic=std::bit_cast<float>(0x3efe4f76u);
    const float quartic=std::bit_cast<float>(0x3d17c1beu),one=1.f;
    double result;
    // Direct instruction reference668222..66823C, with an angle in[0,pi/2).
    __asm {
        fld angle
        fld st(0)
        fmulp st(1),st(0)
        fld quartic
        fmul st(0),st(1)
        fsub quadratic
        fmulp st(1),st(0)
        fadd one
        fstp result
    }
    return result;
}
int main(){
    const auto saved=_controlfp(0,0);
    try{
        pal4::GameMathTables tables;tables.InitializeConstants();
        for(auto mode:{_PC_24,_PC_53}){
            (void)_controlfp(mode,_MCW_PC);
            const auto before=_controlfp(0,0);
            for(float value:{0.1f,0.3f,0.7f,1.2f}){
                const auto expected=ReferenceCosine(value);
                const auto actual=tables.ApproximateCosine(value);
                if(std::bit_cast<unsigned long long>(expected)!=std::bit_cast<unsigned long long>(actual))
                    throw std::runtime_error("game cosine differs from caller-precision x87 reference");
            }
            pal4::GameVector3 output{};std::array<float,11> basis{};
            basis[0]=1.f;basis[10]=1.f;
            pal4::CalculateNativeFrameAngles(basis,output,tables);
            if(output[0]!=0.f || output[2]!=0.f || !std::isfinite(output[1]))
                throw std::runtime_error("native FPATAN identity basis");
            basis[2]=1.f;basis[4]=1.f;basis[5]=0.f;
            pal4::CalculateNativeFrameAngles(basis,output,tables);
            if(output[0]!=0.f || output[2]!=270.f)
                throw std::runtime_error("native FPATAN near-vertical branch");
            if((_controlfp(0,0)&(_MCW_PC|_MCW_RC))!=(before&(_MCW_PC|_MCW_RC)))
                throw std::runtime_error("frame angles changed caller precision/rounding");
        }
        (void)_controlfp(saved,_MCW_PC|_MCW_RC);return 0;
    }catch(const std::exception& e){
        (void)_controlfp(saved,_MCW_PC|_MCW_RC);std::cerr<<e.what()<<'\n';return 1;
    }
}
