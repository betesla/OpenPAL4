#include "core/scene/machine_move_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
template<unsigned Size> struct TransformImage {
    GomTaskBaseState base;
    std::array<std::uint32_t,(Size-sizeof(GomTaskBaseState))/4> tail{};
};
using Image=TransformImage<0x9c>;
int main(){
    ObjectMemory memory;TaskStateViews views(memory);ScriptObjectTaskRuntime tasks(memory,views);Image image{};
    const auto task=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));views.BindTask(task,image.base);
    const auto owner=memory.Allocate(0x300),target=memory.Allocate(12),effectName=memory.Allocate(6);
    constexpr std::uint32_t clump=0x1002au,frame=0x20028u;
    MoveTaskVector pose{2,4,6};unsigned changes{};
    MachineMoveServices runtime(memory,views,tasks,owner,[&](auto address,const auto& p){if(address!=owner)throw std::logic_error("foreign owner");pose=p;++changes;});
    for(unsigned i=0;i<3;++i){memory.WriteDword(owner+0xacu+4*i,std::bit_cast<std::uint32_t>(i==0?2.f:i==1?4.f:6.f));memory.WriteDword(target+4*i,std::bit_cast<std::uint32_t>(i==0?8.f:i==1?10.f:12.f));}
    const char effect[]="H_187";for(unsigned i=0;i<sizeof(effect);++i)memory.WriteByte(effectName+i,effect[i]);memory.WriteDword(owner+0x14,clump);
    unsigned creates{},stops{},visible{},frameReads{};bool active{};
    runtime.BindClumpFrame([&](std::uint32_t identity){
        if(identity!=clump)throw std::logic_error("foreign Move0 clump");
        ++frameReads;
        return frame;
    });
    bool rejected=false;
    try{(void)runtime.ReadWord(clump+5u);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected || frameReads!=0)throw std::logic_error("unrelated unaligned Move0 read was accepted");
    runtime.BindEffects({[&](std::string_view name,std::array<float,3> p,std::int32_t repeats,bool clip){if(name!="H_187"||p[0]!=2||repeats!=-1||clip)throw std::logic_error("effect create operands");++creates;active=true;return MoveTaskEffectHandle{42,99};},
        [&](MoveTaskEffectHandle h){return h.first==42&&h.second==99&&active;},[&](MoveTaskEffectHandle& h){if(!active)throw std::logic_error("effect stop");active=false;++stops;h={0xffffffffu,0};},[&](MoveTaskEffectHandle h,std::uint32_t v){if(h.first!=42||h.second!=99||v!=frame||!active)throw std::logic_error("effect root frame");++visible;}});
    (void)MoveTask::Construct(task,runtime);(void)MoveTask::Initialize(task,owner,std::bit_cast<std::uint32_t>(1.5f),target,0,0,effectName,0xffffffffu,0,runtime);
    {MachineMoveRuntime move(runtime,task,owner);move.Begin();if(creates!=1||visible!=1||frameReads!=1||!active)throw std::logic_error("effect begin");move.Tick(.75f);if(move.Complete()||std::abs(pose.x-5)>1e-5f||changes!=1)throw std::logic_error("Move0 midpoint");move.Tick(.75f);if(!move.Complete()||pose.x!=8||pose.y!=10||pose.z!=12||changes!=2)throw std::logic_error("Move0 endpoint");}
    {
        Image soundImage{};const auto soundTask=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&soundImage,1)));views.BindTask(soundTask,soundImage.base);
        const auto name=memory.Allocate(6);constexpr char text[]="WE016";for(unsigned i=0;i<sizeof(text);++i)memory.WriteByte(name+i,text[i]);
        unsigned plays{},stopped{};bool live{};
        std::string_view expected="WE016.wav";int expectedRepeats=1;
        runtime.BindAudio({[&](std::string_view path,std::int32_t repeats){if(path!=expected||repeats!=expectedRepeats)throw std::logic_error("Machine transform original sound operands");++plays;live=true;return 42u;},
            [&](auto h){return h==42&&live;},[&](auto h){return h==42&&live;},[&](auto h){if(h!=42||!live)throw std::logic_error("sound stop");live=false;++stopped;},[&](auto){throw std::logic_error("unexpected sound pause");}});
        (void)MoveTask::Construct(soundTask,runtime);(void)MoveTask::Initialize(soundTask,owner,std::bit_cast<std::uint32_t>(1.2f),target,name,1,0,0,0,runtime);
        {MachineMoveRuntime move(runtime,soundTask,owner);move.Begin();if(plays!=1||!live)throw std::logic_error("Move0 sound start");move.Tick(1.2f);if(!move.Complete()||live||stopped!=1)throw std::logic_error("Move0 sound finish");}
        MoveTask::Destruct(soundTask,runtime);views.UnbindTask(soundTask);memory.UnmapBorrowed(soundTask);
        MoveTaskVector rotation{};
        runtime.BindRotation([&](auto address,const auto& angles){
            if(address!=owner)throw std::logic_error("foreign rotation owner");
            rotation=angles;
        });
        TransformImage<0xa0> rotateImage{};
        const auto rotate=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&rotateImage,1)));
        views.BindTask(rotate,rotateImage.base);
        expected="WE017.wav";expectedRepeats=0;memory.WriteByte(name+4,'7');
        constexpr float yaw=.07912559807300568f;
        (void)RotateTask::Construct(rotate,runtime);
        (void)RotateTask::Initialize(rotate,owner,std::bit_cast<std::uint32_t>(2.5f),
            {0,yaw,0},name,0xffffffffu,0,0,0,runtime);
        (void)RotateTask::Enter(rotate,runtime);
        if(!live||plays!=2)throw std::logic_error("Rotate1 WE017 start");
        (void)RotateTask::Update(rotate,1.25f,runtime);
        if(std::abs(rotation.y-yaw/2)>1e-5f||memory.ReadByte(rotate+0x3c))
            throw std::logic_error("Rotate1 midpoint");
        (void)RotateTask::Update(rotate,1.25f,runtime);
        if(std::abs(rotation.y-yaw)>1e-5f||!memory.ReadByte(rotate+0x3c)||live||stopped!=2)
            throw std::logic_error("Rotate1 endpoint or WE017 finish");
        RotateTask::Destruct(rotate,runtime);
        views.UnbindTask(rotate);memory.UnmapBorrowed(rotate);
        TransformImage<0xbc> movementImage{};
        const auto movement=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&movementImage,1)));
        views.BindTask(movement,movementImage.base);
        (void)MovementTask::Construct(movement,runtime);
        (void)MovementTask::Initialize(movement,owner,std::bit_cast<std::uint32_t>(2.5f),
            {10,12,14},{0,65,0},0,0,0,0,0,runtime);
        (void)MovementTask::Enter(movement,runtime);
        (void)MovementTask::Update(movement,1.25f,runtime);
        if(pose.x!=9||std::abs(rotation.y-(65+yaw)/2)>1e-5f||MovementTask::IsComplete(movement,runtime))
            throw std::logic_error("Movement10 midpoint");
        (void)MovementTask::Update(movement,1.25f,runtime);
        if(pose.x!=10||std::abs(rotation.y-65)>1e-5f||!MovementTask::IsComplete(movement,runtime))
            throw std::logic_error("Movement10 endpoint");
        MovementTask::Destruct(movement,runtime);
        views.UnbindTask(movement);memory.UnmapBorrowed(movement);memory.Free(name);
    }
    Image reverseImage{};std::uint32_t reverse{},previousCalls{},added{},helper{},marked{};bool helperMode{};
    MachineMoveSpawnCallbacks spawn;
    spawn.allocate=[&](auto size){if(size!=0x9cu)return memory.Allocate(size);reverse=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&reverseImage,1)));views.BindTask(reverse,reverseImage.base);return reverse;};
    spawn.free=[&](auto p){if(p)(void)memory.Free(p);};
    spawn.allocate_helper=[&](auto n){if(n!=0x40u||!helperMode)throw std::logic_error("unexpected helper");helper=memory.Allocate(n);return helper;};
    spawn.add_reverse=[&](auto context,auto child,auto timing){if(context!=77||child!=reverse||timing!=task+12)throw std::logic_error("reverse add");++added;};
    spawn.insert_owner=[&](auto collection,auto child){if(collection!=owner+0x2a0||child!=reverse)throw std::logic_error("reverse owner");};
    spawn.notify_previous=[&](auto previous){if(previous!=88)throw std::logic_error("reverse previous");++previousCalls;};
    spawn.construct_helper=[&](auto p){if(p!=helper)throw std::logic_error("helper allocation");return p;};
    spawn.add_helper=[&](auto c,auto h,auto a,auto b,auto d){if(c!=77||h!=helper||a!=1||b||d)throw std::logic_error("helper timing");};spawn.set_helper_owner=[&](auto h,auto o){if(h!=helper||o!=owner)throw std::logic_error("helper owner");};spawn.mark_processed=[&](auto c){if(c!=77)throw std::logic_error("helper context");++marked;};
    runtime.BindSpawn(std::move(spawn));memory.WriteDword(task+0x98u,77);memory.WriteDword(task+0x30u,88);
    auto& moveSpawn=static_cast<IRotateTaskSpawnRuntime&>(runtime);
    if(!MoveTask::SpawnReverseAndFollowup(task,moveSpawn)||added!=1||previousCalls!=1||memory.ReadDword(reverse+0x94u)!=owner||std::bit_cast<float>(memory.ReadDword(reverse+0x54u))!=2.f)throw std::logic_error("reverse actual task");
    MoveTask::Destruct(reverse,runtime);views.UnbindTask(reverse);memory.UnmapBorrowed(reverse);
    helperMode=true;memory.WriteDword(task+0x30u,0);reverse=0;
    if(!MoveTask::SpawnReverseAndFollowup(task,moveSpawn)||!helper||marked!=1||memory.ReadDword(owner+0x2a8u)==0)throw std::logic_error("reverse helper branch");
    const auto taskArray=memory.ReadDword(owner+0x2a4u);if(memory.ReadDword(taskArray)!=helper)throw std::logic_error("helper appended");
    MoveTask::Destruct(reverse,runtime);views.UnbindTask(reverse);memory.UnmapBorrowed(reverse);memory.Free(taskArray);memory.Free(helper);
    MoveTask::Destruct(task,runtime);if(stops!=1||active)throw std::logic_error("effect stop at retirement");views.UnbindTask(task);memory.UnmapBorrowed(task);memory.Free(target);memory.Free(effectName);memory.Free(owner);
}
