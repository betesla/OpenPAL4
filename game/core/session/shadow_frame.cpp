#include "core/session/shadow_frame.h"
#include "core/scene/game_world_frame_processor.h"
#include <stdexcept>
namespace pal4::portable {
namespace {
struct Runtime final:IGameWorldFrameRuntime {
    static constexpr std::uint32_t world=0x1000,fog=0x2000,players=0x3000,npcs=0x4000;
    std::uint32_t camera;const std::optional<FogConfigState>& settings;const ChapterShadowCollections& collections;
    Runtime(std::uint32_t c,const std::optional<FogConfigState>& f,const ChapterShadowCollections& s):camera(c),settings(f),collections(s){}
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==world+504)return settings?fog:0;
        if(settings&&address==fog+8)return settings->word8;
        throw std::logic_error("foreign shadow phase scene field");
    }
    std::uint8_t ReadByte(std::uint32_t address)override{
        if(settings&&address==fog+1)return settings->enabled;
        throw std::logic_error("foreign shadow phase scene flag");
    }
    std::uint32_t Call(GameWorldFrameOperation operation,std::uint32_t first,std::uint32_t second)override{
        using Op=GameWorldFrameOperation;
        if(operation==Op::GetPlayerManager||operation==Op::GetNpcManager){
            if(first!=camera||second)throw std::logic_error("foreign shadow collection request");
            return operation==Op::GetPlayerManager?players:npcs;
        }
        if(second!=camera)throw std::logic_error("foreign shadow collection camera");
        if(operation==Op::ProcessPlayerUpdates&&first==players)collections.players(camera);
        else if(operation==Op::ProcessNpcAlternative&&first==npcs)collections.npcs(camera);
        else throw std::logic_error("operation outside shadow collection phase");
        return 0;
    }
};
}
void RenderChapterShadows(ChapterShadowStage stage,std::uint32_t camera,const std::optional<FogConfigState>& fog,const ChapterShadowCollections& collections){
    if(!camera||!collections.players||!collections.npcs)throw std::invalid_argument("shadow phase requires actual camera and both collection consumers");
    Runtime runtime(camera,fog,collections);
    switch(stage){
    case ChapterShadowStage::before_world:GameWorldFrameProcessor::ProcessCameraPassesBeforeWorld(Runtime::world,camera,runtime);break;
    case ChapterShadowStage::after_scene:GameWorldFrameProcessor::ProcessCameraPassesAfterScene(camera,runtime);break;
    default:throw std::invalid_argument("unknown shadow frame stage");
    }
}
}
