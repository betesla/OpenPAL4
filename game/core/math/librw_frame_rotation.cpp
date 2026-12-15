#include "core/math/frame_rotation.h"
#include "core/math/game_vector_math.h"

#include <rw.h>

#include <algorithm>
#include <cstring>

namespace pal4 {
namespace {
rw::V3d Vector(const std::array<float,3>& value){return {value[0],value[1],value[2]};}

class RotationRuntime final:public IFrameRotationRuntime {
public:
    explicit RotationRuntime(const std::array<float,16>& source){
        matrix_.setIdentity();
        matrix_.right={source[0],source[1],source[2]};
        matrix_.up={source[4],source[5],source[6]};
        matrix_.at={source[8],source[9],source[10]};
        matrix_.pos={source[12],source[13],source[14]};
        matrix_.update();
    }

    void StoreState(FrameRotationState& state)const{std::memcpy(state.words.data()+4,&matrix_,60);}
    void ClampAxis(float* axis) override{
        GameVector3 value{axis[0],axis[1],axis[2]};
        GameVectorMath::NormalizeAndClamp(value,Math());
        std::copy(value.begin(),value.end(),axis);
    }
    void Translate(FrameRotationState& state,const std::array<float,3>& delta,std::uint32_t mode) override{
        LoadState(state);
        const auto value=Vector(delta);
        matrix_.translate(&value,static_cast<rw::CombineOp>(mode));
        StoreState(state);
    }
    void Rotate(FrameRotationState& state,float* axis,float degrees,std::uint32_t mode) override{
        LoadState(state);
        const rw::V3d direction{axis[0],axis[1],axis[2]};
        matrix_.rotate(&direction,degrees,static_cast<rw::CombineOp>(mode));
        StoreState(state);
    }
    void UpdateObjects(FrameRotationState& state) override{LoadState(state);StoreState(state);}
    int CalculateAngles(const float* basis,std::array<float,3>& output) override{
        std::array<float,11> values{};
        std::copy_n(basis,values.size(),values.begin());
        GameVectorMath::CalculateAngles(values,output,Math());
        return 1;
    }

private:
    static const GameMathTables& Math(){
        static const auto tables=[]{GameMathTables value;(void)value.CalculateSquareRootTable();return value;}();
        return tables;
    }
    void LoadState(const FrameRotationState& state){
        std::memcpy(&matrix_,state.words.data()+4,60);
        matrix_.update();
    }
    rw::Matrix matrix_;
};
}

std::array<float,3> RotateLibrwFrame(const std::array<float,16>& model,
                                     const std::array<float,3>& angles){
    RotationRuntime runtime(model);
    FrameRotationState state{};
    runtime.StoreState(state);
    std::array<float,3> result{};
    (void)FrameRotation::Update(state,angles,result,runtime);
    return result;
}
} // namespace pal4
