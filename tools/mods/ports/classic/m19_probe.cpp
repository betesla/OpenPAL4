// Independent CSB trace comparison. Link ONLY the player's pal4_portable_csb.
// No scene services: the VM executes the real bytecode; calls are captured
// and immediately acknowledged. No claim of playable combat or mixed audio.
#include "core/base/gbk.h"
#include "core/scripting/csb_execution.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace pal4::portable;
using Trace = std::vector<ScriptCall>;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Recorder final : IScriptServices {
    Trace calls;
    ScriptResponse Invoke(const ScriptCall& call) override {
        calls.push_back(call);
        // The only two non-void game queries in this event are camera
        // commands. Their integer return values are discarded by func2001.
        if (call.system_id == 287 || call.system_id == 288) return {std::int32_t{0}, true};
        return {{}, true};
    }
};

auto load(const char* path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    require(input && input.tellg() == std::streampos(115518), "expected verified M19 member");
    std::vector<std::uint8_t> bytes(115518);
    input.seekg(0);
    require(bool(input.read(reinterpret_cast<char*>(bytes.data()), bytes.size())), "short M19 read");
    return std::make_shared<const CsbModule>(ReadCsb(bytes));
}

Trace run(const std::shared_ptr<const CsbModule>& module, std::int32_t story) {
    ScriptGlobals globals{story};
    Recorder host;
    CsbExecution vm(module, "func2001", globals, host, DecodeGbk);
    require(host.calls.empty(), "unexpected module initializer side effects");
    for (unsigned n=0; n<512; ++n) {
        const auto state = vm.Execute(10000);
        if (state == ScriptState::failed) throw std::runtime_error(vm.Error());
        if (state == ScriptState::finished) {
            require(host.calls.size() == n, "service count differs from yield count");
            require(globals[0] == 161200, "unexpected final progress under stub acknowledgements");
            return host.calls;
        }
        require(state == ScriptState::suspended && vm.PauseReason() == ScriptPause::service &&
                host.calls.size() == n+1, "expected one suspension per game service");
    }
    throw std::runtime_error("M19 diagnostic service budget exceeded");
}

Trace inspect(const char* label, const char* path, std::int32_t monster) {
    const auto module = load(path);
    require(run(module,161200).empty(), "post-battle story guard replayed service calls");
    auto calls = run(module,161100);
    require(calls.size() == 216, "unexpected number of M19.func2001 game services");
    int voices=0, adds=0, starts=0;
    std::cout << label << " M19.func2001 global_mvar=161100\n";
    for (std::size_t i=0; i<calls.size(); ++i) {
        auto& call = calls[i];
        const auto& a = call.arguments;
        switch (call.system_id) {
        case 240: {
            require(a.size()==2 && !std::get<std::string>(a[0]).empty(), "missing dialogue text");
            const auto& voice = std::get<std::string>(a[1]);
            require(voice==std::to_string(46619+voices), "unexpected dialogue order");
            std::cout << "  service[" << i << "] giTalk voice=" << voice << '\n';
            ++voices;
            break;
        }
        case 92: {
            require(!adds++ && voices==25 && call.story_before==161100 && a.size()==2 &&
                    std::get<std::int32_t>(a[0])==monster && std::get<std::int32_t>(a[1])==1,
                    "wrong giAddCombatMonster, position, progress or dialogue boundary");
            constexpr std::array<int,6> sequence{92,94,95,218,93,96};
            for (std::size_t k=0; k<sequence.size(); ++k)
                require(calls.at(i+k).system_id==sequence[k], "combat setup order changed");
            std::cout << "  service[" << i << "] giAddCombatMonster(" << monster << ",1)\n";
            // Normalize this one already-validated argument in the *trace*
            // only; leave both input modules and interpreter state untouched.
            call.arguments[0] = std::int32_t{0};
            break;
        }
        case 96:
            require(!starts++ && adds==1 && call.story_before==161100 && a.size()==1 &&
                    std::get<std::string>(a[0])=="M19A", "unexpected giStartCombat");
            std::cout << "  service[" << i << "] giStartCombat(M19A) acknowledged_by_stub\n";
            break;
        }
    }
    require(voices==36 && starts==1 && adds==1, "incomplete M19 combat or dialogue trace");
    return calls;
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc==3, "usage: m19_probe ORIGINAL.csb SIGNED-MEMBER.csb");
        std::cout << "VK CsbExecution; stub game-service acknowledgements, camera returns 0; "
                     "no real battle, audio, rendering or saves\n";
        const auto original = inspect("original",argv[1],2573);
        const auto modified = inspect("classic.xuliang",argv[2],2726);
        require(original.size()==modified.size(), "service count mismatch");
        for (std::size_t i=0; i<original.size(); ++i) {
            const auto& a=original[i];
            const auto& b=modified[i];
            require(a.system_id==b.system_id && a.story_before==b.story_before &&
                    a.arguments==b.arguments, "unexpected difference outside monster argument");
        }
        std::cout << "PASS M19.func2001 services=" << original.size()
                  << " changed=giAddCombatMonster.arg0:2573->2726 slot=1 scene=M19A "
                     "voices=46619..46654 guard161200=inactive\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
