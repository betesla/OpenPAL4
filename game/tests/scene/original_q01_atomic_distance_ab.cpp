#include "core/effects/atomic_distance.h"
#define main q01_collision_contract_main
#include "original_q01_actor_dff_reuse_bench.cpp"
#undef main

int main(int argc,char** argv){
    try {
        Check(argc==2,"usage: original_q01_atomic_distance_ab GAME_DATA");
        const std::filesystem::path game_data(argv[1]);
        const auto database=ReadOriginalDatabasePackage(game_data);
        auto loaded=LoadQ01(game_data,database,Mode::raw_bytes);
        DistanceOptimization engine;
        std::size_t actors=0,atomics=0,calls=0;
        for(const auto& entry:loaded.arena.actors){
            const auto& actor=entry.actor;
            if(!actor.render_bindings)continue;
            ++actors;atomics+=actor.atomic_spheres.size();
            AtomicDistanceInstance instance(actor,engine);
            std::vector<Matrix> frames;
            SampleActorClipFrames(actor,nullptr,0,AnimationTimeMode::loop,frames);
            for(const float x:{0.f,1175.f,2000.f}){
                instance.BeginWorldFrame(frames,{x,0,0});
                for(std::size_t i=0;i<actor.atomic_spheres.size();++i){
                    (void)instance.EvaluateAtomic(i);++calls;
                    std::cout<<"actor="<<actors<<" camera_x="<<x<<" atomic="<<i<<' ';
                    instance.WriteReport(std::cout);std::cout<<'\n';
                }
            }
        }
        std::cerr<<"actors="<<actors<<" atomics="<<atomics<<" evaluations="<<calls<<'\n';
        Check(actors && atomics && calls==3*atomics,"empty Q01 distance exercise");
        Check(bool(std::cout),"distance report write failed");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
