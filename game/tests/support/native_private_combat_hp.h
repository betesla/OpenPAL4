#pragma once

// Test-executable-only, explicitly enabled private-play diagnostic. It changes
// live enemy HP; it never changes outcome, story, rewards or readiness.
#include "core/combat/native_combat_monster_manager.h"
#include "core/combat/native_combat_player_manager.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::test {
inline constexpr unsigned kPrivateCombatHpMessage = 0x852du;
inline constexpr unsigned kPrivateCombatMpMessage = 0x852eu;
inline constexpr unsigned kPrivateCombatSurvivalMessage = 0x852fu;
inline bool PrivateFlag(const wchar_t* name) {
    wchar_t text[4]{};
    return GetEnvironmentVariableW(name,text,4)==1 && text[0]==L'1';
}
inline bool PrivateScriptedPlay() {
    if (!PrivateFlag(L"PAL4_TEST_DISPLAY") || !PrivateFlag(L"PAL4_COMPARE_SCRIPTED_INPUT") ||
        !PrivateFlag(L"PAL4_COMPARE_NONACTIVATING") || !PrivateFlag(L"PAL4_PRIVATE_COMBAT_HP")) return false;
    try {
        wchar_t exe[32768]{};
        const auto length=GetModuleFileNameW(nullptr,exe,32768);
        if (!length || length>=32768) return false;
        const auto root=std::filesystem::canonical(L"H:/PAL4/objs/playthrough-independent-20261123");
        const auto path=std::filesystem::canonical(exe);
        const auto cwd=std::filesystem::canonical(std::filesystem::current_path());
        const auto relative=cwd.lexically_relative(root);
        const bool old_private_root = !relative.empty() && !relative.is_absolute() && *relative.begin()!=L"..";
        const bool isolated_hidden = PrivateFlag(L"PAL4_PRIVATE_HIDDEN_PLAY") &&
            cwd == std::filesystem::path(L"G:/codex-builds/pal4/hidden14");
        return (old_private_root || isolated_hidden) &&
            path.parent_path()==cwd && path.filename()==L"OpenPAL4-RmlUi.exe";
    } catch (const std::filesystem::filesystem_error&) { return false; }
}
inline void PrivateCombatMp(unsigned request, unsigned argument, bool combat_active,
                            unsigned state, NativeCombatPlayerManager* roster,
                            const std::vector<NativeCombatActorSkillRuntime*>& players) {
    if (!PrivateScriptedPlay() || !request || argument || !combat_active || state!=4 ||
        !roster || players.empty() || players.size()>4 || roster->Count()!=players.size())
        throw std::runtime_error("private MP request rejected");
    const auto cwd=std::filesystem::canonical(std::filesystem::current_path());
    const auto directory=cwd/L"runtime";
    if (std::filesystem::canonical(directory).parent_path()!=cwd)
        throw std::runtime_error("private diagnostic directory rejected");
    const auto stem=std::to_wstring(request);
    std::ifstream input(directory/(L"combat-mp-request-"+stem+L".txt"));
    std::vector<unsigned> expected, observed; unsigned id{};
    while(input>>id) expected.push_back(id);
    if(!input.eof() || expected.size()!=players.size()) throw std::runtime_error("player roster missing or incomplete");
    struct Row { NativeCombatActorSkillRuntime* skill; unsigned id; int old,maximum; };
    std::vector<Row> rows;
    for(auto* skill:players) {
        if(!skill || !skill->ActorAddress()) throw std::runtime_error("null player skill");
        const auto actor=skill->ActorAddress();
        unsigned matches{};for(std::size_t i=0;i<roster->Count();++i)if(roster->ActorAt(i)==actor)++matches;
        if(matches!=1) throw std::runtime_error("player skill does not match roster");
        const auto player_id=*reinterpret_cast<const unsigned*>(actor+1196u);
        const int hp=skill->CurrentStat(7u), mp=skill->CurrentStat(9u), maximum=skill->StatParameter(2u);
        if(!player_id || hp<=0 || mp<0 || maximum<=0 || mp>maximum)
            throw std::runtime_error("invalid player state");
        observed.push_back(player_id);
        if(mp<maximum) rows.push_back({skill,player_id,mp,maximum});
    }
    std::sort(expected.begin(),expected.end());std::sort(observed.begin(),observed.end());
    if(expected!=observed || rows.empty()) throw std::runtime_error("player roster differs or no MP needs recovery");
    const auto receipt=directory/(L"combat-mp-receipt-"+stem+L".txt");
    HANDLE file=CreateFileW(receipt.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("request already used or receipt unavailable");
    struct Close { HANDLE h; ~Close(){CloseHandle(h);} } close{file};
    auto write=[&](const std::string& text){DWORD written{};if(!WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&written,nullptr)||written!=text.size()||!FlushFileBuffers(file))throw std::runtime_error("MP receipt write failed");};
    std::ostringstream before;before<<"prepared pid="<<GetCurrentProcessId()<<" request="<<request<<" state="<<state<<"\n";
    for(const auto& row:rows)before<<"id="<<row.id<<" old="<<row.old<<" max="<<row.maximum<<"\n";
    write(before.str());
    for(const auto& row:rows){
        (void)row.skill->SetCurrentStat(9u,row.maximum);
        const auto actual=row.skill->CurrentStat(9u);
        std::ostringstream line;line<<"applied id="<<row.id<<" readback="<<actual<<"\n";write(line.str());
        if(actual!=row.maximum)throw std::runtime_error("MP readback differs");
    }
    write("complete; attack and settlement not yet observed\n");
}
inline std::int32_t PrivateCombatKeepAlive(std::uint32_t actor, std::int32_t current,
                                         std::int32_t proposed) {
    std::clog << "Private combat HP floor: actor=" << actor << " old=" << current
              << " proposed=" << proposed << " applied=1\n";
    return 1;
}

