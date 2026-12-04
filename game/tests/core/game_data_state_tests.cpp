#include "core/session/game_data_state.h"
#include "core/session/game_clock.h"
#include "core/saves/settings.h"
#include "core/session/system_ui.h"
#include "core/scripting/tutorial.h"
#include <bit>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Next:IScriptContextServices{ScriptResponse Invoke(const ScriptRequest&)override{return {};}};
}
int main(int argc,char** argv){try{
    GameDataEntries entries;ScriptGlobals globals{};GameClock clock;Settings settings;
    Next next;const TutorialCatalog catalog{{10,"tutorial"}};unsigned settings_writes{};
    TutorialServices tutorial(next,catalog,1,true,[&](unsigned){++settings_writes;});std::uint32_t pet=0;
    GameDataStateOwners owners{entries,globals,clock,tutorial,settings,pet};
    bool rejected=false;try{(void)CaptureGameDataState(owners,0);}catch(const std::logic_error&){rejected=true;}
    Check(rejected,"unknown raw entries must not become guessed zeroes during save");
    entries.InitializeCoreDefaults();entries.Set(71,0xabcdef01);
    for(unsigned i=0;i<71;++i)Check(entries.Get(i)==(((i>=8 && i<21)||i==26)?1u:0u),"original core storage defaults");
    for(unsigned i=0;i<48;++i)globals[i]=std::bit_cast<std::int32_t>(0x80000000u+i);
    entries.Set(26,0x1234);pet=0x87654321;settings.movie_flags=5;
    clock.Restore(12345);Check(!clock.Advance(1) && clock.Advance(.25f),"restored timer retains original strict interval");
    const std::array<std::uint32_t,4> seen{0x400u,0xffffffffu,0x12345678u,0x80000001u};tutorial.RestoreSeenWords(seen);
    const auto saved=CaptureGameDataState(owners,0xff123456u);
    Check(saved.elapsed_time==12346 && saved.mvar==0x80000000u && saved.movie_flags==5,"capture actual elapsed base, story and movie flags");
    Check(saved.entries[26]==0x1234 && saved.entries[69]==pet && saved.entries[70]==0xff123456u,"skip entry26; preserve pet and all portrait timer bits");
    for(unsigned i=0;i<47;++i)Check(saved.entries[i<5?i+21:i+22]==std::bit_cast<std::uint32_t>(globals[i+1]),"save global mapping");
    Check(saved.tutorial_words==seen,"capture tutorial game owner, not settings help bits");
    globals.fill(0);entries.InitializeCoreDefaults();clock.Reset();pet=0;settings.movie_flags=0x80000000;
    tutorial.RestoreSeenWords({});RestoreGameDataState(saved,owners);
    Check(clock.Elapsed()==0 && clock.Offset()==12346,"restore splits saved total into base and fresh running timer");
    Check(settings.movie_flags==0x80000005u && settings_writes==0,"restore merges unlocks and does not save settings");
    Check(pet==saved.entries[69] && tutorial.SeenWords()==seen && entries.Get(71)==0xabcdef01,"restore exact flags and preserve unrelated entry");
    for(unsigned i=0;i<48;++i)Check(std::bit_cast<std::uint32_t>(globals[i])==0x80000000u+i,"restore all script globals");
    Check(!clock.Advance(1) && clock.Advance(.125f) && clock.Offset()+clock.Elapsed()==12347,"restored clock continues");
    Check(!tutorial.ShowFromUi(10) && settings_writes==0,"restored seen tutorial remains suppressed");
    tutorial.RestoreSeenWords({});Check(tutorial.Invoke({{1,1},{309,0,{std::int32_t(10)}}}).suspend,"create live tutorial wait");
    const auto before=globals;rejected=false;try{RestoreGameDataState(saved,owners);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && tutorial.View().visible && tutorial.View().waiting && globals==before,"restore cannot discard a live script/UI wait");
    tutorial.Cancel();RestoreGameDataState(saved,owners);
    if(argc>1) {
        unsigned slots=0;const std::filesystem::path root(argv[1]);
        for(int slot=0;slot<100;++slot) {
            if(!std::filesystem::exists(root/"save"/(std::to_string(slot)+".dat")))continue;
            pal4::NativeGameSaveArchiveReader input;pal4::GameSaveHeader header;
            Check(input.OpenSlot(root,slot) && input.ReadMarker().has_value() && input.ReadHeader(header),"open original runtime fixture");
            const auto decoded=ReadGameDataSaveSection(input);settings.movie_flags=0;
            RestoreGameDataState(decoded,owners);
            Check(CaptureGameDataState(owners,decoded.entries[70])==decoded,"original GameData survives actual owner restore and recapture");++slots;
        }
        Check(slots>0,"original runtime fixtures supplied");
        std::cout<<"original GameData restored and recaptured through real owners: "<<slots<<" slots\n";
    }
    std::cout<<"GameData real owner capture/restore, all globals, timer, tutorial lifetime and movie merge passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
