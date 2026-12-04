#include "core/characters/character_frame.h"
#include "core/scene/game_world_frame_processor.h"
#include <stdexcept>

namespace pal4::portable {
namespace {
class Runtime final:public IGameWorldFrameRuntime {
    const ChapterCharacterFrame& services_;
    std::uint32_t camera_;
    // Call-local roles map directly to the supplied collection services. They
    // are not process addresses, allocated managers or an emulated memory image.
    static constexpr std::uint32_t player=1,npc=2,monster=3;
public:
    Runtime(std::uint32_t camera,const ChapterCharacterFrame& services):services_(services),camera_(camera){}
    std::uint32_t ReadWord(std::uint32_t)override{throw std::logic_error("character phase cannot read world state");}
    std::uint8_t ReadByte(std::uint32_t)override{throw std::logic_error("character phase cannot read world flags");}
    std::uint32_t Call(GameWorldFrameOperation operation,std::uint32_t first,std::uint32_t second)override{
        using Op=GameWorldFrameOperation;
        const auto get=[&](std::uint32_t role){if(first!=camera_ || second)throw std::logic_error("foreign character manager request");return role;};
        const auto draw=[&](std::uint32_t role,const auto& service){if(first!=role || second!=camera_)throw std::logic_error("foreign character render request");service(camera_);return 0u;};
        switch(operation){
        case Op::GetPlayerManager:return get(player);
        case Op::GetNpcManager:return get(npc);
        case Op::GetMonsterManager:return get(monster);
        case Op::UpdateAndRenderPlayers:return draw(player,services_.players);
        case Op::ProcessNpcObjects:return draw(npc,services_.npcs);
        case Op::ProcessMonsterObjects:return draw(monster,services_.monsters);
        default:throw std::logic_error("operation is outside the character body phase");
        }
    }
};
}
void RenderChapterCharacters(std::uint32_t camera,const ChapterCharacterFrame& services){
    if(!camera || !services.players || !services.npcs || !services.monsters)
        throw std::invalid_argument("character phase requires a camera and all collection services");
    Runtime runtime(camera,services);GameWorldFrameProcessor::ProcessCharacterModels(camera,runtime);
}
}