// Argument 0 heals living roster members. Argument 1 arms the HP floor for
// those battle actors, with separate startup opt-in, before the first turn.
inline void PrivateCombatSurvival(unsigned request, unsigned argument, bool combat_active,
                                 unsigned state, NativeCombatPlayerManager* roster,
                                 const std::vector<NativeCombatActorSkillRuntime*>& players) {
    const bool arm_floor=argument==1u;
    const bool valid_mode=arm_floor
        ? PrivateFlag(L"PAL4_PRIVATE_COMBAT_DAMAGE_FLOOR") && state>=1u && state<=4u
        : argument==0u && (state==3u || state==4u);
    if (!PrivateScriptedPlay() || !PrivateFlag(L"PAL4_PRIVATE_HIDDEN_PLAY") ||
        !PrivateFlag(L"PAL4_PRIVATE_COMBAT_SURVIVAL") || !request || !valid_mode ||
        !combat_active || !roster || players.empty() ||
        players.size()>4 || roster->Count()!=players.size())
        throw std::runtime_error("private survival request rejected");
    const auto cwd=std::filesystem::canonical(std::filesystem::current_path());
    const auto directory=cwd/L"runtime";
    if(std::filesystem::canonical(directory).parent_path()!=cwd)
        throw std::runtime_error("private survival directory rejected");
    const auto stem=std::to_wstring(request);
    std::ifstream input(directory/(L"combat-survival-request-"+stem+L".txt"));
    std::vector<unsigned> expected,observed;unsigned id{};
    while(input>>id) expected.push_back(id);
    if(!input.eof() || expected.size()!=players.size()) throw std::runtime_error("player roster missing or incomplete");
    struct Row { NativeCombatActorSkillRuntime* skill; unsigned id,actor; int old,maximum; };
    std::vector<Row> rows;
    for(auto* skill:players) {
        if(!skill || !skill->ActorAddress())throw std::runtime_error("null player skill");
        const auto actor=skill->ActorAddress();unsigned matches{};
        for(std::size_t i=0;i<roster->Count();++i)if(roster->ActorAt(i)==actor)++matches;
        if(matches!=1)throw std::runtime_error("player skill does not match roster");
        const auto player_id=*reinterpret_cast<const unsigned*>(actor+1196u);
        const auto hp=skill->CurrentStat(7u), maximum=skill->StatParameter(0u);
        if(!player_id || hp<0 || maximum<=0 || hp>maximum)throw std::runtime_error("invalid player HP");
        observed.push_back(player_id);rows.push_back({skill,player_id,actor,hp,maximum});
    }
    std::sort(expected.begin(),expected.end());std::sort(observed.begin(),observed.end());
    if(expected!=observed)throw std::runtime_error("player roster differs from request");
    const auto receipt=directory/(L"combat-survival-receipt-"+stem+L".txt");
    HANDLE file=CreateFileW(receipt.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("survival request already used or receipt unavailable");
    struct Close { HANDLE h; ~Close(){CloseHandle(h);} } close{file};
    auto write=[&](const std::string& text){DWORD n{};if(!WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)||n!=text.size()||!FlushFileBuffers(file))throw std::runtime_error("survival receipt write failed");};
    write("prepared pid="+std::to_string(GetCurrentProcessId())+" request="+std::to_string(request)+" state="+std::to_string(state)+"\n");
    if (arm_floor) {
        for (const auto& row : rows) {
            write("mode=hp-floor id="+std::to_string(row.id)+" actor="+std::to_string(row.actor)+
                  " old="+std::to_string(row.old)+" floor=1\n");
        }
        for (const auto& row : rows) row.skill->BindLivingHpFilter(PrivateCombatKeepAlive);
        write("complete; HP floor armed for this battle\n");
        return;
    }
    for(const auto& row:rows) {
        std::ostringstream line;line<<"id="<<row.id<<" old="<<row.old<<" max="<<row.maximum;
        if(row.old>0 && row.old<row.maximum)(void)row.skill->SetCurrentStat(7u,row.maximum);
        const auto actual=row.skill->CurrentStat(7u);line<<" readback="<<actual<<"\n";write(line.str());
        if(actual!=(row.old>0?row.maximum:row.old))throw std::runtime_error("survival HP readback differs");
    }
    write("complete; attack and settlement not yet observed\n");
}
inline void PrivateCombatHp(unsigned request, unsigned new_hp, bool combat_active,
                            unsigned state, NativeCombatMonsterManager* monsters) {
    if (!request || new_hp != 1 || !PrivateScriptedPlay())
        throw std::runtime_error("private combat HP flags or request rejected");
    const auto cwd=std::filesystem::canonical(std::filesystem::current_path());
    const bool private_quick = state==3 && PrivateFlag(L"PAL4_PRIVATE_HIDDEN_PLAY");
    if (!combat_active || (state!=4 && !private_quick) || !monsters || !monsters->Count() || monsters->Count()>6)
        throw std::runtime_error("combat is not in a valid command or private quick phase");
    const auto directory=cwd/L"runtime";
    if (std::filesystem::canonical(directory).parent_path()!=cwd)
        throw std::runtime_error("private diagnostic directory rejected");
    const auto stem=std::to_wstring(request);
    std::ifstream input(directory/(L"combat-hp-request-"+stem+L".txt"));
    std::vector<unsigned> expected; unsigned id{};
    while (input>>id) expected.push_back(id);
    if (!input.eof() || expected.size()!=monsters->Count())
        throw std::runtime_error("expected roster missing or incomplete");
    struct Row { unsigned actor,id; int old; };
    std::vector<Row> rows; std::vector<unsigned> observed;
    for (std::size_t i=0;i<monsters->Count();++i) {
        const auto actor=monsters->ActorAt(i);
        if (!actor) throw std::runtime_error("null monster in roster");
        const auto monster_id=*reinterpret_cast<const unsigned*>(actor+960u);
        const auto hp=monsters->Skills(actor).CurrentStat(7u);
        if (!monster_id) throw std::runtime_error("invalid monster identity");
        if (hp>1) rows.push_back({actor,monster_id,hp});
        observed.push_back(monster_id);
    }
    std::sort(expected.begin(),expected.end());std::sort(observed.begin(),observed.end());
    if (expected!=observed) throw std::runtime_error("roster differs from request");
    if (rows.empty()) throw std::runtime_error("no live enemy HP requires reduction");
    const auto receipt=directory/(L"combat-hp-receipt-"+stem+L".txt");
    HANDLE file=CreateFileW(receipt.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) throw std::runtime_error("request already used or receipt unavailable");
    struct Close { HANDLE h; ~Close(){CloseHandle(h);} } close{file};
    auto write=[&](const std::string& text){DWORD written{}; if(!WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&written,nullptr)||written!=text.size()||!FlushFileBuffers(file))throw std::runtime_error("HP receipt write failed");};
    std::ostringstream before;before<<"prepared pid="<<GetCurrentProcessId()<<" request="<<request<<" state="<<state<<"\n";
    for(const auto& row:rows)before<<"actor="<<row.actor<<" id="<<row.id<<" old="<<row.old<<" new=1\n";
    write(before.str());
    for(const auto& row:rows) {
        auto& skills=monsters->Skills(row.actor);
        (void)skills.SetCurrentStat(7u,1);
        const auto actual=skills.CurrentStat(7u);
        std::ostringstream line;line<<"applied id="<<row.id<<" readback="<<actual<<"\n";write(line.str());
        if(actual!=1) throw std::runtime_error("HP readback differs");
    }
    write("complete; actual attack and settlement not yet observed\n");
}
}
