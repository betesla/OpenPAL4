#include "core/scene/world_map.h"
#include "core/resources/game_path.h"
#include "core/base/gbk.h"
#include "core/resources/package.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

class Services final : public IScriptContextServices {
public:
    Services(ChapterWorldMap& map, ScriptGlobals& globals, std::span<const std::uint8_t> csb)
        : map_(map), globals_(globals), csb_(csb) {}
    ScriptResponse Invoke(const ScriptRequest& request) override {
        const auto& call = request.call;
        if (call.system_id == 310) {
            Check(call.arguments.empty(), "WorldMap show argument count");
            map_.Open(request.token, "Q04", globals_, csb_);
            return {{}, true};
        }
        if (call.system_id == 291) {
            Check(!faded && call.arguments.size() == 3 &&
                  std::get<float>(call.arguments[0]) == .1f &&
                  std::get<bool>(call.arguments[1]) && !std::get<bool>(call.arguments[2]),
                  "original M14 fade-out");
            faded = true;
            return {};
        }
        if (call.system_id == 65) {
            Check(faded && !loading && call.arguments.size() == 4 &&
                  std::get<std::string>(call.arguments[0]) == "M14" &&
                  std::get<std::string>(call.arguments[1]) == "1" &&
                  std::get<std::string>(call.arguments[2]).empty() &&
                  std::get<bool>(call.arguments[3]), "original M14/1 arena load");
            loading = request.token;
            return {{}, true};
        }
        throw std::logic_error("unexpected WorldMap contract callback");
    }
    std::optional<ScriptToken> loading;
    bool faded{};
private:
    ChapterWorldMap& map_;
    ScriptGlobals& globals_;
    std::span<const std::uint8_t> csb_;
};
}

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "usage: pal4_chapter_world_map_original_contract GAME_ROOT");
        std::ifstream stream(ResolveOriginalPath(std::filesystem::path(argv[1]) / "gamedata" / "script.cpk"),
                             std::ios::binary);
        Check(bool(stream), "could not open original script.cpk");
        PackageReader package(stream);
        const auto csb = package.Read("worldMap.csb");
        ChapterWorldMap map;
        WorldMapLayout positions{};
        // Only the two exercised slots need geometry in the CPU contract.
        // Rml reads the complete positions from the original WorldMap.xml.
        positions[18] = {.6f, .7f};
        positions[11] = {.5f, .6f};
        map.SetLayout(positions);
        ScriptGlobals globals{};
        globals[0] = 100200;
        Services services(map, globals, csb);
        ScriptStack stack(globals);
        stack.Compile("source", "void Entry(){giShowWorldMap();global_mvar++;}");
        Check(stack.Push("source", "void Entry()", services).has_value(), "source context");
        Check(stack.Tick(0) == ScriptState::suspended && stack.Pending() &&
              map.View().visible && map.View().marker_visible && map.View().marker == positions[18],
              "original map opened and suspended caller");
        const auto source = *stack.Pending();
        Check(map.View().locations[11].name == "M14" && map.View().locations[11].state == 1 &&
              map.View().locations[11].enabled && map.View().locations[18].name == "Q04",
              "original init enabled M14 at story 100200");
        Check(map.Select(11) && map.View().prompt == 298 && map.View().pending == 11 &&
              map.Confirm(false) && !map.View().pending && !map.View().flying,
              "original destination prompt cancels without flight");
        Check(map.Select(11) && map.Confirm(true) && map.View().flying &&
              map.View().sequence == "flya" && !map.View().locations[11].enabled,
              "confirmed travel disables locations and selects NW sequence");
        Check(!map.Advance(.01f) && map.View().marker == positions[18],
              "strict original timer threshold");
        for (int frame = 0; frame < 1000 && map.View().flying; ++frame) {
            map.Advance(.017f);
            Check(stack.Tick(0) == ScriptState::suspended && stack.Pending() == source &&
                  globals[0] == 100200, "flight cannot resume caller");
        }
        Check(!map.View().visible && map.View().marker[0] < positions[18][0], "flight moved and closed map");
        const auto arrival = map.TakeArrival();
        Check(arrival && arrival->token == source && arrival->destination == "M14" &&
              !map.TakeArrival() && !map.CancelWait(source), "arrival exclusively owned the live wait");

        stack.LoadCsb("arrival", csb, DecodeGbk);
        Check(!stack.Complete({source.context + 1,source.sequence}) && stack.Complete(source) &&
              stack.Push("arrival", "void M14()", services), "queued real destination ahead of source");
        Check(stack.Tick(0) == ScriptState::suspended && globals[0] == 100200 &&
              services.loading && services.loading != source && services.loading == stack.Pending(),
              "real M14 CSB waited for arena load while source remained queued");
        Check(!stack.Complete(source) && stack.Complete(*services.loading) &&
              stack.Tick(0) == ScriptState::finished && stack.PopFinished(),
              "destination completed with independent load token");
        Check(stack.Tick(0) == ScriptState::finished && globals[0] == 100201,
              "source resumed after real destination");
        std::cout << "Original WorldMap: 100200 Q04 to M14/1, modal flight and destination/source waits pass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
