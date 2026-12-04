#include "core/characters/actor_pose_report.h"
#include "core/characters/actor_runtime_state.h"
#include "core/characters/actor_renderer.h"
#include <bit>
#include <ostream>
namespace pal4::portable {
namespace {
void MatrixWords(std::ostream& out,const ActorMatrixState& matrix){
    out<<'[';for(unsigned i=0;i<matrix.components.size();++i){if(i)out<<',';out<<matrix.components[i];}out<<']';
}
void Matrices(std::ostream& out,std::span<const ActorMatrixState> matrices){
    out<<'[';for(unsigned i=0;i<matrices.size();++i){if(i)out<<',';MatrixWords(out,matrices[i]);}out<<']';
}
}
void WriteActorPoseReport(std::ostream& out,const ActorRuntimeState& state){
    out<<"{\"schema\":1,\"original_pose\":"<<(state.original_pose?"true":"false")
        <<",\"hierarchy_matrices_valid\":"<<(state.native.hierarchy_matrices_valid?"true":"false")
        <<",\"hierarchy_time_word\":";
    if(state.native.interpolators[0])out<<state.native.interpolators[0]->time;else out<<"null";
    out<<",\"instance\":";MatrixWords(out,state.instance);
    out<<",\"hierarchy_flags\":"<<state.native.hierarchy_flags<<",\"hierarchy_frames\":[";
    for(unsigned i=0;i<state.hierarchy_frames.size();++i){if(i)out<<',';out<<state.hierarchy_frames[i];}
    out<<"],\"hierarchy_matrices\":";Matrices(out,state.native.hierarchy_matrices);
    out<<",\"sampled_frames\":[";
    for(unsigned i=0;i<state.sampled_frames.size();++i){if(i)out<<',';out<<'[';
        for(unsigned j=0;j<16;++j){if(j)out<<',';out<<std::bit_cast<std::uint32_t>(state.sampled_frames[i][j]);}out<<']';}
    out<<"],\"render_nodes\":[";
    for(unsigned i=0;i<state.native.render_nodes.size();++i){if(i)out<<',';
        if(const auto& node=state.native.render_nodes[i]){out<<"{\"flags\":"<<node->hierarchy_flags<<",\"palette\":";Matrices(out,node->palette);out<<'}';}
        else out<<"null";}
    out<<"],\"frustum_callbacks\":";WriteActorFrustumReport(out,state.native);out<<'}';
}
void WriteActorFrustumReport(std::ostream& out,const ActorNativeState& state){
    out<<'[';
    for(unsigned i=0;i<state.frustum_callbacks.size();++i){if(i)out<<',';const auto& value=state.frustum_callbacks[i];
        out<<"{\"current\":"<<value.current_callback<<",\"saved\":"<<value.saved_callback<<",\"classification\":"<<value.classification<<",\"active\":"<<value.active<<'}';}
    out<<']';
}
void WriteActorRenderWorkReport(std::ostream& out,const ActorRenderStats& stats){
    out<<"{\"frozen_pose_matrix_writes\":"<<stats.frozen_pose_matrix_writes
        <<",\"frozen_atomic_draws\":"<<stats.frozen_atomic_draws
        <<",\"scope\":\"cumulative current renderer; application and restore; no producer pose updates\"}";
}
}
